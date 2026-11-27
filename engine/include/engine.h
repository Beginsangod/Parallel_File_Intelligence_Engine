#ifndef ENGINE_H
#define ENGINE_H

typedef struct {
    int processes;
    int threads_per_process;
} EngineOptions;

int engine_run(void);

#endif
