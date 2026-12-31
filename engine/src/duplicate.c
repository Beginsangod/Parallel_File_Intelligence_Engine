#include "duplicate.h"
#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Constantes du hachage FNV-1a sur 64 bits : un calcul simple qui transforme
 * le contenu d'un fichier en un nombre. Deux fichiers identiques donnent
 * toujours le meme nombre. */
#define FNV1A_64_OFFSET 14695981039346656037ULL
#define FNV1A_64_PRIME  1099511628211ULL
#define HASH_BUF_SIZE   65536


/* Copie une chaine dans une nouvelle zone memoire (a liberer avec free). */
static char *dup_str(const char *source){
    if(source == NULL) return NULL;
    size_t n = strlen(source) + 1;
    char *p = (char *)malloc(n);
    if ( p != NULL) memcpy(p,source,n);
    return p;
}

/* Calcule le hachage FNV-1a 64 bits du contenu du fichier : pour chaque
 * octet, hash = (hash XOR octet) * PRIME. Rend 0 et ecrit *out_hash, ou -1
 * si le fichier ne peut pas etre lu. */
static int compute_file_hash64(const char *path, uint64_t *out_hash){
    FILE *fd = pf_open_for_reading(path);
    if( fd == NULL) return -1;

    uint8_t *buffer = (uint8_t *)malloc(HASH_BUF_SIZE);
    if(buffer == NULL){
        fclose(fd);
        return -1;
    }

    uint64_t hash_value = FNV1A_64_OFFSET;
    size_t bytes_read = 0;

    while((bytes_read = fread(buffer, 1, HASH_BUF_SIZE, fd)) > 0){
        for(size_t i = 0; i < bytes_read; i++){
            hash_value ^= (uint64_t)buffer[i];
            hash_value *= FNV1A_64_PRIME;
        }
    }

    int err = ferror(fd) ? -1 : 0;
    free(buffer);
    fclose(fd);

    if (err == 0) *out_hash = hash_value;
    return err;
}

/* Ajoute une copie du chemin a un groupe (le tableau double si plein). Rend 0 ou -1. */
static int group_add_path(DuplicateGroup *group, const char *path){
    if( group->count == group->capacity){
        size_t next_cap = group->capacity == 0 ? 2 : group->capacity * 2;
        char **resized = (char **)realloc(group->paths, next_cap * sizeof(char *));
        if(resized == NULL) return -1;
        group->paths = resized;
        group->capacity = next_cap;
    }

    char *copy = dup_str(path);
    if(copy == NULL) return -1;
    group->paths[group->count++] = copy;
    return 0;
}

/* Cree un nouveau groupe dans le rapport avec ses deux premiers fichiers
 * identiques. En cas d'echec, rien n'est garde. Rend 0 ou -1. */
static int report_add_group(DuplicateReport *report, uint64_t file_size, uint64_t hash_value, const char *first_path, const char *second_path){
    if(report->count == report->capacity) {
        size_t next_cap = report->capacity == 0 ? 4 : report->capacity * 2;
        DuplicateGroup *resized = (DuplicateGroup *)realloc(report->groups, next_cap * sizeof(DuplicateGroup));
        if(resized == NULL) return -1;
        report->groups = resized;
        report->capacity = next_cap;
    }

    DuplicateGroup *new_group = &report->groups[report->count];
    new_group->paths = NULL;
    new_group->count = 0;
    new_group->capacity = 0;
    new_group->file_size = file_size;
    new_group->hash64 = hash_value;

    if(group_add_path(new_group, first_path) != 0 || group_add_path(new_group, second_path) != 0){
        for(size_t path_index = 0; path_index < new_group->count; path_index++){
            free(new_group->paths[path_index]);
        }
        free(new_group->paths);
        return -1;
    }

    report->count++;
    return 0;
}

/* Initialise le rapport de doublons*/
void duplicate_report_init(DuplicateReport *report){
    if(report == NULL) return;
    report->groups = NULL;
    report->count = 0;
    report->capacity = 0;
}

/* Libere toute la memoire du rapport de doublons*/
void duplicate_report_free(DuplicateReport *report){
    if(report == NULL) return;
    for(size_t group_index = 0; group_index < report->count; group_index++){
        for(size_t path_index = 0; path_index < report->groups[group_index].count; path_index++){
            free(report->groups[group_index].paths[path_index]);
        }
        free(report->groups[group_index].paths);
    }
    free(report->groups);
    report->groups = NULL;
    report->count = 0;
    report->capacity = 0;

}

/* Etat d'un fichier pendant la recherche de doublons :
 * hash calcule ou non (hashed), deja range dans un groupe ou non (grouped). */
typedef struct {
    const FileEntry *file_entry;
    uint64_t hash;
    int hashed;
    int grouped;
} FileEntryState;


/*Regroupe les fichiers par taille puis compare leur hash 64 bits*/
int duplicate_find_groups(const FileList *files, DuplicateReport *out_report){
    if(files == NULL || out_report == NULL) return -1;
    duplicate_report_free(out_report);

    if(files->count < 2) return 0;

    FileEntryState *entries = (FileEntryState *)calloc(files->count, sizeof(FileEntryState));
    if(entries == NULL) return -1;

    for(size_t i = 0; i < files->count; i++){
        entries[i].file_entry = &files->items[i];
    }

    /* Pour chaque fichier i pas encore range :
     * 1. s'il n'existe aucun autre fichier de meme taille, il ne peut pas avoir
     *    de doublon : on passe (on evite de lire le fichier pour rien) ;
     * 2. sinon on calcule son hash, puis celui de chaque fichier j de meme taille ;
     * 3. meme taille + meme hash = doublon : le premier cree le groupe, les
     *    suivants y sont ajoutes. */
    int status = 0;
    for(size_t i = 0; i < files->count; i++){
        if(entries[i].grouped) continue;

        int has_same_size = 0;
        for(size_t j = i + 1; j < files->count; j++ ){
            if(!entries[j].grouped && entries[j].file_entry->size == entries[i].file_entry->size){
                has_same_size = 1;
                break;
            }
        }

        if(!has_same_size) continue;

        if(!entries[i].hashed){
            if(compute_file_hash64(entries[i].file_entry->path, &entries[i].hash) != 0){
                entries[i].grouped = 1;
                continue;
            }
            entries[i].hashed = 1;
        }

        size_t matched_group_idx = out_report->count;
        int created_group = 0;

        for(size_t j = i + 1; j < files->count; j++){
            if(entries[j].grouped || entries[j].file_entry->size != entries[i].file_entry->size) continue;

            if(!entries[j].hashed){
                if(compute_file_hash64(entries[j].file_entry->path, &entries[j].hash) != 0){
                    entries[j].grouped = 1;
                    continue;
            }
            entries[j].hashed = 1;
            }

            if(entries[j].hash == entries[i].hash){
                if(!created_group){
                    if( report_add_group(out_report, (uint64_t)entries[i].file_entry->size, entries[i].hash,
                        entries[i].file_entry->path,
                        entries[j].file_entry->path) != 0){
                            status = -1;
                            break;
                        }

                        matched_group_idx = out_report->count - 1;
                        created_group = 1;
                        entries[i].grouped = 1;
                } else {
                    if(group_add_path(&out_report->groups[matched_group_idx],
                                        entries[j].file_entry->path) != 0){
                        status = -1;
                        break;
                    }
                }
                entries[j].grouped = 1;
            }
        }
        if(status != 0) break;
    }

    free(entries);
    if(status != 0){
        duplicate_report_free(out_report);
        return -1;
    }
    return 0;
}
