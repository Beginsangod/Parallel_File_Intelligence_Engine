#include <aggregator.h>
#include <platform.h>
#include <protocol.h>

#include <string.h>
#include <stdlib.h>

struct Aggregator {
    char *request_id;     /* copie : l'appelant peut libérer la sienne */
    int total_files;
    int processed;
    int matches;
    PfMutex lock;         /* protège processed, matches ET l'ordre d'émission */
};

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

void aggregator_on_match(const char *file, int line, const char *content, void *user) {
    Aggregator *agg = (Aggregator *)user; 

    if (agg == NULL) return;
    
    pf_mutex_lock(&agg->lock);
    agg->matches++;
    protocol_emit_match(agg->request_id, file, line, content);
    pf_mutex_unlock(&agg->lock);
}

void aggregator_file_done(Aggregator *agg, int ok) {
    if (agg == NULL) return;
    pf_mutex_lock(&agg->lock);
    agg->processed++;
    protocol_emit_progress(agg->request_id, agg->processed, agg->total_files);
    (void)ok;
    pf_mutex_unlock(&agg->lock);
}

int aggregator_finish(Aggregator *agg) {
    if (agg == NULL) return -1;
    pf_mutex_lock(&agg->lock);
    int n = agg->matches;
    protocol_emit_completed(agg->request_id, n, agg->processed);
    pf_mutex_unlock(&agg->lock);
    return n;
}

void aggregator_destroy(Aggregator *agg) {
    if (agg == NULL) return;
    pf_mutex_destroy(&agg->lock);
    free(agg->request_id);
    free(agg);
}

int aggregator_cancelled(Aggregator *agg){
    if (agg == NULL) return -1;
    pf_mutex_lock(&agg->lock);
    int n = agg->matches;
    protocol_emit_cancelled(agg->request_id, agg->processed, agg->total_files);
    pf_mutex_unlock(&agg->lock);
    return n;
}