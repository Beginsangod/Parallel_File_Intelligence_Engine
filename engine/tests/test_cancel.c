#include "cancel.h"
#include "platform.h"

#include <assert.h>
#include <stdio.h>

/* Un thread qui leve le drapeau, pour verifier qu'un AUTRE thread le voit. */
static void raise_flag(void *argument) {
    cancel_flag_request((CancelFlag *)argument);
}

int main(void) {
    pf_init();

    /* Initialisation directe, comme dans test_thread_manager.c */
    CancelFlag flag = { 0 };
    assert(!cancel_flag_is_set(&flag));

    cancel_flag_request(&flag);
    assert(cancel_flag_is_set(&flag));

    cancel_flag_reset(&flag);
    assert(!cancel_flag_is_set(&flag));

    /* NULL = travail non annulable : jamais annule, et pas de plantage. */
    assert(!cancel_flag_is_set(NULL));
    cancel_flag_request(NULL);
    cancel_flag_reset(NULL);

    /* Leve par un autre thread, vu ici apres le join. */
    PfThread thread;
    assert(pf_thread_start(&thread, raise_flag, &flag));
    pf_thread_join(thread);
    assert(cancel_flag_is_set(&flag));

    puts("cancel tests passed");
    return 0;
}
