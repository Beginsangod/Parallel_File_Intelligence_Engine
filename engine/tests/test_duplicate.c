#include "duplicate.h"
#include "scanner.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failure_count = 0;

/* Macro de verification active meme en mode Release (contrairement a assert) */
#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            failure_count++; \
        } \
    } while (0)

/* Ecrit une chaine dans un fichier binaire/texte pour preparer un cas de test */
static int write_test_file(const char *file_path, const char *content) {
    FILE *output_stream = pf_open_for_reading(file_path);
    if (output_stream == NULL) {
        return -1;
    }
    size_t text_length = strlen(content);
    size_t written = fwrite(content, 1, text_length, output_stream);
    fclose(output_stream);
    return (written == text_length) ? 0 : -1;
}

int main(void) {
#ifdef FIXTURES_DIR
    const char *base_dir = FIXTURES_DIR;
#else
    const char *base_dir = "tests/fixtures";
#endif

    char duplicate_one_path[512];
    char duplicate_two_path[512];
    char unique_file_path[512];

    snprintf(duplicate_one_path, sizeof(duplicate_one_path), "%s/dup_test_a.txt", base_dir);
    snprintf(duplicate_two_path, sizeof(duplicate_two_path), "%s/dup_test_b.txt", base_dir);
    snprintf(unique_file_path, sizeof(unique_file_path), "%s/dup_test_unique.txt", base_dir);

    const char *identical_payload = "contenu identique pour test de doublon\n";
    const char *different_payload = "contenu different\n";

    CHECK(write_test_file(duplicate_one_path, identical_payload) == 0);
    CHECK(write_test_file(duplicate_two_path, identical_payload) == 0);
    CHECK(write_test_file(unique_file_path, different_payload) == 0);

    FileList collected_files;
    file_list_init(&collected_files);

    int scan_ok = scanner_collect(base_dir, &collected_files);
    CHECK(scan_ok == 1);

    DuplicateReport report;
    duplicate_report_init(&report);

    int group_status = duplicate_find_groups(&collected_files, &report);
    CHECK(group_status == 0);
    CHECK(report.count >= 1);

    if (report.count >= 1) {
        /* Au moins un groupe doit contenir au moins 2 fichiers identiques */
        CHECK(report.groups[0].count >= 2);
    }

    duplicate_report_free(&report);
    file_list_free(&collected_files);

    /* Nettoyage des fichiers temporaires crees pour le test */
    remove(duplicate_one_path);
    remove(duplicate_two_path);
    remove(unique_file_path);

    if (failure_count > 0) {
        fprintf(stderr, "duplicate tests failed (%d erreur(s))\n", failure_count);
        return EXIT_FAILURE;
    }

    puts("duplicate tests passed");
    return EXIT_SUCCESS;
}
