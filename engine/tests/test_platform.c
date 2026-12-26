#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* pour alarm() */
#include <unistd.h>
#endif

#include "platform.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Un ouvrier tres simple : compte les lignes recues jusqu'a la fin de son
 * entree, puis repond "lines=N". S'il ne voit jamais la fin de son entree,
 * il ne repond jamais. */
static int count_lines_worker(FILE *input, FILE *output) {
    int lines = 0;
    int c;
    while ((c = getc(input)) != EOF) {
        if (c == '\n') {
            lines++;
        }
    }
    fprintf(output, "lines=%d\n", lines);
    fflush(output);
    return 0;
}

/* Lit la reponse d'un ouvrier. */
static void expect_answer(PfProcess *process, const char *expected) {
    char line[64];
    assert(fgets(line, sizeof(line), process->from_child) != NULL);
    assert(strcmp(line, expected) == 0);
}

int main(int argc, char **argv) {
    pf_init();

    /* Sous Windows, chaque ouvrier est ce meme programme relance avec --worker. */
    if (argc > 1 && strcmp(argv[1], "--worker") == 0) {
        pf_set_binary_mode(stdin);
        pf_set_binary_mode(stdout);
        return count_lines_worker(stdin, stdout);
    }

#ifndef _WIN32
    /* Si un ouvrier reste bloque, le test est arrete au bout de 10 s
     * (et donc compte comme rate) au lieu de tourner sans fin. */
    alarm(10);
#endif

    /* 1. Un ouvrier seul : il recoit 3 lignes et voit la fin de son entree. */
    PfProcess solo;
    assert(pf_process_spawn_worker(&solo, count_lines_worker));
    fprintf(solo.to_child, "a\nb\nc\n");
    pf_process_close_input(&solo);
    expect_answer(&solo, "lines=3\n");
    assert(pf_process_wait(&solo) == 0);

    /* 2. LE cas signale par le chef : l'ouvrier B est lance PENDANT que
     *    l'entree de l'ouvrier A est encore ouverte. Quand le chef ferme
     *    l'entree de A, A doit voir la fin de son entree tout de suite,
     *    meme si B tourne encore. */
    PfProcess a, b;
    assert(pf_process_spawn_worker(&a, count_lines_worker));
    fprintf(a.to_child, "1\n2\n3\n4\n");
    fflush(a.to_child);

    assert(pf_process_spawn_worker(&b, count_lines_worker));
    fprintf(b.to_child, "x\n");
    fflush(b.to_child);

    pf_process_close_input(&a);
    expect_answer(&a, "lines=4\n"); /* bloquait avant la correction */
    assert(pf_process_wait(&a) == 0);

    pf_process_close_input(&b);
    expect_answer(&b, "lines=1\n");
    assert(pf_process_wait(&b) == 0);

    /* 3. Beaucoup d'ouvriers a la suite : la liste des tuyaux suivis ne
     *    doit pas deborder d'une recherche a l'autre. */
    for (int round = 0; round < 300; round++) {
        PfProcess p;
        assert(pf_process_spawn_worker(&p, count_lines_worker));
        fprintf(p.to_child, "z\n");
        pf_process_close_input(&p);
        expect_answer(&p, "lines=1\n");
        assert(pf_process_wait(&p) == 0);
    }

    puts("platform tests passed");
    return 0;
}