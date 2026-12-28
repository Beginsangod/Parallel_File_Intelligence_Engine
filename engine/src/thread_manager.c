#include "thread_manager.h"
#include <platform.h>
#include <stdlib.h>

typedef struct {
    size_t item_count;
    size_t next;            /* prochain indice à distribuer */
    int succeeded;          /* nombre de tâches qui ont retourné 0 */
    ThreadTask task;
    void *user;
    const CancelFlag *cancel;
    PfMutex lock;           /* protège next et succeeded */
} SharedState;

static void SharedState_init(SharedState *shared, size_t item_count, ThreadTask task, void *user,const CancelFlag *cancel) {
    shared->item_count = item_count;
    shared->next = 0;
    shared->succeeded = 0;
    shared->task = task;
    shared->user = user;
    shared->cancel = cancel;
}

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