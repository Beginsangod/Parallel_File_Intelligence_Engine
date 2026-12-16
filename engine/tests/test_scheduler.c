#include "scheduler.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Fabrique une fausse liste de fichiers avec les tailles donnees.
 * Pas besoin de vrais fichiers : le scheduler ne regarde que les tailles. */
static void make_list(FileList *list, const int64_t *sizes, size_t count) {
    file_list_init(list);
    list->items = malloc((count + 1) * sizeof(FileEntry));
    assert(list->items != NULL);
    list->capacity = count + 1;
    for (size_t i = 0; i < count; i++) {
        char name[32];
        snprintf(name, sizeof(name), "file_%d.txt", (int)i);
        list->items[i].path = malloc(strlen(name) + 1);
        assert(list->items[i].path != NULL);
        strcpy(list->items[i].path, name);
        list->items[i].size = sizes[i];
        list->total_bytes += sizes[i];
        list->count++;
    }
}

/* Chaque case est un numero de processus valide ; rend la charge de chaque processus. */
static void loads_of(const FileList *list, const int *assignment, int workers, int64_t *loads) {
    for (int w = 0; w < workers; w++) {
        loads[w] = 0;
    }
    for (size_t i = 0; i < list->count; i++) {
        assert(assignment[i] >= 0 && assignment[i] < workers);
        loads[assignment[i]] += list->items[i].size;
    }
}

/* L'exemple du cours : 900, 500, 400, 300, 100 pour 2 processus -> 1200 et 1000. */
static void test_course_example(void) {
    const int64_t sizes[] = {300, 900, 100, 500, 400};
    FileList list;
    make_list(&list, sizes, 5);

    int *assignment = scheduler_assign_by_size(&list, 2);
    assert(assignment != NULL);

    int64_t loads[2];
    loads_of(&list, assignment, 2, loads);
    assert(loads[0] == 1200);
    assert(loads[1] == 1000);

    /* La liste n'a pas bouge : meme ordre, memes tailles. */
    for (size_t i = 0; i < list.count; i++) {
        assert(list.items[i].size == sizes[i]);
    }
    /* Le plus gros fichier (900, en position 1) va au processus 0. */
    assert(assignment[1] == 0);

    free(assignment);
    file_list_free(&list);
}

/* Plus de processus que de fichiers : chaque fichier a son propre processus. */
static void test_more_workers_than_files(void) {
    const int64_t sizes[] = {10, 20};
    FileList list;
    make_list(&list, sizes, 2);

    int *assignment = scheduler_assign_by_size(&list, 4);
    assert(assignment != NULL);
    assert(assignment[0] != assignment[1]);
    int64_t loads[4];
    loads_of(&list, assignment, 4, loads);

    free(assignment);
    file_list_free(&list);
}

/* Un seul processus : tout va au processus 0. */
static void test_single_worker(void) {
    const int64_t sizes[] = {5, 15, 25};
    FileList list;
    make_list(&list, sizes, 3);

    int *assignment = scheduler_assign_by_size(&list, 1);
    assert(assignment != NULL);
    for (size_t i = 0; i < list.count; i++) {
        assert(assignment[i] == 0);
    }

    free(assignment);
    file_list_free(&list);
}

/* Beaucoup de fichiers identiques : la charge se repartit a 1 fichier pres. */
static void test_even_spread(void) {
    int64_t sizes[100];
    for (int i = 0; i < 100; i++) {
        sizes[i] = 7;
    }
    FileList list;
    make_list(&list, sizes, 100);

    int *assignment = scheduler_assign_by_size(&list, 8);
    assert(assignment != NULL);
    int64_t loads[8];
    loads_of(&list, assignment, 8, loads);
    for (int w = 0; w < 8; w++) {
        assert(loads[w] == 12 * 7 || loads[w] == 13 * 7); /* 100 = 8 x 12 + 4 */
    }

    free(assignment);
    file_list_free(&list);
}

/* Cas limites : liste vide (tableau rendu, vide) et 0 processus (refuse). */
static void test_edge_cases(void) {
    FileList empty;
    file_list_init(&empty);
    int *assignment = scheduler_assign_by_size(&empty, 3);
    assert(assignment != NULL);
    free(assignment);

    const int64_t sizes[] = {1};
    FileList list;
    make_list(&list, sizes, 1);
    assert(scheduler_assign_by_size(&list, 0) == NULL);
    assert(scheduler_assign_by_size(NULL, 2) == NULL);
    file_list_free(&list);
}

int main(void) {
    test_course_example();
    test_more_workers_than_files();
    test_single_worker();
    test_even_spread();
    test_edge_cases();
    puts("scheduler tests passed");
    return 0;
}