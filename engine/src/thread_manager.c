#include "thread_manager.h"
#include <platform.h>
#include <stdlib.h>

/* Ce que tous les threads partagent : le prochain element a distribuer,
 * le nombre de succes, la tache a faire, et le verrou qui protege tout ca. */
typedef struct {
    size_t item_count;
    size_t next;            /* prochain indice à distribuer */
    int succeeded;          /* nombre de tâches qui ont retourné 0 */
    ThreadTask task;
    void *user;
    const CancelFlag *cancel;
    PfMutex lock;           /* protège next et succeeded */
} SharedState;

/* Remplit l'etat partage avant de lancer les threads. */
static void SharedState_init(SharedState *shared, size_t item_count, ThreadTask task, void *user,const CancelFlag *cancel) {
    shared->item_count = item_count;
    shared->next = 0;
    shared->succeeded = 0;
    shared->task = task;
    shared->user = user;
    shared->cancel = cancel;
}

/* Boucle de chaque thread : sous le verrou, prendre le numero suivant
 * (state->next++) ; hors du verrou, faire la tache sur cet element ; recommencer.
 * Le thread s'arrete quand tout est distribue ou quand l'annulation est
 * demandee. Un thread rapide prend donc plus d'elements qu'un lent :
 * la charge s'equilibre toute seule. */
static void worker_loop(void *argument) {
    SharedState *state = (SharedState *)argument;
    size_t index;
    for (;;)
    {
        pf_mutex_lock(&state->lock);
        int stop = cancel_flag_is_set(state->cancel);
        if (stop || state->next >= state->item_count)
        {
            pf_mutex_unlock(&state->lock);
            return;
        }
        index = state->next++;
        pf_mutex_unlock(&state->lock);
        if (state->task(index, state->user) == 0) {
            pf_mutex_lock(&state->lock);
            state->succeeded++;
            pf_mutex_unlock(&state->lock);
        }
    }
}

/* Lance `threads` threads (au moins 1, jamais plus que d'elements) sur
 * worker_loop, attend qu'ils aient tous fini (join) et rend le nombre de
 * taches reussies. Voir thread_manager.h. */
int thread_manager_run(size_t item_count, int threads, ThreadTask task, void *context, const CancelFlag *cancel) {
    if (item_count == 0) {
        return 0;
    }

    if (threads < 1) {
        threads = 1;
    } else if (threads > (int)item_count)
    {
        threads = (int)item_count;
    }
    
    SharedState state;
    SharedState_init(&state, item_count, task, context, cancel);
    pf_mutex_init(&state.lock);

    PfThread *handles = malloc(threads * sizeof(PfThread));
    if(handles == NULL) {
        pf_mutex_destroy(&state.lock);
        return -1;
    }

    int started = 0;
    
    for (int i = 0; i < threads; i++)
    {
        if (!pf_thread_start(&handles[i], worker_loop, &state)) {
            break;
        }
        started++;
    }

    for (int i = 0; i < started; i++)
    {
        pf_thread_join(handles[i]);
    }

    pf_mutex_destroy(&state.lock);
    free(handles);
    return state.succeeded;
}