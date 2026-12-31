#include "analyzer.h"
#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define ANALYZER_BUFFER_SIZE 65536

/* Copie une chaine dans une nouvelle zone memoire (a liberer avec free). */
static char *dup_path(const char *source){
    if(source == NULL) return NULL;
    size_t n = strlen(source) + 1;
    char *copy = (char *)malloc(n);
    if(copy != NULL) memcpy(copy, source, n);
    return copy; 
}

/* Met un resume d'analyse a zero (aucun fichier, totaux nuls). */
void analyzer_summary_init(AnalysisSummary *summary){
    if(summary == NULL) return ;
    memset(summary, 0, sizeof(*summary));
}


/* Libere le chemin d'une fiche d'analyse et la remet a zero.
 * Sans danger sur une fiche deja vide (path == NULL). */
void analyzer_file_info_free(FileAnalysis *file_info){
    if(file_info == NULL) return;
    free(file_info->path);
    memset(file_info , 0, sizeof(*file_info));
}


/* Libere toutes les fiches d'un resume, puis le remet a zero. */
void analyzer_summary_free(AnalysisSummary *summary){
    if(summary == NULL) return;
    for (size_t item_index = 0; item_index < summary->count; item_index++){
        free(summary->items[item_index].path);
    }
    free(summary->items);
    memset(summary, 0, sizeof(*summary));
}


/* Analyse un fichier en le lisant par blocs de 64 Ko :
 * - size_bytes : nombre d'octets lus ;
 * - line_count : nombre de "\n", plus 1 si la derniere ligne n'en a pas ;
 * - word_count : un mot commence a chaque caractere non blanc qui suit un blanc ;
 * - is_binary  : 1 si un octet nul (0) apparait (fichier non texte).
 * Rend 0 si tout va bien. En cas d'echec (-1), la fiche est remise a zero,
 * donc out_info->path vaut NULL : c'est ainsi que main.c repere un fichier illisible. */
int analyzer_analyse_file(const char *file_path, FileAnalysis *out_info){
    if(file_path == NULL || out_info == NULL) return -1;

    memset(out_info, 0, sizeof(*out_info));
    out_info->path = dup_path(file_path);
    if(out_info->path == NULL) return -1;

    FILE *fd = pf_open_for_reading(file_path);
    if(fd == NULL){
        analyzer_file_info_free(out_info);
        return -1;
    }

    uint8_t *buffer = (uint8_t *)malloc(ANALYZER_BUFFER_SIZE);
    if(buffer == NULL){
        fclose(fd);
        analyzer_file_info_free(out_info);
        return -1;
    }

    /* in_word = 1 si on est au milieu d'un mot ; last_byte sert a la derniere ligne. */
    int in_word = 0;
    uint8_t last_byte = 0;
    int has_any_byte = 0;
    size_t bytes_read;

    while((bytes_read = fread(buffer, 1, ANALYZER_BUFFER_SIZE, fd)) > 0){
        has_any_byte = 1;
        out_info->size_bytes += (uint64_t)bytes_read;

        for(size_t i = 0; i < bytes_read; i++){
            uint8_t byte_val = buffer[i];

            if(byte_val == 0){
                out_info->is_binary = 1;
            }
            if(byte_val == '\n'){
                out_info->line_count++;
            }

            if(isspace((unsigned char)byte_val)){
                in_word = 0;
            } else if (!in_word){
                in_word = 1;
                out_info->word_count++;
            }
            last_byte = byte_val;
        }
    }

    int read_err = ferror(fd);
    free(buffer);
    fclose(fd);

    if(read_err){
        analyzer_file_info_free(out_info);
        return -1;
    }

    if(has_any_byte && last_byte != '\n'){
        out_info->line_count++;
    }

    return 0;
}


/* Analyse tous les fichiers d'une liste, l'un apres l'autre (sans threads),
 * et additionne les totaux. Les fichiers illisibles sont sautes.
 * (main.c utilise plutot analyzer_analyse_file avec le thread_manager.) */
int analyzer_analyse_list(const FileList *files, AnalysisSummary *out_summary){
    if(files == NULL || out_summary == NULL) return -1;
    analyzer_summary_free(out_summary);

    if(files->count == 0) return 0;

    out_summary->items = (FileAnalysis *)calloc(files->count, sizeof(FileAnalysis));
    if(out_summary->items == NULL) return -1;
    out_summary->capacity = files->count;

    for(size_t i = 0; i < files->count; i++){
        FileAnalysis info;
        if(analyzer_analyse_file(files->items[i].path, &info)!= 0){
            continue;
        }

        out_summary->items[out_summary->count++] = info;
        out_summary->total_bytes += info.size_bytes;
        out_summary->total_lines += info.line_count;
        out_summary->total_words += info.word_count;
        if(info.is_binary){
            out_summary->binary_files++;
        }
    }

    return 0;
}
