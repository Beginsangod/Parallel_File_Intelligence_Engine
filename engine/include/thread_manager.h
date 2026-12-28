#ifndef THREAD_MANAGER_H
#define THREAD_MANAGER_H

#include <stddef.h>
#include "cancel.h"

/* Traite l'élément d'indice index (0 .. item_count-1).
   Retour : 0 = ok, autre valeur = échec sur cet élément (on continue quand même). */
typedef int (*ThreadTask)(size_t index, void *user);

/* Lance `threads` threads qui traitent chacun l'élément suivant disponible,
   jusqu'à ce que tout soit traité ou que l'annulation soit demandée.
   cancel peut être NULL.
   Retour : nombre d'éléments dont la tâche a retourné 0, ou -1 si aucun thread
   n'a pu être créé. */
int thread_manager_run(size_t item_count, int threads, ThreadTask task, void *user, const CancelFlag *cancel);

#endif