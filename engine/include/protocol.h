#ifndef PROTOCOL_H
#define PROTOCOL_H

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
int protocol_emit_error(const char *request_id, const char *message);
/* Le travail a ete arrete par la commande "cancel".
 * processed = fichiers deja traites, total = fichiers prevus. */
int protocol_emit_cancelled(const char *request_id, int processed, int total);

#endif
