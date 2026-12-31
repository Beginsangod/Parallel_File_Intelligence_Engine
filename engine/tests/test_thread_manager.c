#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "thread_manager.h"
#include "platform.h"

#define N 1000

static int visits[N];          /* visits[i] = combien de fois i a été traité */
static PfMutex stats_lock;
static int total_calls;

/* Tache de test : compte combien de fois chaque element est traite (sous verrou). */
static int count_task(size_t index, void *user) {
    (void)user;
    pf_mutex_lock(&stats_lock);
    visits[index]++;
    total_calls++;
    pf_mutex_unlock(&stats_lock);
    return 0;
}

/* Tache de test : echoue pour les elements impairs (pour verifier le compte des succes). */
static int odd_fails(size_t index, void *user) {
    (void)user;
    return (index % 2 == 1) ? 1 : 0;
}

/* Remet les compteurs a zero avant chaque essai. */
static void reset(void) {
    for (int i = 0; i < N; i++) visits[i] = 0;
    total_calls = 0;
}

/* Verifie que chaque element a ete traite exactement une fois. */
static void check_each_once(void) {
    for (int i = 0; i < N; i++) assert(visits[i] == 1);
    assert(total_calls == N);
}

int main(void) {
    pf_mutex_init(&stats_lock);

    int thread_counts[] = {1, 2, 4, 8, 0, -3, 5000};
    for (size_t k = 0; k < sizeof(thread_counts) / sizeof(thread_counts[0]); k++) {
        reset();
        int ok = thread_manager_run(N, thread_counts[k], count_task, NULL, NULL);
        assert(ok == N);
        check_each_once();
    }

    /* aucun élément */
    reset();
    assert(thread_manager_run(0, 4, count_task, NULL, NULL) == 0);
    assert(total_calls == 0);

    /* la valeur de retour compte les succès */
    assert(thread_manager_run(10, 3, odd_fails, NULL, NULL) == 5);

    /* annulation avant le départ : rien ne doit être traité */
    reset();
    CancelFlag cancel = { 1 };
    assert(thread_manager_run(N, 4, count_task, NULL, &cancel) == 0);
    assert(total_calls == 0);

    pf_mutex_destroy(&stats_lock);
    printf("thread_manager: ok\n");
    return 0;
}