#include "scanner.h"

#include "platform.h"

#include <stdlib.h>
#include <string.h>

/* Met une liste a vide (aucun tableau reserve). A faire avant le premier usage. */
void file_list_init(FileList *list) {
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
    list->total_bytes = 0;
    list->directory_count = 0;
}

/* Libere chaque chemin, puis le tableau, et remet la liste a vide. */
void file_list_free(FileList *list) {
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i].path); /* chaque chemin a ete reserve avec malloc */
    }
    free(list->items);
    file_list_init(list);
}

/* Ajoute une fiche a la fin de la liste, en agrandissant si besoin. */
static int file_list_add(FileList *list, char *path, int64_t size) {
    if (list->count == list->capacity) {
        /* Plus de place : on double la capacite (16, 32, 64...). Doubler
         * evite de tout recopier a chaque nouveau fichier. */
        size_t new_capacity = list->capacity == 0 ? 16 : list->capacity * 2;
        FileEntry *bigger = realloc(list->items, new_capacity * sizeof(FileEntry));
        if (bigger == NULL) {
            return 0;
        }
        list->items = bigger;
        list->capacity = new_capacity;
    }
    list->items[list->count].path = path;
    list->items[list->count].size = size;
    list->count++;
    list->total_bytes += size;
    return 1;
}

/* Colle "dossier" + separateur + "nom" dans une nouvelle chaine. */
static char *join_path(const char *directory, const char *name) {
    size_t dir_length = strlen(directory);
    size_t name_length = strlen(name);
    char *path = malloc(dir_length + name_length + 2);
    if (path == NULL) {
        return NULL;
    }
    memcpy(path, directory, dir_length);
    size_t position = dir_length;
    /* On n'ajoute le separateur que si le dossier n'en finit pas deja par un. */
    if (dir_length > 0 && directory[dir_length - 1] != '/' && directory[dir_length - 1] != '\\') {
        path[position++] = PF_PATH_SEPARATOR;
    }
    memcpy(path + position, name, name_length + 1); /* +1 : copie aussi le '\0' final */
    return path;
}

/* Ce que la fonction de rappel doit connaitre pendant le parcours. */
typedef struct {
    FileList *list;
    const char *directory; /* le dossier en cours de lecture */
} ScanContext;

static void scan_directory(FileList *list, const char *directory);

/* Appelee par pf_list_directory pour chaque element du dossier. */
static int on_entry(const char *name, int is_directory, int64_t size, void *raw) {
    ScanContext *context = raw;
    char *path = join_path(context->directory, name);
    if (path == NULL) {
        return 0;
    }
    if (is_directory) {
        context->list->directory_count++;
        scan_directory(context->list, path); /* on descend dans le sous-dossier */
        free(path);
        return 1;
    }
    if (!file_list_add(context->list, path, size)) {
        free(path);
        return 0;
    }
    return 1; /* le chemin appartient maintenant a la liste */
}

/* Parcourt un sous-dossier : on_entry rappelle cette fonction pour chaque
 * dossier trouve, c'est ce qui rend le parcours recursif. */
static void scan_directory(FileList *list, const char *directory) {
    ScanContext context = {list, directory};
    pf_list_directory(directory, on_entry, &context);
}

/* Point d'entree du scanner : remplit `list` avec tous les fichiers du
 * dossier et de ses sous-dossiers. Rend 0 si le dossier ne s'ouvre pas. */
int scanner_collect(const char *directory, FileList *list) {
    ScanContext context = {list, directory};
    return pf_list_directory(directory, on_entry, &context);
}