#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "aggregator.h"
#include "cancel.h"
#include "protocol.h"
#include "scanner.h"

/* Repartit les fichiers entre `workers` processus en equilibrant les octets :
 * le plus gros fichier restant va au processus le moins charge (methode LPT).
 *
 * Ne modifie pas la liste. Rend un tableau de files->count entiers :
 *   assignment[i] = numero du processus (0 a workers - 1) qui traite files->items[i].
 * Le tableau est a rendre avec free().
 * Rend NULL si workers < 1 ou si la memoire manque. */
int *scheduler_assign_by_size(const FileList *files, int workers);

/* Le chef d'orchestre de la recherche (point d'entree prevu dans le plan).
 *
 * Cherche request->keyword dans tous les fichiers de la liste et donne
 * chaque resultat a l'aggregator (qui envoie match et progress).
 * N'envoie ni "completed" ni "cancelled" : l'appelant le fait apres.
 *
 *  - request->processes <= 1 : pas de processus ouvrier, les fichiers sont
 *    repartis entre request->threads_per_process threads (thread_manager) ;
 *  - request->processes > 1  : les fichiers sont repartis par taille entre
 *    les processus (scheduler_assign_by_size), puis process_manager lance
 *    les ouvriers, chacun avec threads_per_process threads.
 *    Si aucun processus ne peut etre lance, on se replie sur les threads.
 *
 * L'annulation (cancel, peut etre NULL) est verifiee avant chaque fichier.
 * Rend 0 si tout s'est bien passe, -1 en cas d'echec (resultats incomplets). */
int scheduler_run_search(const ProtocolRequest *request, const FileList *files,
                         Aggregator *aggregator, const CancelFlag *cancel);

#endif