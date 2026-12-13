/* Active les fonctions POSIX (fork, fdopen, fseeko...) et les fichiers > 2 Go. */
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64

#include "platform.h"

#include <dirent.h>   /* opendir, readdir : lire un dossier */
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

static void *thread_trampoline(void *raw) {
    ThreadStart start = *(ThreadStart *)raw; /* on copie le paquet... */
    free(raw);                               /* ...puis on le rend */
    start.function(start.argument);          /* on fait le vrai travail */
    return NULL;
}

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

void pf_thread_join(PfThread thread) {
    pthread_join(thread, NULL); /* attend la fin du thread */
}

/* ---------- Verrous ---------- */

void pf_mutex_init(PfMutex *mutex) { pthread_mutex_init(mutex, NULL); }
void pf_mutex_lock(PfMutex *mutex) { pthread_mutex_lock(mutex); }
void pf_mutex_unlock(PfMutex *mutex) { pthread_mutex_unlock(mutex); }
void pf_mutex_destroy(PfMutex *mutex) { pthread_mutex_destroy(mutex); }

/* ---------- Processus ---------- */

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

    pid_t pid = fork();
    if (pid < 0) { /* echec */
        close(to_child[0]);
        close(to_child[1]);
        close(from_child[0]);
        close(from_child[1]);
        return 0;
    }

    if (pid == 0) {
        /* ===== Ici, nous sommes dans l'ENFANT (l'ouvrier) ===== */
        close(to_child[1]);   /* l'enfant n'ecrit pas dans son tuyau d'entree */
        close(from_child[0]); /* ni ne lit son tuyau de sortie */
        FILE *input = fdopen(to_child[0], "r");
        FILE *output = fdopen(from_child[1], "w");
        int code = (input != NULL && output != NULL) ? worker(input, output) : 1;
        if (output != NULL) {
            fflush(output);
        }
        _exit(code); /* on quitte sans toucher aux affaires copiees du chef */
    }

    /* ===== Ici, nous sommes dans le PARENT (le chef) ===== */
    close(to_child[0]);   /* le chef ne lit pas le tuyau d'entree de l'enfant */
    close(from_child[1]); /* ni n'ecrit dans son tuyau de sortie */
    process->pid = pid;
    process->to_child = fdopen(to_child[1], "w");
    process->from_child = fdopen(from_child[0], "r");
    return process->to_child != NULL && process->from_child != NULL;
}

int pf_process_wait(PfProcess *process) {
    int status = 0;
    if (process->to_child != NULL) {
        fclose(process->to_child);
        process->to_child = NULL;
    }
    if (process->from_child != NULL) {
        fclose(process->from_child);
        process->from_child = NULL;
    }
    if (waitpid(process->pid, &status, 0) < 0) {
        return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* ---------- Fichiers et dossiers ---------- */

FILE *pf_open_for_reading(const char *path) {
    return fopen(path, "rb"); /* "rb" : lecture, octets bruts */
}

int pf_seek(FILE *file, int64_t offset) {
    return fseeko(file, (off_t)offset, SEEK_SET) == 0;
}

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

void pf_set_binary_mode(FILE *file) {
    (void)file; /* sous Linux, il n'y a rien a faire */
}