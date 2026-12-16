#include "scheduler.h"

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