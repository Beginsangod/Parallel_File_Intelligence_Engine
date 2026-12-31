#include <aggregator.h>
#include <platform.h>
#include <protocol.h>

#include <string.h>
#include <stdlib.h>

/* L'aggregator rassemble les resultats de TOUS les threads (et, via
 * process_manager, de tous les processus) d'une recherche : c'est le
 * "resultat consolide" du sujet. Un seul verrou protege les compteurs et
 * l'ordre des evenements envoyes. */
struct Aggregator {
    char *request_id;     /* copie : l'appelant peut libérer la sienne */
    int total_files;
    int processed;
    int matches;
    PfMutex lock;         /* protège processed, matches ET l'ordre d'émission */
};

/* Cree l'aggregator (avec une copie du request_id) et envoie progress 0/total. */
Aggregator *aggregator_create(const char *request_id, int total_files) {
    Aggregator* agg = calloc(1 , sizeof *agg);
    if (agg == NULL) { /* CORRECTION : calloc peut echouer, agg->request_id planterait */
        return NULL;
    }
    size_t n = strlen(request_id) + 1;
    agg->request_id = malloc(n);
    if (agg->request_id == NULL) {
        free(agg);
        return NULL;
    }
    memcpy(agg->request_id, request_id, n);
    agg->total_files = total_files;
    pf_mutex_init(&agg->lock);
    protocol_emit_progress(agg->request_id, 0, total_files);
    return agg;
}

/* Callback de search_file : compte la correspondance et envoie "match".
 * Appele par plusieurs threads en meme temps, d'ou le verrou. */
void aggregator_on_match(const char *file, int line, const char *content, void *user) {
    Aggregator *agg = (Aggregator *)user; 

    if (agg == NULL) return;
    
    pf_mutex_lock(&agg->lock);
    agg->matches++;
    protocol_emit_match(agg->request_id, file, line, content);
    pf_mutex_unlock(&agg->lock);
}

/* Un fichier de plus est fini (lu ou illisible) : envoie progress. Le
 * compteur augmente sous verrou, donc progress ne recule jamais. */
void aggregator_file_done(Aggregator *agg, int ok) {
    if (agg == NULL) return;
    pf_mutex_lock(&agg->lock);
    agg->processed++;
    protocol_emit_progress(agg->request_id, agg->processed, agg->total_files);
    (void)ok;
    pf_mutex_unlock(&agg->lock);
}

/* Fin normale : envoie completed avec les totaux et rend le nombre de matches. */
int aggregator_finish(Aggregator *agg) {
    if (agg == NULL) return -1;
    pf_mutex_lock(&agg->lock);
    int n = agg->matches;
    protocol_emit_completed(agg->request_id, n, agg->processed);
    pf_mutex_unlock(&agg->lock);
    return n;
}

/* Libere l'aggregator (verrou, copie du request_id). */
void aggregator_destroy(Aggregator *agg) {
    if (agg == NULL) return;
    pf_mutex_destroy(&agg->lock);
    free(agg->request_id);
    free(agg);
}

/* Fin par annulation : envoie cancelled (fichiers deja traites / total). */
int aggregator_cancelled(Aggregator *agg){
    if (agg == NULL) return -1;
    pf_mutex_lock(&agg->lock);
    int n = agg->matches;
    protocol_emit_cancelled(agg->request_id, agg->processed, agg->total_files);
    pf_mutex_unlock(&agg->lock);
    return n;
}