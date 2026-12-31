#include "search.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Ce que le callback note pendant une recherche : combien de lignes
 * trouvees, la premiere et la derniere, et le texte de la premiere. */
typedef struct {
    int count;
    int first_line;
    int last_line;
    char first_content[256];
} Collected;

/* Callback donne a search_file : remplit la structure Collected. */
static void collect(const char *file, int line, const char *content, void *user) {
    Collected *c = (Collected *)user;
    if (c->count == 0) {
        c->first_line = line;
        snprintf(c->first_content, sizeof c->first_content, "%s", content);
    }
    c->last_line = line;
    c->count++;
    (void)file;
}

/* Ecrit un fichier temporaire en mode binaire (aucun \r\n n'est modifie). */
static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    fwrite(text, 1, strlen(text), f);
    fclose(f);
}

/* Lance la recherche, remplit c et renvoie la valeur de search_file. */
static int run(const char *path, const char *keyword, int case_sensitive, Collected *c) {
    memset(c, 0, sizeof *c);
    return search_file(path, keyword, case_sensitive, collect, c);
}

#define SAMPLE FIXTURES_DIR "/text/sample.txt"
#define TMP "tmp_search_test.txt"

/* Cas de base : "ERROR" est trouve une fois, ligne 2 de sample.txt. */
static void test_sample_basic(void) {
    Collected c;
    assert(run(SAMPLE, "ERROR", 0, &c) == 1);
    assert(c.first_line == 2);
    assert(strcmp(c.first_content, "ERROR: database connection failed") == 0);
}

/* Casse : ignoree avec case_sensitive = 0, respectee avec 1. */
static void test_case(void) {
    Collected c;
    assert(run(SAMPLE, "error", 0, &c) == 1);   /* casse ignoree */
    assert(run(SAMPLE, "error", 1, &c) == 0);   /* casse respectee */
    assert(run(SAMPLE, "ERROR", 1, &c) == 1);
}

/* Debut et fin du mot : sous-chaine, lettre differente, mot absent, ligne entiere. */
static void test_word_boundaries(void) {
    Collected c;
    assert(run(SAMPLE, "ERRXR", 0, &c) == 0);   /* lettres sautees */
    assert(run(SAMPLE, "ERROX", 0, &c) == 0);   /* derniere lettre differente */
    assert(run(SAMPLE, "ERRO", 0, &c) == 1);    /* sous-chaine */
    assert(run(SAMPLE, "ZZZ", 0, &c) == 0);     /* mot absent */
    assert(run(SAMPLE, "E", 1, &c) == 1);       /* une seule lettre */
    assert(c.first_line == 2);
    assert(run(SAMPLE, "ERROR: database connection failed", 0, &c) == 1);  /* ligne entiere */
    assert(run(SAMPLE, "ERROR: database connection failed!", 0, &c) == 0); /* mot plus long que la ligne */
}

/* Le mot peut etre n'importe ou dans la ligne, meme apres un faux depart. */
static void test_position_in_line(void) {
    Collected c;
    write_file(TMP, "EXERROR\n");               /* faux depart puis vrai mot */
    assert(run(TMP, "ERROR", 0, &c) == 1);
    write_file(TMP, "xxERROR\n");               /* mot en fin de ligne */
    assert(run(TMP, "ERROR", 0, &c) == 1);
}

/* Les numeros de ligne comptent aussi les lignes vides ; plusieurs correspondances. */
static void test_line_numbers(void) {
    Collected c;
    write_file(TMP, "\n\nERROR\n");             /* lignes vides comptees */
    assert(run(TMP, "ERROR", 0, &c) == 1);
    assert(c.first_line == 3);

    write_file(TMP, "a\nERROR 1\nb\nERROR 2\n"); /* plusieurs correspondances */
    assert(run(TMP, "ERROR", 0, &c) == 2);
    assert(c.first_line == 2);
    assert(c.last_line == 4);
}

/* Derniere ligne sans "\n", et fins de ligne Windows "\r\n" (le "\r" est retire). */
static void test_file_endings(void) {
    Collected c;
    write_file(TMP, "a\nERROR 1\nb\nERROR 2");  /* derniere ligne sans \n */
    assert(run(TMP, "ERROR", 0, &c) == 2);
    assert(c.last_line == 4);

    write_file(TMP, "x\r\nERROR a\r\nERROR b\r\n"); /* fins de ligne Windows */
    assert(run(TMP, "ERROR", 0, &c) == 2);
    assert(c.last_line == 3);
    assert(strcmp(c.first_content, "ERROR a") == 0); /* pas de \r dans le contenu */
}

/* Fichier vide, fichier d'un octet, fichier absent (search_file rend -1). */
static void test_special_files(void) {
    Collected c;
    write_file(TMP, "");                        /* fichier vide */
    assert(run(TMP, "ERROR", 0, &c) == 0);

    write_file(TMP, "E");                       /* un seul octet */
    assert(run(TMP, "E", 1, &c) == 1);

    assert(run("fichier_qui_nexiste_pas.txt", "ERROR", 0, &c) == -1);
}

int main(void) {
    test_sample_basic();
    test_case();
    test_word_boundaries();
    test_position_in_line();
    test_line_numbers();
    test_file_endings();
    test_special_files();
    remove(TMP);
    puts("search tests passed");
    return 0;
}