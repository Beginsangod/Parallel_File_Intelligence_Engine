#ifndef ANALYZER_H
#define ANALYZER_H

#include "scanner.h"
#include <stdint.h>

/* Resultat de l'analyse d'UN fichier. path vaut NULL si le fichier n'a pas pu etre lu. */
typedef struct{
    char *path;
    uint64_t size_bytes;
    uint64_t line_count;
    uint64_t word_count;
    int is_binary;
} FileAnalysis;

/* Resultat de l'analyse d'une LISTE : les fiches des fichiers lus et les totaux. */
typedef struct{
    FileAnalysis *items;
    size_t count;
    size_t capacity;
    uint64_t total_bytes;
    uint64_t total_lines;
    uint64_t total_words;
    size_t binary_files;
} AnalysisSummary;


/* Mise a zero et liberation d'un resume (AnalysisSummary). */
void analyzer_summary_init(AnalysisSummary *summary);
void analyzer_summary_free(AnalysisSummary *summary);


/* analyzer_file_info_free : libere une fiche FileAnalysis.
 * analyzer_analyse_file : analyse un fichier (taille, lignes, mots, binaire) ; 0 = ok, -1 = illisible.
 * analyzer_analyse_list : analyse toute une liste sans threads et additionne les totaux. */
void analyzer_file_info_free(FileAnalysis *file_info);
int analyzer_analyse_file(const char *file_path, FileAnalysis *out_info);
int analyzer_analyse_list(const FileList *files, AnalysisSummary *out_summary);

#endif
