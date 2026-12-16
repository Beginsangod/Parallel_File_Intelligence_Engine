#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "scanner.h"

/* Repartit les fichiers entre `workers` processus en equilibrant les octets :
 * le plus gros fichier restant va au processus le moins charge (methode LPT).
 *
 * Ne modifie pas la liste. Rend un tableau de files->count entiers :
 *   assignment[i] = numero du processus (0 a workers - 1) qui traite files->items[i].
 * Le tableau est a rendre avec free().
 * Rend NULL si workers < 1 ou si la memoire manque. */
int *scheduler_assign_by_size(const FileList *files, int workers);

#endif