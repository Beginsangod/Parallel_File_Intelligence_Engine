#ifndef PROCESS_MANAGER_H
#define PROCESS_MANAGER_H

/*
 * process_manager : le travail reparti entre plusieurs PROCESSUS.
 *
 *   Processus chef (file_engine)                Processus ouvriers
 *   ----------------------------                ------------------
 *   scheduler_assign_by_size  -> qui fait quoi
 *   1 ouvrier par numero qui a des fichiers --> ouvrier 0 : N threads (thread_manager)
 *   1 thread "lien" par ouvrier :               ouvrier 1 : N threads
 *     envoie la commande et les fichiers  -->   ...
 *     lit les resultats et les donne a    <--   match / done / end
 *     l'aggregator (resultat consolide)
 *
 * Chef et ouvrier se parlent par deux tuyaux, une ligne JSON par message
 * (JSON plutot que des tabulations : un chemin ou une ligne trouvee peut
 * contenir n'importe quel caractere, cJSON s'occupe de l'echappement).
 *
 * Chef -> ouvrier :
 *   {"keyword":"ERROR","case_sensitive":false,"threads":2}   la commande
 *   {"index":12,"path":"C:\\logs\\a.log"}                     un par fichier
 *   {"end":true}                                              fin de la liste
 *   {"cancel":true}                                           (plus tard, si annulation)
 *
 * Ouvrier -> chef :
 *   {"type":"match","index":12,"line":3,"content":"ERROR ..."}
 *   {"type":"done","index":12,"ok":true}                      un fichier fini
 *   {"end":true}                                              l'ouvrier a tout fini
 *
 * "index" est le numero du fichier dans la liste du chef : l'ouvrier n'a pas
 * besoin de renvoyer le chemin, le chef le retrouve dans sa liste.
 */

#include <stdio.h>

#include "aggregator.h"
#include "cancel.h"
#include "scanner.h"

/* COTE CHEF.
 * assignment[i] = numero de l'ouvrier (0 a workers - 1) qui traite
 * files->items[i] (c'est ce que rend scheduler_assign_by_size).
 * Lance un processus ouvrier par numero qui a au moins un fichier, chacun
 * avec threads_per_process threads, et donne tous les resultats a
 * l'aggregator. N'envoie ni "completed" ni "cancelled" : c'est l'appelant
 * qui le fait apres, selon le drapeau cancel.
 *
 * Rend :
 *   > 0  le nombre d'ouvriers lances, tous termines normalement ;
 *     0  aucun ouvrier n'a pu etre lance : rien n'a ete fait, l'appelant
 *        peut faire le travail lui-meme avec des threads ;
 *    -1  un ouvrier s'est arrete en route (resultats incomplets). */
int process_manager_run_search(const FileList *files, const int *assignment, int workers,
                               const char *keyword, int case_sensitive, int threads_per_process,
                               Aggregator *aggregator, const CancelFlag *cancel);

/* COTE OUVRIER : lit la commande sur input, fait le travail avec le
 * thread_manager, ecrit les resultats sur output.
 * Meme forme que PfWorkerFunction (platform.h), pour pf_process_spawn_worker.
 * Sous Windows, main() l'appelle quand le programme est lance avec --worker. */
int process_manager_worker_main(FILE *input, FILE *output);

#endif
