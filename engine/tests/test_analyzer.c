#include "analyzer.h"
#include "scanner.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failure_count = 0;

/* Comme assert, mais compte les echecs et continue (actif meme en Release). */
#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            failure_count++; \
        } \
    } while (0)

/* Ecrit des octets bruts dans un fichier (pour fabriquer un faux fichier binaire). */
static int write_raw_bytes(const char *file_path, const void *data, size_t data_size) {
    FILE *output_stream = fopen(file_path, "wb");
    if (output_stream == NULL) {
        return -1;
    }
    size_t written = fwrite(data, 1, data_size, output_stream);
    fclose(output_stream);
    return (written == data_size) ? 0 : -1;
}

int main(void) {
    const char *base_dir = TEST_TMP_DIR;

    char text_sample_path[512];
    char binary_sample_path[512];

    snprintf(text_sample_path, sizeof(text_sample_path), "%s/analyze_text.txt", base_dir);
    snprintf(binary_sample_path, sizeof(binary_sample_path), "%s/analyze_bin.dat", base_dir);

    const char *sample_text = "bonjour le monde\ndeuxieme ligne\n";
    CHECK(write_raw_bytes(text_sample_path, sample_text, strlen(sample_text)) == 0);

    const unsigned char binary_bytes[] = { 0x89, 'P', 'N', 'G', '\0', 0x0A, 0x00 };
    CHECK(write_raw_bytes(binary_sample_path, binary_bytes, sizeof(binary_bytes)) == 0);

    FileAnalysis text_info;
    int text_status = analyzer_analyse_file(text_sample_path, &text_info);
    CHECK(text_status == 0);
    CHECK(text_info.size_bytes == strlen(sample_text));
    CHECK(text_info.line_count == 2);
    CHECK(text_info.word_count == 5);
    CHECK(text_info.is_binary == 0);
    analyzer_file_info_free(&text_info);

    FileAnalysis binary_info;
    int binary_status = analyzer_analyse_file(binary_sample_path, &binary_info);
    CHECK(binary_status == 0);
    CHECK(binary_info.size_bytes == sizeof(binary_bytes));
    CHECK(binary_info.is_binary == 1);
    analyzer_file_info_free(&binary_info);

    FileList file_list;
    file_list_init(&file_list);
    CHECK(scanner_collect(base_dir, &file_list) == 1);

    AnalysisSummary summary;
    analyzer_summary_init(&summary);
    CHECK(analyzer_analyse_list(&file_list, &summary) == 0);
    CHECK(summary.count >= 2);
    CHECK(summary.binary_files >= 1);
    CHECK(summary.total_bytes >= strlen(sample_text) + sizeof(binary_bytes));

    analyzer_summary_free(&summary);
    file_list_free(&file_list);

    remove(text_sample_path);
    remove(binary_sample_path);

    if (failure_count > 0) {
        fprintf(stderr, "analyzer tests failed (%d erreur(s))\n", failure_count);
        return EXIT_FAILURE;
    }

    puts("analyzer tests passed");
    return EXIT_SUCCESS;
}
