#ifndef ANALYZER_H
#define ANALYZER_H

#include "scanner.h"
#include <stddef>
#include <stdint.h>

typedef struct{
    char *path;
    uint64_t size_bytes;
    uint64_t line_count;
    uint64_t word_count;
    int is_binary;
} FileAnalysis;

typedef struct{
    FileAnalysis *items;
    size_t count;
    size_t capacity;
    uint64_t total_bytes;
    uint64_t total_lines;
    uint64_t total_words;
    size_t binary_files;
} AnalysisSummary;


void analyzer_summary_init(AnalysisSummary *summary);
void analyzer_summary_free(AnalysisSummary *summary);


void analyzer_file_info_free(FileAnalysis *file_info);
int analyzer_analyse_file(const char *file_path, FileAnalysis *out_info);
int analyzer_analyse_list(const FileList *files, AnalysisSummary *out_summary);

#endif
