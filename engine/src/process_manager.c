#include "process_manager.h"

#include "platform.h"
#include "protocol.h" /* protocol_json_parse : lecture JSON protegee par un verrou */
#include "search.h"
#include "thread_manager.h"

#include <cJSON.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ======================================================================
 * Outils communs au chef et a l'ouvrier
 * ====================================================================== */

/* Lit une ligne entiere, quelle que soit sa longueur : *buffer grandit si
 * besoin (un chemin ou une ligne trouvee peut etre tres long).
 * Rend 1 si une ligne a ete lue (sans le "\n" ni le "\r" final), 0 quand le
 * tuyau est ferme et vide. */
static int read_line(FILE *input, char **buffer, size_t *capacity) {
    if (*buffer == NULL) {
        *capacity = 4096;
        *buffer = (char *)malloc(*capacity);
        if (*buffer == NULL) {
            return 0;
        }
    }

    size_t length = 0;
    for (;;) {
        if (fgets(*buffer + length, (int)(*capacity - length), input) == NULL) {
            if (length == 0) {
                return 0; /* fin du tuyau */
            }
            break; /* derniere ligne, sans "\n" */
        }
        length += strlen(*buffer + length);
        if (length > 0 && (*buffer)[length - 1] == '\n') {
            break; /* ligne complete */
        }
        if (length + 1 >= *capacity) {
            /* Le tampon est plein et la ligne n'est pas finie : on double. */
            size_t bigger = *capacity * 2;
            char *grown = (char *)realloc(*buffer, bigger);
            if (grown == NULL) {
                return 0;
            }
            *buffer = grown;
            *capacity = bigger;
        }
    }

    while (length > 0 && ((*buffer)[length - 1] == '\n' || (*buffer)[length - 1] == '\r')) {
        (*buffer)[--length] = '\0';
    }
    return 1;
}

/* Ecrit un objet JSON sur une seule ligne. Rend 1 si l'ecriture a reussi. */
static int write_json_line(FILE *output, const cJSON *message) {
    char *text = cJSON_PrintUnformatted(message);
    if (text == NULL) {
        return 0;
    }
    int ok = fputs(text, output) >= 0 && fputc('\n', output) != EOF;
    free(text);
    return ok;
}

/* ======================================================================
 * COTE CHEF
 * ====================================================================== */

/* Tout ce qu'un thread "lien" du chef doit savoir sur SON ouvrier.
 * Un lien par ouvrier : chaque lien ecrit dans le tuyau de son ouvrier et
 * lit le sien. Deux liens ne touchent jamais au meme tuyau, donc pas de
 * verrou ici. Le seul objet partage est l'aggregator, qui a son propre verrou. */
typedef struct {
    int worker_number;      /* numero de l'ouvrier dans assignment */
    PfProcess process;      /* le processus et ses deux tuyaux */
    int started;            /* 1 si le processus a ete lance */
    PfThread thread;
    int thread_started;     /* 1 si le thread lien tourne (a joindre) */

    const FileList *files;
    const int *assignment;
    const char *keyword;
    int case_sensitive;
    int threads;
    Aggregator *aggregator;
    const CancelFlag *cancel;

    int got_end;            /* l'ouvrier a envoye {"end":true} : il a tout fini */
    int cancel_sent;        /* {"cancel":true} deja envoye a l'ouvrier */
} WorkerLink;

/* Envoie a l'ouvrier sa commande, ses fichiers, puis {"end":true}. */
static int send_job(WorkerLink *link) {
    FILE *out = link->process.to_child;
    int ok = 1;

    cJSON *header = cJSON_CreateObject();
    ok = header != NULL &&
         cJSON_AddStringToObject(header, "keyword", link->keyword) != NULL &&
         cJSON_AddBoolToObject(header, "case_sensitive", link->case_sensitive) != NULL &&
         cJSON_AddNumberToObject(header, "threads", link->threads) != NULL &&
         write_json_line(out, header);
    cJSON_Delete(header);

    /* Seulement les fichiers que le scheduler a donnes a cet ouvrier. */
    for (size_t i = 0; ok && i < link->files->count; i++) {
        if (link->assignment[i] != link->worker_number) {
            continue;
        }
        cJSON *file = cJSON_CreateObject();
        ok = file != NULL &&
             cJSON_AddNumberToObject(file, "index", (double)i) != NULL &&
             cJSON_AddStringToObject(file, "path", link->files->items[i].path) != NULL &&
             write_json_line(out, file);
        cJSON_Delete(file);
    }

    ok = ok && fputs("{\"end\":true}\n", out) >= 0;
    return fflush(out) == 0 && ok;
}

/* Transmet l'annulation a l'ouvrier, une seule fois. */
static void forward_cancel_if_needed(WorkerLink *link) {
    if (!link->cancel_sent && link->process.to_child != NULL && cancel_flag_is_set(link->cancel)) {
        fputs("{\"cancel\":true}\n", link->process.to_child);
        fflush(link->process.to_child);
        link->cancel_sent = 1;
    }
}

/* Traite un message de l'ouvrier : le donne a l'aggregator. */
static void handle_worker_message(WorkerLink *link, const cJSON *message) {
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(message, "end"))) {
        link->got_end = 1;
        /* On ferme son tuyau d'entree : l'ouvrier attend cette fin pour
         * quitter (il surveille son entree au cas ou "cancel" arriverait). */
        pf_process_close_input(&link->process);
        return;
    }

    const cJSON *type = cJSON_GetObjectItemCaseSensitive(message, "type");
    const cJSON *index = cJSON_GetObjectItemCaseSensitive(message, "index");
    if (!cJSON_IsString(type) || !cJSON_IsNumber(index) || index->valuedouble < 0 ||
        index->valuedouble >= (double)link->files->count) {
        return; /* message mal forme : on l'ignore */
    }
    size_t i = (size_t)index->valuedouble;
    if (link->assignment[i] != link->worker_number) {
        return; /* ce fichier n'etait pas a cet ouvrier : on l'ignore */
    }
    const char *path = link->files->items[i].path;

    if (strcmp(type->valuestring, "match") == 0) {
        const cJSON *line = cJSON_GetObjectItemCaseSensitive(message, "line");
        const cJSON *content = cJSON_GetObjectItemCaseSensitive(message, "content");
        if (cJSON_IsNumber(line) && cJSON_IsString(content)) {
            aggregator_on_match(path, line->valueint, content->valuestring, link->aggregator);
        }
    } else if (strcmp(type->valuestring, "done") == 0) {
        int ok = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(message, "ok"));
        if (!ok) {
            fprintf(stderr, "Fichier %s illisible\n", path);
        }
        aggregator_file_done(link->aggregator, ok);
    }
}

/* Le thread lien : envoie le travail a l'ouvrier, puis lit ses resultats
 * jusqu'a ce que l'ouvrier ferme son tuyau de sortie (il a quitte). */
static void link_loop(void *argument) {
    WorkerLink *link = (WorkerLink *)argument;

    if (!send_job(link)) {
        /* Tuyau casse : l'ouvrier est mort. La lecture ci-dessous verra tout
         * de suite la fin, et got_end restera a 0 (erreur signalee). */
        pf_process_close_input(&link->process);
    }
    forward_cancel_if_needed(link); /* cancel arrive pendant le lancement */

    char *line = NULL;
    size_t capacity = 0;
    while (read_line(link->process.from_child, &line, &capacity)) {
        cJSON *message = protocol_json_parse(line);
        if (message != NULL) {
            handle_worker_message(link, message);
            cJSON_Delete(message);
        }
        /* Annulation : verifiee a chaque message recu. L'ouvrier envoie au
         * moins un "done" par fichier, donc le delai est d'un fichier au
         * plus, comme pour les threads. */
        forward_cancel_if_needed(link);
    }
    free(line);
}

int process_manager_run_search(const FileList *files, const int *assignment, int workers,
                               const char *keyword, int case_sensitive, int threads_per_process,
                               Aggregator *aggregator, const CancelFlag *cancel) {
    if (files == NULL || assignment == NULL || workers < 1 || keyword == NULL || aggregator == NULL) {
        return 0;
    }

    WorkerLink *links = (WorkerLink *)calloc((size_t)workers, sizeof(WorkerLink));
    if (links == NULL) {
        return 0;
    }

    /* Quels ouvriers ont au moins un fichier ? Pas de processus pour rien. */
    for (size_t i = 0; i < files->count; i++) {
        if (assignment[i] >= 0 && assignment[i] < workers) {
            links[assignment[i]].started = -1; /* -1 = "a lancer" (provisoire) */
        }
    }

    /* 1. Lancer TOUS les ouvriers avant de demarrer le moindre thread lien.
     *    Sous Linux, fork() ne copie que le thread qui l'appelle : si un autre
     *    thread du chef tenait un verrou a ce moment-la, l'ouvrier heriterait
     *    d'un verrou ferme pour toujours. Tant qu'aucun lien ne tourne, il n'y
     *    a pas ce risque. */
    int launched = 0;
    int failed = 0;
    for (int w = 0; w < workers && !failed; w++) {
        if (links[w].started != -1) {
            links[w].started = 0;
            continue;
        }
        links[w].started = 0;
        links[w].worker_number = w;
        links[w].files = files;
        links[w].assignment = assignment;
        links[w].keyword = keyword;
        links[w].case_sensitive = case_sensitive;
        links[w].threads = threads_per_process < 1 ? 1 : threads_per_process;
        links[w].aggregator = aggregator;
        links[w].cancel = cancel;
        if (pf_process_spawn_worker(&links[w].process, process_manager_worker_main)) {
            links[w].started = 1;
            launched++;
        } else {
            failed = 1;
        }
    }

    if (failed || launched == 0) {
        /* Tout ou rien : si un ouvrier n'a pas pu demarrer, on arrete ceux qui
         * tournent deja (ils voient leur entree se fermer sans commande et
         * quittent) et on laisse l'appelant faire le travail avec des threads. */
        for (int w = 0; w < workers; w++) {
            if (links[w].started == 1) {
                pf_process_wait(&links[w].process);
            }
        }
        free(links);
        return 0;
    }

    /* 2. Un thread lien par ouvrier. Si un thread ne peut pas etre cree, on
     *    fait le travail de ce lien ici meme, apres avoir lance les autres. */
    for (int w = 0; w < workers; w++) {
        if (links[w].started == 1) {
            links[w].thread_started = pf_thread_start(&links[w].thread, link_loop, &links[w]);
        }
    }
    for (int w = 0; w < workers; w++) {
        if (links[w].started == 1 && !links[w].thread_started) {
            link_loop(&links[w]);
        }
    }

    /* 3. Attendre les liens, puis les processus. */
    int all_ok = 1;
    for (int w = 0; w < workers; w++) {
        if (links[w].thread_started) {
            pf_thread_join(links[w].thread);
        }
    }
    for (int w = 0; w < workers; w++) {
        if (links[w].started == 1) {
            if (!links[w].got_end) {
                all_ok = 0; /* l'ouvrier s'est arrete sans dire "end" */
            }
            if (pf_process_wait(&links[w].process) != 0) {
                all_ok = 0; /* code de sortie anormal */
            }
        }
    }

    free(links);
    return all_ok ? launched : -1;
}

/* ======================================================================
 * COTE OUVRIER
 * ====================================================================== */

/* Le travail d'un ouvrier : sa commande et ses fichiers. */
typedef struct {
    char *keyword;
    int case_sensitive;
    int threads;

    size_t count;       /* nombre de fichiers recus */
    size_t capacity;
    size_t *indexes;    /* indexes[k] = numero du fichier k dans la liste du CHEF */
    char **paths;       /* paths[k] = son chemin */

    FILE *input;        /* surveille pour "cancel" pendant le travail */
    FILE *output;       /* partage par tous les threads de l'ouvrier... */
    PfMutex output_lock;/* ...donc protege : une ligne JSON entiere a la fois */
    CancelFlag cancel;  /* leve si le chef envoie {"cancel":true} */
} WorkerJob;

/* Ce que le callback de search_file doit connaitre pour un fichier. */
typedef struct {
    WorkerJob *job;
    size_t index; /* numero du fichier chez le chef */
} MatchTarget;

/* Copie une chaine dans une nouvelle zone memoire (a liberer avec free). */
static char *copy_string(const char *text) {
    size_t length = strlen(text) + 1;
    char *copy = (char *)malloc(length);
    if (copy != NULL) {
        memcpy(copy, text, length);
    }
    return copy;
}

/* Ajoute un fichier recu du chef a la liste de l'ouvrier (les tableaux
 * doublent quand ils sont pleins). Rend 1 si ok, 0 si la memoire manque. */
static int add_file(WorkerJob *job, size_t index, const char *path) {
    if (job->count == job->capacity) {
        size_t bigger = job->capacity == 0 ? 64 : job->capacity * 2;
        size_t *indexes = (size_t *)realloc(job->indexes, bigger * sizeof(size_t));
        if (indexes == NULL) {
            return 0;
        }
        job->indexes = indexes;
        char **paths = (char **)realloc(job->paths, bigger * sizeof(char *));
        if (paths == NULL) {
            return 0;
        }
        job->paths = paths;
        job->capacity = bigger;
    }
    char *copy = copy_string(path);
    if (copy == NULL) {
        return 0;
    }
    job->indexes[job->count] = index;
    job->paths[job->count] = copy;
    job->count++;
    return 1;
}

/* Libere tout ce que l'ouvrier a reserve (chemins, tableaux, mot-cle). */
static void free_job(WorkerJob *job) {
    for (size_t k = 0; k < job->count; k++) {
        free(job->paths[k]);
    }
    free(job->paths);
    free(job->indexes);
    free(job->keyword);
}

/* Envoie un message au chef. flush = 1 pour l'envoyer tout de suite
 * (fin d'un fichier, fin du travail) ; les "match" attendent le prochain
 * flush, ce qui evite un appel systeme par ligne trouvee. */
static void worker_send(WorkerJob *job, const cJSON *message, int flush) {
    char *text = cJSON_PrintUnformatted(message);
    if (text == NULL) {
        return;
    }
    pf_mutex_lock(&job->output_lock);
    fputs(text, job->output);
    fputc('\n', job->output);
    if (flush) {
        fflush(job->output);
    }
    pf_mutex_unlock(&job->output_lock);
    free(text);
}

/* Callback de search_file (meme forme que MatchCallback). */
static void worker_on_match(const char *file, int line, const char *content, void *user) {
    (void)file; /* le chef connait deja le chemin grace a l'index */
    MatchTarget *target = (MatchTarget *)user;
    cJSON *message = cJSON_CreateObject();
    if (message == NULL) {
        return;
    }
    cJSON_AddStringToObject(message, "type", "match");
    cJSON_AddNumberToObject(message, "index", (double)target->index);
    cJSON_AddNumberToObject(message, "line", line);
    cJSON_AddStringToObject(message, "content", content);
    worker_send(target->job, message, 0);
    cJSON_Delete(message);
}

/* Tache du thread_manager : chercher dans le fichier numero k de l'ouvrier. */
static int worker_task(size_t k, void *user) {
    WorkerJob *job = (WorkerJob *)user;
    MatchTarget target = { job, job->indexes[k] };
    int n = search_file(job->paths[k], job->keyword, job->case_sensitive, worker_on_match, &target);

    cJSON *message = cJSON_CreateObject();
    if (message != NULL) {
        cJSON_AddStringToObject(message, "type", "done");
        cJSON_AddNumberToObject(message, "index", (double)job->indexes[k]);
        cJSON_AddBoolToObject(message, "ok", n >= 0);
        worker_send(job, message, 1);
        cJSON_Delete(message);
    }
    return n >= 0 ? 0 : 1;
}

/* Thread de surveillance : pendant le travail, lit l'entree de l'ouvrier.
 * Si le chef envoie {"cancel":true}, leve le drapeau que le thread_manager
 * regarde avant chaque fichier. S'arrete quand le chef ferme le tuyau. */
static void watch_for_cancel(void *argument) {
    WorkerJob *job = (WorkerJob *)argument;
    char *line = NULL;
    size_t capacity = 0;
    while (read_line(job->input, &line, &capacity)) {
        cJSON *message = protocol_json_parse(line);
        if (message != NULL && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(message, "cancel"))) {
            cancel_flag_request(&job->cancel);
        }
        cJSON_Delete(message);
    }
    free(line);
}

/* Le programme d'un processus ouvrier, en 6 etapes :
 * 1. lire la commande ; 2. lire les fichiers jusqu'a {"end":true} ;
 * 3. lancer le thread qui surveille "cancel" ; 4. faire le travail avec le
 * thread_manager ; 5. envoyer {"end":true} ; 6. attendre que le chef ferme
 * notre entree, puis quitter. Rend 0 si tout s'est bien passe. */
int process_manager_worker_main(FILE *input, FILE *output) {
    WorkerJob job;
    memset(&job, 0, sizeof(job));
    job.input = input;
    job.output = output;
    cancel_flag_reset(&job.cancel);

    char *line = NULL;
    size_t capacity = 0;

    /* 1. La commande : {"keyword":...,"case_sensitive":...,"threads":...} */
    if (!read_line(input, &line, &capacity)) {
        free(line);
        return 2; /* entree fermee sans commande : le chef a renonce */
    }
    cJSON *header = protocol_json_parse(line);
    const cJSON *keyword = cJSON_GetObjectItemCaseSensitive(header, "keyword");
    const cJSON *threads = cJSON_GetObjectItemCaseSensitive(header, "threads");
    if (!cJSON_IsString(keyword) || keyword->valuestring[0] == '\0' ||
        (job.keyword = copy_string(keyword->valuestring)) == NULL) {
        cJSON_Delete(header);
        free(line);
        return 2;
    }
    job.case_sensitive = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(header, "case_sensitive"));
    job.threads = cJSON_IsNumber(threads) && threads->valueint > 0 ? threads->valueint : 1;
    cJSON_Delete(header);

    /* 2. Les fichiers, jusqu'a {"end":true} */
    int got_end = 0;
    int out_of_memory = 0;
    while (!got_end && read_line(input, &line, &capacity)) {
        cJSON *message = protocol_json_parse(line);
        if (message == NULL) {
            continue;
        }
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(message, "end"))) {
            got_end = 1;
        } else {
            const cJSON *index = cJSON_GetObjectItemCaseSensitive(message, "index");
            const cJSON *path = cJSON_GetObjectItemCaseSensitive(message, "path");
            if (cJSON_IsNumber(index) && index->valuedouble >= 0 && cJSON_IsString(path) &&
                !add_file(&job, (size_t)index->valuedouble, path->valuestring)) {
                out_of_memory = 1;
            }
        }
        cJSON_Delete(message);
    }
    free(line);
    if (!got_end || out_of_memory) {
        free_job(&job);
        return 2; /* liste incomplete : on ne renvoie rien, le chef verra l'erreur */
    }

    /* 3. Surveiller l'arrivee d'un "cancel" pendant le travail. */
    pf_mutex_init(&job.output_lock);
    PfThread watcher;
    int watching = pf_thread_start(&watcher, watch_for_cancel, &job);

    /* 4. Le travail : job.threads threads se partagent les fichiers. */
    int code = 0;
    if (job.count > 0 && thread_manager_run(job.count, job.threads, worker_task, &job, &job.cancel) < 0) {
        code = 4; /* aucun thread n'a pu demarrer */
    }

    /* 5. Prevenir le chef que tout est fini. */
    pf_mutex_lock(&job.output_lock);
    fputs("{\"end\":true}\n", output);
    fflush(output);
    pf_mutex_unlock(&job.output_lock);

    /* 6. Attendre le thread de surveillance : il s'arrete quand le chef
     *    ferme notre entree, ce qu'il fait des qu'il recoit "end". On ne
     *    quitte pas avant : sous Windows, quitter pendant qu'un thread est
     *    bloque dans fgets(stdin) peut bloquer la fin du programme. */
    if (watching) {
        pf_thread_join(watcher);
    }
    pf_mutex_destroy(&job.output_lock);
    free_job(&job);
    return code;
}
