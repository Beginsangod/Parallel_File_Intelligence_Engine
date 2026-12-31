#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h> /* size_t */

/* Une commande recue de l'interface, une fois le JSON lu.
 * Les chaines sont des copies (malloc) : protocol_request_free les libere. */
typedef struct {
    char *request_id;
    char *command;
    char *directory;
    char *keyword;
    int case_sensitive;
    int processes;
    int threads_per_process;
} ProtocolRequest;

/* A appeler une fois au debut de main : prepare le verrou de stdout.
 * Plusieurs threads envoient des evenements ; sans verrou, deux lignes
 * JSON pourraient se melanger et l'interface ne pourrait plus les lire. */
void protocol_init(void);

/* Lit un texte JSON (comme cJSON_Parse), mais un seul thread a la fois.
 * cJSON_Parse ecrit dans une variable globale de cJSON (son message
 * d'erreur) : deux threads qui l'appellent en meme temps se marchent dessus
 * (detecte par ThreadSanitizer). Toute lecture JSON du chef passe donc par
 * ici. Le resultat se libere avec cJSON_Delete. */
struct cJSON;
struct cJSON *protocol_json_parse(const char *text);

/* Lecture d'une commande :
 *  - protocol_request_init : met tous les champs a zero ;
 *  - protocol_request_free : libere les chaines puis remet a zero ;
 *  - protocol_parse_line   : lit une ligne JSON ; rend 0 si le JSON est invalide
 *    ou s'il manque request_id ou command.
 * Envoi d'un evenement (une ligne JSON sur stdout, protegee par un verrou) :
 * chaque protocol_emit_... rend 1 si l'ecriture a reussi. */
void protocol_request_init(ProtocolRequest *request);
void protocol_request_free(ProtocolRequest *request);
int protocol_parse_line(const char *line, ProtocolRequest *request);
int protocol_emit_started(const char *request_id);
int protocol_emit_progress(const char *request_id, int processed, int total);
int protocol_emit_match(const char *request_id, const char *file, int line, const char *content);
int protocol_emit_completed(const char *request_id, int total_matches, int processed);
int protocol_emit_scan_result(const char *request_id, const char *directory,
                              long long directories, long long files,
                              long long total_bytes, double duration_ms);
/* Erreur sur une commande (dossier illisible, commande inconnue...). */
int protocol_emit_error(const char *request_id, const char *message);
/* Le travail a ete arrete par la commande "cancel".
 * processed = fichiers deja traites, total = fichiers prevus. */
int protocol_emit_cancelled(const char *request_id, int processed, int total);

/* Resultat de la commande "analyze" (totaux sur tous les fichiers lus).
 * unreadable = fichiers qui n'ont pas pu etre ouverts. */
int protocol_emit_analyze_result(const char *request_id, long long files,
                                 long long total_bytes, long long total_lines,
                                 long long total_words, long long binary_files,
                                 long long unreadable_files);

/* Un groupe de fichiers identiques (commande "duplicate") : leur taille
 * commune et leurs chemins. Un evenement par groupe. */
int protocol_emit_duplicate_group(const char *request_id, long long size,
                                  char *const *paths, size_t count);

#endif
