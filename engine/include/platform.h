#ifndef PLATFORM_H
#define PLATFORM_H

typedef enum {
    PLATFORM_RESULT_SUCCESS = 0,
    PLATFORM_RESULT_NOT_IMPLEMENTED = 1
} PlatformResult;

PlatformResult platform_initialize(void);
PlatformResult platform_process_ping(void);

#endif
