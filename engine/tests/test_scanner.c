#include "scanner.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    FileList files;
    file_list_init(&files);

    /* Le dossier de test contient 2 fichiers, dont un dans un sous-dossier. */
    assert(scanner_collect(FIXTURES_DIR, &files) == 1);
    assert(files.count == 2);

    int found_sample = 0;
    int found_other = 0;
    for (size_t i = 0; i < files.count; i++) {
        if (strstr(files.items[i].path, "sample.txt") != NULL) found_sample = 1;
        if (strstr(files.items[i].path, "other.txt") != NULL) found_other = 1;
        assert(files.items[i].size > 0);
    }
    assert(found_sample && found_other);
    file_list_free(&files);

    /* Un dossier qui n'existe pas doit etre signale. */
    assert(scanner_collect(FIXTURES_DIR "/does-not-exist", &files) == 0);

    puts("scanner tests passed");
    return 0;
}