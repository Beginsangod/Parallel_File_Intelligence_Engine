/* Active les fonctions POSIX (fork, fdopen, fseeko...) et les fichiers > 2 Go. */
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64

#include "platform.h"

#include <dirent.h>   /* opendir, readdir : lire un dossier */
#include <errno.h>    /* errno, EBADF */
#include <fcntl.h>    /* fcntl : savoir si un numero de fichier est encore ouvert */
#include <signal.h>   /* signal, SIGPIPE */
#include <stdlib.h>   /* malloc, free */
#include <string.h>   /* strcmp, strlen, memcpy */
#include <sys/stat.h> /* lstat : savoir si c'est un fichier ou un dossier */
#include <sys/wait.h> /* waitpid : attendre un processus */
#include <time.h>     /* clock_gettime : l'horloge */
#include <unistd.h>   /* fork, pipe, close, _exit */

void pf_init(void) {
    /* Si un ouvrier meurt pendant qu'on lui ecrit, Linux enverrait le signal
     * SIGPIPE qui tuerait aussi le chef. On demande a l'ignorer : l'ecriture
     * echouera simplement, sans tuer le programme. */
    signal(SIGPIPE, SIG_IGN);
}

/* ---------- Threads ---------- */

/* pthread veut une fonction "void *f(void *)". Notre moteur utilise
 * "void f(void *)". Ce petit paquet sert de traducteur entre les deux. */
typedef struct {
    PfThreadFunction function;
    void *argument;
} ThreadStart;

/* Point de depart de chaque thread : deballe le paquet ThreadStart et
 * appelle la vraie fonction. */
static void *thread_trampoline(void *raw) {
    ThreadStart start = *(ThreadStart *)raw; /* on copie le paquet... */
    free(raw);                               /* ...puis on le rend */
    start.function(start.argument);          /* on fait le vrai travail */
    return NULL;
}

/* Demarre un thread qui executera function(argument). Rend 1 si ok. */
int pf_thread_start(PfThread *thread, PfThreadFunction function, void *argument) {
    ThreadStart *start = malloc(sizeof(*start));
    if (start == NULL) {
        return 0;
    }
    start->function = function;
    start->argument = argument;
    if (pthread_create(thread, NULL, thread_trampoline, start) != 0) {
        free(start);
        return 0;
    }
    return 1;
}

/* Attend qu'un thread ait fini. */
void pf_thread_join(PfThread thread) {
    pthread_join(thread, NULL); /* attend la fin du thread */
}

/* ---------- Verrous ---------- */

void pf_mutex_init(PfMutex *mutex) { pthread_mutex_init(mutex, NULL); }
void pf_mutex_lock(PfMutex *mutex) { pthread_mutex_lock(mutex); }
void pf_mutex_unlock(PfMutex *mutex) { pthread_mutex_unlock(mutex); }
void pf_mutex_destroy(PfMutex *mutex) { pthread_mutex_destroy(mutex); }

/* ---------- Processus ---------- */

/* fork copie TOUS les fichiers ouverts du chef dans l'enfant, y compris les
 * bouts de tuyaux qui menent aux ouvriers deja lances. Si l'ouvrier B garde
 * une copie du tuyau d'ordres de l'ouvrier A, A ne verra jamais la fin de son
 * entree tant que B tourne. On note donc ici les bouts de tuyaux que garde le
 * chef, et chaque nouvel enfant les ferme juste apres le fork. */
#define MAX_TRACKED_PIPES 512
static int tracked_pipes[MAX_TRACKED_PIPES];
static int tracked_count = 0;
static pthread_mutex_t tracked_lock = PTHREAD_MUTEX_INITIALIZER;

/* Retire les numeros deja fermes (par un fclose fait ailleurs). Avec le verrou. */
static void forget_closed_pipes(void) {
    int kept = 0;
    for (int i = 0; i < tracked_count; i++) {
        if (fcntl(tracked_pipes[i], F_GETFD) != -1 || errno != EBADF) {
            tracked_pipes[kept++] = tracked_pipes[i];
        }
    }
    tracked_count = kept;
}

/* Note un bout de tuyau garde par le chef (les futurs enfants le fermeront). */
static void track_pipe(int fd) {
    pthread_mutex_lock(&tracked_lock);
    forget_closed_pipes();
    if (tracked_count < MAX_TRACKED_PIPES) {
        tracked_pipes[tracked_count++] = fd;
    }
    pthread_mutex_unlock(&tracked_lock);
}

/* Oublie un bout de tuyau que le chef vient de fermer. */
static void untrack_pipe(int fd) {
    pthread_mutex_lock(&tracked_lock);
    for (int i = 0; i < tracked_count; i++) {
        if (tracked_pipes[i] == fd) {
            tracked_pipes[i] = tracked_pipes[--tracked_count]; /* le dernier prend sa place */
            break;
        }
    }
    pthread_mutex_unlock(&tracked_lock);
}

/* Ferme un bout de tuyau du chef et l'oublie. */
static void close_tracked(FILE **stream) {
    if (*stream != NULL) {
        untrack_pipe(fileno(*stream));
        fclose(*stream);
        *stream = NULL;
    }
}

/* Lance un processus ouvrier relie au chef par deux tuyaux :
 * to_child (chef -> ouvrier) et from_child (ouvrier -> chef).
 * fork() cree l'enfant ; l'enfant ferme les tuyaux des autres ouvriers, puis
 * se relance avec --worker (exec). Le parent garde ses deux bouts en FILE*.
 * Rend 1 si ok. */
int pf_process_spawn_worker(PfProcess *process, PfWorkerFunction worker) {
    int to_child[2];   /* [0] = bout lecture, [1] = bout ecriture */
    int from_child[2];

    if (pipe(to_child) != 0) {
        return 0;
    }
    if (pipe(from_child) != 0) {
        close(to_child[0]);
        close(to_child[1]);
        return 0;
    }

    /* fork copie tout le processus, y compris le texte pas encore affiche.
     * On vide donc les tampons avant, sinon ce texte sortirait deux fois. */
    fflush(stdout);
    fflush(stderr);

    /* On garde le verrou pendant le fork : la liste ne bouge pas pendant
     * que l'enfant la recopie. */
    pthread_mutex_lock(&tracked_lock);
    pid_t pid = fork();
    if (pid < 0) { /* echec */
        pthread_mutex_unlock(&tracked_lock);
        close(to_child[0]);
        close(to_child[1]);
        close(from_child[0]);
        close(from_child[1]);
        return 0;
    }

    if (pid == 0) {
        /* ===== Ici, nous sommes dans l'ENFANT (l'ouvrier) ===== */
        /* Fermer les tuyaux des ouvriers precedents, copies par fork. On ne
         * reprend pas le verrou : sa copie est restee fermee dans l'enfant. */
        for (int i = 0; i < tracked_count; i++) {
            if (tracked_pipes[i] != to_child[0] && tracked_pipes[i] != from_child[1]) {
                close(tracked_pipes[i]);
            }
        }
        close(to_child[1]);   /* l'enfant n'ecrit pas dans son tuyau d'entree */
        close(from_child[0]); /* ni ne lit son tuyau de sortie */

        /* Relancer notre propre programme avec --worker, comme sous Windows.
         * Pourquoi ne pas appeler worker() directement ? fork ne copie que le
         * thread qui l'appelle. Si le chef avait d'autres threads (c'est le
         * cas du moteur : lecture de stdin, travail en cours...), la norme
         * POSIX interdit a l'enfant de creer des threads ou d'utiliser malloc
         * avant un exec : un verrou tenu par un autre thread au moment du fork
         * resterait ferme pour toujours. Apres exec, l'ouvrier repart d'un
         * programme neuf, avec un seul thread, et peut tout faire.
         * Les tuyaux deviennent son stdin (0) et son stdout (1). */
        if (dup2(to_child[0], 0) >= 0 && dup2(from_child[1], 1) >= 0) {
            close(to_child[0]);
            close(from_child[1]);
            execl("/proc/self/exe", "file_engine", "--worker", (char *)NULL);
            /* exec a echoue (pas de /proc ?) : on reprend l'ancienne methode
             * ci-dessous, avec les tuyaux deja places en 0 et 1. */
            to_child[0] = 0;
            from_child[1] = 1;
        }

        FILE *input = fdopen(to_child[0], "r");
        FILE *output = fdopen(from_child[1], "w");
        int code = (input != NULL && output != NULL) ? worker(input, output) : 1;
        if (output != NULL) {
            fflush(output);
        }
        _exit(code); /* on quitte sans toucher aux affaires copiees du chef */
    }

    /* ===== Ici, nous sommes dans le PARENT (le chef) ===== */
    pthread_mutex_unlock(&tracked_lock);
    close(to_child[0]);   /* le chef ne lit pas le tuyau d'entree de l'enfant */
    close(from_child[1]); /* ni n'ecrit dans son tuyau de sortie */
    track_pipe(to_child[1]);   /* les futurs enfants devront fermer ces deux bouts */
    track_pipe(from_child[0]);
    process->pid = pid;
    process->to_child = fdopen(to_child[1], "w");
    process->from_child = fdopen(from_child[0], "r");
    return process->to_child != NULL && process->from_child != NULL;
}

/* Ferme les tuyaux du chef, attend la fin de l'ouvrier et rend son code de
 * sortie (0 = tout va bien, -1 = arret anormal). */
int pf_process_wait(PfProcess *process) {
    int status = 0;
    close_tracked(&process->to_child);
    close_tracked(&process->from_child);
    if (waitpid(process->pid, &status, 0) < 0) {
        return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* Ferme le tuyau d'ordres : l'ouvrier verra la fin de son entree. */
void pf_process_close_input(PfProcess *process) {
    close_tracked(&process->to_child);
}


/* ---------- Fichiers et dossiers ---------- */

FILE *pf_open_for_reading(const char *path) {
    return fopen(path, "rb"); /* "rb" : lecture, octets bruts */
}

/* Se place a l'octet `offset` du fichier (fseeko accepte les fichiers > 2 Go). */
int pf_seek(FILE *file, int64_t offset) {
    return fseeko(file, (off_t)offset, SEEK_SET) == 0;
}

/* Appelle callback(nom, est_un_dossier, taille, context) pour chaque element
 * du dossier (sauf "." et ".."). Les liens symboliques sont ignores. Le
 * parcours s'arrete si callback rend 0. Rend 0 si le dossier ne s'ouvre pas. */
int pf_list_directory(const char *path, PfDirectoryCallback callback, void *context) {
    DIR *directory = opendir(path);
    if (directory == NULL) {
        return 0;
    }

    size_t path_length = strlen(path);
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL) {
        const char *name = entry->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
            continue; /* "." = ce dossier, ".." = le parent : on les saute */
        }

        /* On construit le chemin complet "dossier/nom" pour interroger lstat. */
        size_t name_length = strlen(name);
        char *full = malloc(path_length + name_length + 2);
        if (full == NULL) {
            break;
        }
        memcpy(full, path, path_length);
        full[path_length] = '/';
        memcpy(full + path_length + 1, name, name_length + 1);

        struct stat info;
        int keep_going = 1;
        if (lstat(full, &info) == 0) {
            /* lstat ne suit pas les raccourcis (liens symboliques) :
             * on les ignore, pour ne jamais tourner en rond. */
            if (S_ISDIR(info.st_mode)) {
                keep_going = callback(name, 1, 0, context);
            } else if (S_ISREG(info.st_mode)) {
                keep_going = callback(name, 0, (int64_t)info.st_size, context);
            }
        }
        free(full);
        if (!keep_going) {
            break;
        }
    }
    closedir(directory);
    return 1;
}

/* ---------- Divers ---------- */

double pf_now_ms(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now); /* horloge qui ne recule jamais */
    return (double)now.tv_sec * 1000.0 + (double)now.tv_nsec / 1000000.0;
}

/* Mode binaire ("\n" ecrit tel quel) : utile seulement sous Windows. */
void pf_set_binary_mode(FILE *file) {
    (void)file; /* sous Linux, il n'y a rien a faire */
}