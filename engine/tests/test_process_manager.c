#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* pour alarm() */
#include <unistd.h>
#endif

#include "aggregator.h"
#include "platform.h"
#include "process_manager.h"
#include "protocol.h"
#include "scheduler.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lance une recherche avec le scheduler et rend le nombre de correspondances.
 * (L'aggregator ecrit aussi les evenements JSON sur la sortie : c'est normal.) */
static int count_matches(const FileList *files, const char *keyword, int processes, int threads) {
    char id[] = "test";
    char key[64];
    snprintf(key, sizeof(key), "%s", keyword);

    ProtocolRequest request;
    protocol_request_init(&request);
    request.request_id = id;
    request.keyword = key;
    request.case_sensitive = 0;
    request.processes = processes;
    request.threads_per_process = threads;

    Aggregator *aggregator = aggregator_create(id, (int)files->count);
    assert(aggregator != NULL);
    assert(scheduler_run_search(&request, files, aggregator, NULL) == 0);
    int matches = aggregator_finish(aggregator);
    aggregator_destroy(aggregator);
    return matches;
}

int main(int argc, char **argv) {
    pf_init();

    /* Sous Windows, chaque ouvrier est ce meme programme relance avec --worker. */
    if (argc > 1 && strcmp(argv[1], "--worker") == 0) {
        pf_set_binary_mode(stdin);
        pf_set_binary_mode(stdout);
        return process_manager_worker_main(stdin, stdout);
    }

#ifndef _WIN32
    /* Si un ouvrier reste bloque, le test est arrete au bout de 20 s. */
    alarm(20);
#endif
    protocol_init();

    FileList files;
    file_list_init(&files);
    assert(scanner_collect(FIXTURES_DIR, &files));
    assert(files.count == 2); /* sample.txt et other.txt */

    /* 1. Memes resultats avec ou sans processus ouvriers. */
    int reference = count_matches(&files, "e", 1, 1); /* threads seuls */
    assert(reference > 0);
    assert(count_matches(&files, "e", 2, 1) == reference);
    assert(count_matches(&files, "e", 2, 3) == reference);
    assert(count_matches(&files, "e", 8, 2) == reference); /* plafonne a 2 (2 fichiers) */
    assert(count_matches(&files, "ERROR", 2, 1) == 1);
    assert(count_matches(&files, "ZZZ_ABSENT", 2, 2) == 0);

    /* 2. Un processus par numero qui a des fichiers : ici tout va a
     *    l'ouvrier 1 sur 3, donc un seul processus est lance. */
    int all_to_one[2] = { 1, 1 };
    Aggregator *aggregator = aggregator_create("direct", 2);
    assert(aggregator != NULL);
    assert(process_manager_run_search(&files, all_to_one, 3, "e", 0, 2, aggregator, NULL) == 1);
    assert(aggregator_finish(aggregator) == reference);
    aggregator_destroy(aggregator);

    /* 3. Le tableau du scheduler : 2 fichiers, 2 ouvriers -> 2 processus. */
    int *assignment = scheduler_assign_by_size(&files, 2);
    assert(assignment != NULL);
    aggregator = aggregator_create("direct2", 2);
    assert(process_manager_run_search(&files, assignment, 2, "e", 0, 1, aggregator, NULL) == 2);
    assert(aggregator_finish(aggregator) == reference);
    aggregator_destroy(aggregator);
    free(assignment);

    /* 4. Arguments invalides : rien n'est lance, rend 0. */
    assert(process_manager_run_search(NULL, all_to_one, 2, "e", 0, 1, NULL, NULL) == 0);

    file_list_free(&files);
    fprintf(stderr, "process_manager tests passed\n");
    return 0;
}
