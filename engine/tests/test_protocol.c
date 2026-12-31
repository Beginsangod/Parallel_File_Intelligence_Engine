#include "protocol.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Verifie la lecture des commandes JSON : une commande valide est bien lue,
 * un JSON casse ou une commande sans request_id est refuse. */
int main(void) {
    ProtocolRequest request;
    protocol_request_init(&request);

    assert(protocol_parse_line(
        "{\"request_id\":\"req-1\",\"command\":\"search\",\"directory\":\"logs\",\"keyword\":\"ERROR\",\"case_sensitive\":false}",
        &request));
    assert(strcmp(request.request_id, "req-1") == 0);
    assert(strcmp(request.command, "search") == 0);
    assert(strcmp(request.directory, "logs") == 0);
    assert(request.case_sensitive == 0);
    protocol_request_free(&request);

    assert(!protocol_parse_line("{invalid", &request));
    assert(!protocol_parse_line("{\"command\":\"search\"}", &request));

    puts("protocol tests passed");
    return 0;
}
