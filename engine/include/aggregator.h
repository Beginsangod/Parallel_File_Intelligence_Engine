#ifndef AGGREGATOR_H
#define AGGREGATOR_H

/* Type opaque : le contenu de la structure est caché dans aggregator.c */
typedef struct Aggregator Aggregator;

/* Crée l'aggregator pour une recherche et émet progress 0/total_files.
   Retourne NULL si la mémoire manque. */
Aggregator *aggregator_create(const char *request_id, int total_files);

/* Compatible avec MatchCallback : on passe l'Aggregator* dans `user`.
   Compte le match et émet l'événement match. */
void aggregator_on_match(const char *file, int line, const char *content, void *user);

/* Un fichier est terminé (ok = 0 si illisible, il compte quand même).
   Incrémente le compteur et émet progress. */
void aggregator_file_done(Aggregator *agg, int ok);

/* Émet completed avec les totaux. Retourne le nombre de matches. */
int aggregator_finish(Aggregator *agg);

void aggregator_destroy(Aggregator *agg);

/* Émet cancelled avec les fichiers déjà traités et le total. Retourne le nombre de matches. */
int aggregator_cancelled(Aggregator *agg);

#endif