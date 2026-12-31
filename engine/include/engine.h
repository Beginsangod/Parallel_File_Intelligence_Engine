#ifndef ENGINE_H
#define ENGINE_H

/* Fichier du squelette de depart, plus utilise : le moteur demarre dans
 * main() (main.c) et les options arrivent dans chaque commande JSON
 * (processes, threads_per_process). engine_run n'est defini nulle part. */
typedef struct {
    int processes;
    int threads_per_process;
} EngineOptions;

int engine_run(void);

#endif
