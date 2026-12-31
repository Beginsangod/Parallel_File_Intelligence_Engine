#include "protocol.h"
#include "platform.h"

#include <cJSON.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Copie une chaine dans une nouvelle zone memoire (NULL reste NULL). */
static char *duplicate_string(const char *value) {
    if (value == NULL) {
        return NULL;
    }

    size_t length = strlen(value) + 1;
    char *copy = (char *)malloc(length);
    if (copy != NULL) {
        memcpy(copy, value, length);
    }
    return copy;
}

/* Met tous les champs a zero (chaines a NULL). */
void protocol_request_init(ProtocolRequest *request) {
    if (request == NULL) {
        return;
    }
    memset(request, 0, sizeof(*request));
}

/* Libere les chaines copiees par protocol_parse_line, puis remet a zero. */
void protocol_request_free(ProtocolRequest *request) {
    if (request == NULL) {
        return;
    }
    free(request->request_id);
    free(request->command);
    free(request->directory);
    free(request->keyword);
    protocol_request_init(request);
}

/* Lit une ligne JSON envoyee par l'interface et remplit `request`.
 * request_id et command sont obligatoires (sinon on rend 0). Les autres
 * champs sont facultatifs : directory et keyword restent NULL s'ils manquent,
 * case_sensitive vaut 0, processes et threads_per_process valent 1. */
int protocol_parse_line(const char *line, ProtocolRequest *request) {
    if (line == NULL || request == NULL) {
        return 0;
    }

    cJSON *root = protocol_json_parse(line);
    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return 0;
    }

    cJSON *request_id = cJSON_GetObjectItemCaseSensitive(root, "request_id");
    cJSON *command = cJSON_GetObjectItemCaseSensitive(root, "command");
    cJSON *directory = cJSON_GetObjectItemCaseSensitive(root, "directory");
    cJSON *keyword = cJSON_GetObjectItemCaseSensitive(root, "keyword");
    cJSON *case_sensitive = cJSON_GetObjectItemCaseSensitive(root, "case_sensitive");
    cJSON *processes = cJSON_GetObjectItemCaseSensitive(root, "processes");
    cJSON *threads = cJSON_GetObjectItemCaseSensitive(root, "threads_per_process");

    if (request_id == NULL || !cJSON_IsString(request_id) ||
        command == NULL || !cJSON_IsString(command)) {
        cJSON_Delete(root);
        return 0;
    }

    request->request_id = duplicate_string(request_id->valuestring);
    request->command = duplicate_string(command->valuestring);
    request->directory = directory != NULL && cJSON_IsString(directory)
                             ? duplicate_string(directory->valuestring)
                             : NULL;
    request->keyword = keyword != NULL && cJSON_IsString(keyword)
                           ? duplicate_string(keyword->valuestring)
                           : NULL;
    request->case_sensitive = case_sensitive != NULL && cJSON_IsBool(case_sensitive)
                                  ? cJSON_IsTrue(case_sensitive)
                                  : 0;
    request->processes = processes != NULL && cJSON_IsNumber(processes)
                             ? processes->valueint
                             : 1;
    request->threads_per_process = threads != NULL && cJSON_IsNumber(threads)
                                       ? threads->valueint
                                       : 1;

    cJSON_Delete(root);
    return request->request_id != NULL && request->command != NULL;
}

/* Verrou de stdout. "ready" vaut 0 tant que protocol_init n'a pas ete
 * appele (cas des tests unitaires, qui n'ont qu'un thread) : on ecrit
 * alors sans verrou. */
static PfMutex output_lock;
static int output_lock_ready = 0;

/* Verrou des lectures JSON (voir protocol_json_parse dans protocol.h).
 * Prepare en meme temps que celui de stdout, par protocol_init. */
static PfMutex parse_lock;

/* Prepare les deux verrous (stdout et lecture JSON). A appeler une fois, au debut de main. */
void protocol_init(void) {
    if (!output_lock_ready) {
        pf_mutex_init(&output_lock);
        pf_mutex_init(&parse_lock);
        output_lock_ready = 1;
    }
}

/* cJSON_Parse sous verrou : voir l'explication dans protocol.h. */
cJSON *protocol_json_parse(const char *text) {
    if (output_lock_ready) {
        pf_mutex_lock(&parse_lock);
    }
    cJSON *root = cJSON_Parse(text);
    if (output_lock_ready) {
        pf_mutex_unlock(&parse_lock);
    }
    return root;
}

/* Ecrit un objet JSON sur une seule ligne de stdout, puis vide le tampon
 * (fflush) pour qu'Electron le recoive tout de suite. Rend 1 si ok. */
static int emit_object(cJSON *object) {
    char *json = cJSON_PrintUnformatted(object);
    if (json == NULL) {
        return 0;
    }
    /* Une ligne entiere (printf + fflush) a la fois : un autre thread
     * ne peut pas glisser sa ligne au milieu de la notre. */
    if (output_lock_ready) {
        pf_mutex_lock(&output_lock);
    }
    int result = printf("%s\n", json) >= 0;
    if (result && fflush(stdout) != 0){
        result = 0;
    }
    if (output_lock_ready) {
        pf_mutex_unlock(&output_lock);
    }
    free(json);
    return result;
}

/* Cree l'objet commun a tous les evenements : {"request_id":...,"event":...}. */
static cJSON *base_event(const char *request_id, const char *event) {
    cJSON *object = cJSON_CreateObject();
    if (object != NULL) {
        cJSON_AddStringToObject(object, "request_id", request_id != NULL ? request_id : "");
        cJSON_AddStringToObject(object, "event", event);
    }
    return object;
}

/* {"event":"started"} : la commande a ete acceptee et commence. */
int protocol_emit_started(const char *request_id) {
    cJSON *event = base_event(request_id, "started");
    int result = event != NULL && emit_object(event);
    cJSON_Delete(event);
    return result;
}

/* {"event":"progress"} : processed fichiers traites sur total. */
int protocol_emit_progress(const char *request_id, int processed, int total) {
    cJSON *event = base_event(request_id, "progress");
    if (event == NULL) {
        return 0;
    }
    cJSON_AddNumberToObject(event, "processed_files", processed);
    cJSON_AddNumberToObject(event, "total_files", total);
    int result = emit_object(event);
    cJSON_Delete(event);
    return result;
}

/* {"event":"match"} : une ligne trouvee (fichier, numero de ligne, texte). */
int protocol_emit_match(const char *request_id, const char *file, int line, const char *content) {
    cJSON *event = base_event(request_id, "match");
    if (event == NULL) {
        return 0;
    }
    cJSON_AddStringToObject(event, "file", file);
    cJSON_AddNumberToObject(event, "line", line);
    cJSON_AddStringToObject(event, "content", content);
    int result = emit_object(event);
    cJSON_Delete(event);
    return result;
}

/* {"event":"completed"} : fin normale, avec les totaux. */
int protocol_emit_completed(const char *request_id, int total_matches, int processed) {
    cJSON *event = base_event(request_id, "completed");
    if (event == NULL) {
        return 0;
    }
    cJSON_AddNumberToObject(event, "total_matches", total_matches);
    cJSON_AddNumberToObject(event, "processed_files", processed);
    int result = emit_object(event);
    cJSON_Delete(event);
    return result;
}

int protocol_emit_scan_result(const char *request_id, const char *directory,
                              long long directories, long long files,
                              long long total_bytes, double duration_ms) {
    cJSON *event = base_event(request_id, "scan_result");
    if (event == NULL) {
        return 0;
    }
    cJSON_AddStringToObject(event, "directory", directory);
    cJSON_AddNumberToObject(event, "directories", (double)directories);
    cJSON_AddNumberToObject(event, "files", (double)files);
    cJSON_AddNumberToObject(event, "total_bytes", (double)total_bytes);
    cJSON_AddNumberToObject(event, "duration_ms", duration_ms);
    int result = emit_object(event);
    cJSON_Delete(event);
    return result;
}

/* {"event":"error"} : la commande a echoue, avec un message. */
int protocol_emit_error(const char *request_id, const char *message) {
    cJSON *event = base_event(request_id, "error");
    if (event == NULL) {
        return 0;
    }
    cJSON_AddStringToObject(event, "message", message);
    int result = emit_object(event);
    cJSON_Delete(event);
    return result;
}

/* {"event":"cancelled"} : arrete par "cancel" apres processed fichiers. */
int protocol_emit_cancelled(const char *request_id, int processed, int total) {
    cJSON *event = base_event(request_id, "cancelled");
    if (event == NULL) {
        return 0;
    }
    cJSON_AddNumberToObject(event, "processed_files", processed);
    cJSON_AddNumberToObject(event, "total_files", total);
    int result = emit_object(event);
    cJSON_Delete(event);
    return result;
}

int protocol_emit_analyze_result(const char *request_id, long long files,
                                 long long total_bytes, long long total_lines,
                                 long long total_words, long long binary_files,
                                 long long unreadable_files) {
    cJSON *event = base_event(request_id, "analyze_result");
    if (event == NULL) {
        return 0;
    }
    cJSON_AddNumberToObject(event, "files", (double)files);
    cJSON_AddNumberToObject(event, "total_bytes", (double)total_bytes);
    cJSON_AddNumberToObject(event, "total_lines", (double)total_lines);
    cJSON_AddNumberToObject(event, "total_words", (double)total_words);
    cJSON_AddNumberToObject(event, "binary_files", (double)binary_files);
    cJSON_AddNumberToObject(event, "unreadable_files", (double)unreadable_files);
    int result = emit_object(event);
    cJSON_Delete(event);
    return result;
}

int protocol_emit_duplicate_group(const char *request_id, long long size,
                                  char *const *paths, size_t count) {
    cJSON *event = base_event(request_id, "duplicate_group");
    if (event == NULL) {
        return 0;
    }
    cJSON_AddNumberToObject(event, "size", (double)size);
    cJSON *list = cJSON_AddArrayToObject(event, "paths");
    for (size_t i = 0; list != NULL && i < count; i++) {
        cJSON_AddItemToArray(list, cJSON_CreateString(paths[i]));
    }
    int result = list != NULL && emit_object(event);
    cJSON_Delete(event);
    return result;
}
