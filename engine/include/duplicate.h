#ifndef DUPLICATE_H
#define DUPLICATE_H

#include "scanner.h"
#include <stddef.h>
#include <stdint.h>

/* Un groupe de fichiers identiques : leurs chemins, leur taille et leur hash communs. */
typedef struct{
    char **paths;
    size_t count;
    size_t capacity;
    uint64_t file_size;
    uint64_t hash64;
} DuplicateGroup;

/* Tous les groupes de doublons trouves (tableau qui s'agrandit). */
typedef struct {
    DuplicateGroup *groups;
    size_t count;
    size_t capacity;
} DuplicateReport; 

/* Mise a zero et liberation complete d'un rapport de doublons. */
void duplicate_report_init(DuplicateReport *report);
void duplicate_report_free(DuplicateReport *report);

/* Regroupe les fichiers identiques (taille + hash 64 bits)*/
int duplicate_find_groups(const FileList *files, DuplicateReport *out_report);

#endif
