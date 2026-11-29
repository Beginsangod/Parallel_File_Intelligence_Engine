#include "protocol.h"

#include <stdio.h>
#include <string.h>

#define INPUT_BUFFER_SIZE 4096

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
        } else if (strcmp(request.command, "search") == 0 ||
                   strcmp(request.command, "scan") == 0 ||
                   strcmp(request.command, "analyze") == 0 ||
                   strcmp(request.command, "duplicate") == 0) {
            protocol_emit_progress(request.request_id, 0, 0);
            protocol_emit_completed(request.request_id, 0, 0);
        } else {
            protocol_emit_error(request.request_id, "unknown command");
        }

        protocol_request_free(&request);
    }

    return 0;
}
