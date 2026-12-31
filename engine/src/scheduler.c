#include "scheduler.h"

#include "process_manager.h"
#include "search.h"
#include "thread_manager.h"

#include <stdio.h>
#include <stdlib.h>

/* On ne trie pas la liste elle-meme (elle est en lecture seule) : on trie
 * a cote une liste de paires (taille, numero du fichier). */
typedef struct {
    int64_t size;
    size_t index;
} SizedIndex;

/* Pour qsort : le plus gros d'abord. A taille egale, le plus petit numero
 * d'abord, pour que la repartition soit toujours la meme. */
static int bigger_first(const void *left, const void *right) {
    const SizedIndex *a = left;
    const SizedIndex *b = right;
    if (a->size > b->size) return -1;
    if (a->size < b->size) return 1;
    if (a->index < b->index) return -1;
    if (a->index > b->index) return 1;
    return 0;
}

/* Methode LPT (voir scheduler.h) : trier les fichiers du plus gros au plus
 * petit, puis donner chacun au processus le moins charge en octets. */
int *scheduler_assign_by_size(const FileList *files, int workers) {
    if (files == NULL || workers < 1) {
        return NULL;
    }
    size_t count = files->count;

    /* + 1 : evite malloc(0) quand la liste est vide. */
    int *assignment = malloc((count + 1) * sizeof(int));
    SizedIndex *order = malloc((count + 1) * sizeof(SizedIndex));
    int64_t *load = calloc((size_t)workers, sizeof(int64_t)); /* octets deja donnes a chaque processus */
    if (assignment == NULL || order == NULL || load == NULL) {
        free(assignment);
        free(order);
        free(load);
        return NULL;
    }

    /* 1. Les paires (taille, numero), triees du plus gros au plus petit. */
    for (size_t i = 0; i < count; i++) {
        order[i].size = files->items[i].size;
        order[i].index = i;
    }
    qsort(order, count, sizeof(SizedIndex), bigger_first);

    /* 2. Chaque fichier, du plus gros au plus petit, va au processus le
     *    moins charge pour l'instant. On note la reponse a la place du
     *    fichier dans la liste d'origine. */
    for (size_t k = 0; k < count; k++) {
        int lightest = 0;
        for (int w = 1; w < workers; w++) {
            if (load[w] < load[lightest]) {
                lightest = w;
            }
        }
        assignment[order[k].index] = lightest;
        load[lightest] += order[k].size;
    }

    free(order);
    free(load);
    return assignment;
}

/* ---------- scheduler_run_search ---------- */

/* Au-dela, lancer plus de processus n'apporte rien et fatigue la machine. */
#define SCHEDULER_MAX_PROCESSES 32

/* Recherche avec des threads seulement, dans ce processus. */
typedef struct {
    const FileList *files;
    const char *keyword;
    int case_sensitive;
    Aggregator *aggregator;
} LocalSearch;

/* Tache du thread_manager : chercher dans le fichier numero index. */
static int local_search_task(size_t index, void *user) {
    LocalSearch *search = (LocalSearch *)user;
    const char *path = search->files->items[index].path;
    int n = search_file(path, search->keyword, search->case_sensitive,
                        aggregator_on_match, search->aggregator);
    aggregator_file_done(search->aggregator, n >= 0);
    if (n < 0) {
        fprintf(stderr, "Fichier %s illisible\n", path);
        return 1;
    }
    return 0;
}

static int run_with_threads(const ProtocolRequest *request, const FileList *files,
                            Aggregator *aggregator, const CancelFlag *cancel) {
    LocalSearch search = { files, request->keyword, request->case_sensitive, aggregator };
    int threads = request->threads_per_process < 1 ? 1 : request->threads_per_process;
    return thread_manager_run(files->count, threads, local_search_task, &search, cancel) < 0 ? -1 : 0;
}

int scheduler_run_search(const ProtocolRequest *request, const FileList *files,
                         Aggregator *aggregator, const CancelFlag *cancel) {
    if (request == NULL || files == NULL || aggregator == NULL ||
        request->keyword == NULL || request->keyword[0] == '\0') {
        return -1;
    }
    if (files->count == 0) {
        return 0; /* rien a chercher */
    }

    /* Combien de processus ? Jamais plus que de fichiers (un ouvrier sans
     * fichier ne sert a rien), ni plus que SCHEDULER_MAX_PROCESSES. */
    int processes = request->processes;
    if (processes > SCHEDULER_MAX_PROCESSES) {
        processes = SCHEDULER_MAX_PROCESSES;
    }
    if ((size_t)processes > files->count) {
        processes = (int)files->count;
    }

    /* Decision du plan : pas d'ouvrier si processes <= 1. */
    if (processes > 1) {
        int *assignment = scheduler_assign_by_size(files, processes);
        if (assignment != NULL) {
            int result = process_manager_run_search(files, assignment, processes,
                                                    request->keyword, request->case_sensitive,
                                                    request->threads_per_process, aggregator, cancel);
            free(assignment);
            if (result > 0) {
                return 0;  /* les ouvriers ont tout fait */
            }
            if (result < 0) {
                return -1; /* un ouvrier s'est arrete en route */
            }
            /* result == 0 : aucun ouvrier n'a pu demarrer, rien n'a ete fait. */
        }
        fprintf(stderr, "processus ouvriers indisponibles : recherche avec des threads seulement\n");
    }

    return run_with_threads(request, files, aggregator, cancel);
}
