#ifndef THREAD_MANAGER_H
#define THREAD_MANAGER_H
/* CancelFlag (drapeau d'annulation) est defini dans cancel.h.
 * thread_manager_run() devra le consulter pour arreter ses threads. */
#include "cancel.h"
#define ENGINE_TODO_THREADS 1
int thread_manager_available(void);
#endif
