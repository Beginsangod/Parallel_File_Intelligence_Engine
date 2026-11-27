#include "scanner.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    assert(scanner_ping() == 1);
    puts("scanner tests passed");
    return 0;
}
