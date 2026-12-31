#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aggregator.h"
#include "protocol.h"
#include "thread_manager.h"

#define OUT_FILE TEST_TMP_DIR "/aggregator_out.jsonl"

/* Redirige stdout vers un fichier, pour relire ce que l'aggregator a émis. */
static void capture_start(void) {
    fflush(stdout);
    assert(freopen(OUT_FILE, "w", stdout) != NULL);
}
/* Remet stdout vers "nulle part" (NUL ou /dev/null) apres la capture. */
static void capture_stop(void) {
    fflush(stdout);
#ifdef _WIN32
    assert(freopen("NUL", "w", stdout) != NULL);
#else
    assert(freopen("/dev/null", "w", stdout) != NULL);
#endif
}

#define MAX_LINES 2000
#define LINE_LEN 512
static char lines[MAX_LINES][LINE_LEN];
static int line_count;

/* Relit le fichier capture : chaque ligne doit etre un objet JSON complet. */
static void load_lines(void) {
    FILE *in = fopen(OUT_FILE, "r");
    assert(in != NULL);
    line_count = 0;
    while (line_count < MAX_LINES && fgets(lines[line_count], LINE_LEN, in) != NULL) {
        size_t n = strlen(lines[line_count]);
        assert(n > 2 && lines[line_count][n - 1] == '\n');   /* ligne entière */
        assert(lines[line_count][0] == '{' && lines[line_count][n - 2] == '}');
        line_count++;
    }
    fclose(in);
}

/* has : la ligne i contient-elle `text` ? number_after : le nombre ecrit juste apres `key`. */
static int has(int i, const char *text) { return strstr(lines[i], text) != NULL; }
static int number_after(int i, const char *key) {
    const char *p = strstr(lines[i], key);
    assert(p != NULL);
    return atoi(p + strlen(key));
}

/* ---------- test 1 : séquentiel, on vérifie la séquence exacte ---------- */
static void test_sequence(void) {
    capture_start();
    Aggregator *agg = aggregator_create("req-1", 3);
    assert(agg != NULL);
    aggregator_on_match("a.txt", 2, "ligne A", agg);
    aggregator_file_done(agg, 1);
    aggregator_on_match("b.txt", 5, "ligne B", agg);
    aggregator_file_done(agg, 0);          /* fichier illisible : compte quand même */
    aggregator_file_done(agg, 1);
    int total = aggregator_finish(agg);
    aggregator_destroy(agg);
    capture_stop();

    assert(total == 2);
    load_lines();
    assert(line_count == 7);               /* 0/3, match, 1/3, match, 2/3, 3/3, completed */
    assert(has(0, "\"progress\"") && number_after(0, "\"processed_files\":") == 0
           && number_after(0, "\"total_files\":") == 3);
    assert(has(1, "\"match\"") && has(1, "a.txt"));
    assert(has(3, "\"match\"") && has(3, "b.txt"));
    assert(number_after(5, "\"processed_files\":") == 3);
    assert(has(6, "\"completed\"") && number_after(6, "\"total_matches\":") == 2
           && number_after(6, "\"processed_files\":") == 3);
    assert(has(6, "req-1"));
}

/* ---------- test 2 : aucun fichier ---------- */
static void test_empty(void) {
    capture_start();
    Aggregator *agg = aggregator_create("req-2", 0);
    assert(aggregator_finish(agg) == 0);
    aggregator_destroy(agg);
    capture_stop();
    load_lines();
    assert(line_count == 2);
    assert(has(0, "\"progress\"") && has(1, "\"completed\""));
}

/* ---------- test 3 : beaucoup de threads en même temps ---------- */
#define FILES 200
#define MATCHES_PER_FILE 2

/* Fausse recherche, donnee au thread_manager : 2 correspondances par
 * fichier, puis "fichier fini". Sert a tester l'aggregator avec beaucoup de threads. */
static int fake_search(size_t index, void *user) {
    Aggregator *agg = user;
    for (int m = 0; m < MATCHES_PER_FILE; m++) {
        aggregator_on_match("fichier.txt", (int)index + 1, "contenu", agg);
    }
    aggregator_file_done(agg, 1);
    return 0;
}

/* Beaucoup de threads en meme temps : les totaux doivent etre exacts et
 * progress ne doit jamais reculer. */
static void test_concurrent(void) {
    capture_start();
    Aggregator *agg = aggregator_create("req-3", FILES);
    assert(thread_manager_run(FILES, 8, fake_search, agg, NULL) == FILES);
    int total = aggregator_finish(agg);
    aggregator_destroy(agg);
    capture_stop();

    assert(total == FILES * MATCHES_PER_FILE);
    load_lines();
    assert(line_count == 1 + FILES * MATCHES_PER_FILE + FILES + 1);

    int matches = 0, progress = 0, last_processed = -1;
    for (int i = 0; i < line_count; i++) {
        if (has(i, "\"match\"")) matches++;
        if (has(i, "\"progress\"")) {
            int processed = number_after(i, "\"processed_files\":");
            assert(processed == last_processed + 1 || last_processed == -1);   /* 0,1,2,... sans trou ni recul */
            last_processed = processed;
            progress++;
        }
    }
    assert(matches == FILES * MATCHES_PER_FILE);
    assert(progress == FILES + 1);
    assert(last_processed == FILES);
    assert(has(line_count - 1, "\"completed\""));
    assert(number_after(line_count - 1, "\"total_matches\":") == matches);
}

/*-------------- test 4 : teste des cancel event ------------ */
static void test_cancelled(void) {
    capture_start();
    Aggregator *agg = aggregator_create("req-4", 5);
    aggregator_on_match("a.txt", 1, "x", agg);
    aggregator_file_done(agg, 1);
    aggregator_file_done(agg, 1);
    assert(aggregator_cancelled(agg) == 1);
    aggregator_destroy(agg);
    capture_stop();
    load_lines();
    assert(line_count == 5);                 /* 0/5, match, 1/5, 2/5, cancelled */
    assert(has(4, "\"cancelled\""));
    assert(number_after(4, "\"processed_files\":") == 2);
    assert(number_after(4, "\"total_files\":") == 5);
}

int main(void) {
    protocol_init();
    test_sequence();
    test_empty();
    test_concurrent();
    test_cancelled();
    fprintf(stderr, "aggregator: ok\n");
    return 0;
}