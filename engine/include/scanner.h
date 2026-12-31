#ifndef SCANNER_H
#define SCANNER_H

#include <stddef.h> /* size_t : un nombre d'elements, jamais negatif */
#include <stdint.h>

/* La fiche d'un fichier a traiter. */
typedef struct {
    char *path;   /* chemin complet, ex. "C:\logs\server.log" */
    int64_t size; /* taille en octets */
} FileEntry;

/* Une liste de fiches qui s'agrandit toute seule. */
typedef struct {
    FileEntry *items;    /* le tableau de fiches */
    size_t count;        /* combien de fiches sont remplies */
    size_t capacity;     /* combien de places sont reservees */
    int64_t total_bytes; /* somme des tailles */
    size_t directory_count; /* nombre de sous-dossiers trouves (a tous les niveaux) */
} FileList;

/* file_list_init : met la liste a vide ; file_list_free : libere tout et remet a vide. */
void file_list_init(FileList *list);
void file_list_free(FileList *list);

/* Parcourt le dossier et tous ses sous-dossiers, et remplit la liste.
 * Rend 1 si le dossier a pu etre ouvert, 0 sinon. */
int scanner_collect(const char *directory, FileList *list);

#endif
