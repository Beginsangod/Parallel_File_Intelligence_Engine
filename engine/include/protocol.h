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

void protocol_request_init(ProtocolRequest *request);
void protocol_request_free(ProtocolRequest *request);
int protocol_parse_line(const char *line, ProtocolRequest *request);
int protocol_emit_started(const char *request_id);
int protocol_emit_progress(const char *request_id, int processed, int total);
int protocol_emit_match(const char *request_id, const char *file, int line, const char *content);
int protocol_emit_completed(const char *request_id, int total_matches, int processed);
int protocol_emit_error(const char *request_id, const char *message);

#endif
