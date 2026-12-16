#include "protocol.h"
#include "search.h"
#include "scanner.h"

#include <stdio.h>
#include <string.h>

#define INPUT_BUFFER_SIZE 4096

typedef struct {
    const char *request_id;
} SearchContext;

static void on_match(const char *file, int line, const char *content, void *user) {
    const SearchContext *ctx = (const SearchContext *)user;
    protocol_emit_match(ctx->request_id, file, line, content);
}

static void handle_search(const ProtocolRequest *request) {
    if (request->directory == NULL || request->directory[0] == '\0')
    {
        protocol_emit_error(request->request_id , "not Directory path");
        return;
    }
    if (request->keyword == NULL || request->keyword[0] == '\0')
    {
        protocol_emit_error(request->request_id, "not keyword");
        return;
    }

    FileList files;
    file_list_init(&files);
    if (!scanner_collect(request->directory, &files)) {
        protocol_emit_error(request->request_id, "unreadable folder");
        file_list_free(&files);
        return;
    }

    SearchContext ctx = { request->request_id };
    int total_matches = 0;
    int progress = 0;
    protocol_emit_progress(request->request_id, progress, (int)files.count);

    for (size_t i = 0; i < files.count; i++) {
        int n = search_file(files.items[i].path, request->keyword, request->case_sensitive, on_match, &ctx);
        /* 4. n >= 0 : ajouter à total_matches ; n == -1 : fichier illisible (voir plus bas) */
        if (n >= 0) {
            total_matches += n; 
        } else {
            fprintf(stderr, "le fichier: %s est illisible", files.items[i].path);
        }
        /* 5. progress (i + 1) / files.count */
        progress = (i + 1) / (int)files.count;
        protocol_emit_progress(request->request_id, (int)(i + 1), (int)files.count);
    }

    /* 6. completed : total_matches, nombre de fichiers traités */
    protocol_emit_completed(request->request_id, total_matches, (int)files.count);
    file_list_free(&files);
}

int main(void) {
    char line[INPUT_BUFFER_SIZE];

    while (fgets(line, sizeof(line), stdin) != NULL) {
        size_t length = strlen(line);
        if (length > 0 && line[length - 1] == '\n') {
            line[length - 1] = '\0';
            length--;
        }

        if (length == 0) {
            protocol_emit_error("", "empty input");
            continue;
        }

        ProtocolRequest request;
        protocol_request_init(&request);
        if (!protocol_parse_line(line, &request)) {
            protocol_emit_error("", "invalid JSON or missing request_id/command");
            continue;
        }

        protocol_emit_started(request.request_id);

        if (strcmp(request.command, "cancel") == 0) {
            protocol_emit_error(request.request_id, "cancel is not implemented");
        } else if (strcmp(request.command, "scan") == 0 ||
                   strcmp(request.command, "analyze") == 0 ||
                   strcmp(request.command, "duplicate") == 0) {
            protocol_emit_progress(request.request_id, 0, 0);
            protocol_emit_completed(request.request_id, 0, 0);
        } else if (strcmp(request.command, "search") == 0)
        {
            handle_search(&request);
        } else {
            protocol_emit_error(request.request_id, "unknown command");
        }

        protocol_request_free(&request);
    }

    return 0;
}
