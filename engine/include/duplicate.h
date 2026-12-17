#ifndef DUPLICATE_H
#define DUPLICATE_H

#include "scanner.h"
#include <stddef.h>
#include <stdint.h>

typedef struct{
    char **paths;
    size_t count;
    size_t capacity;
    uint64_t file_size;
    uint64_t hash64;
} DuplicateGroup;

typedef struct {
    DuplicateGroup *groups;
    size_t count;
    size_t capacity;
} DuplicateReport; 

void duplicate_report_init(DuplicateReport *report);
void duplicate_report_free(DuplicateReport *report);

/* Regroupe les fichiers identiques (taille + hash 64 bits)*/
int duplicate_find_groups(const FileList *files, DuplicateReport *out_report);

#endif
