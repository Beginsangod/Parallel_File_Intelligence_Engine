#ifndef PLATFORM_H
#define PLATFORM_H
/*
* platform.h : la boite a outils du moteur.
 * Tout ce qui s'ecrit differemment sous Windows et sous Linux
 * (threads, verrous, processus, dossiers, horloge) est cache ici.
 * Le reste du moteur appelle seulement les fonctions pf_... ci-dessous
 * et ne sait jamais sur quel systeme il tourne.
 */
#include <stdint.h>
#include <stdio.h>

#ifdef _WIN32
#include <windows.h>


typedef HANDLE PfThread; /*thread windows*/

typedef CRITICAL_SECTION PfMutex; /*verrou windows*/

typedef struct {
    HANDLE handle; // processus ouvrier

    FILE *to_child; // tuyau :chef -> ouvrier

    FILE *from_child; // tuyau : ouvrier -> chef

} PfProcess;
#define PF_PATH_SEPARATOR '\\'
#else
#include <pthread.h>
#include <sys/types.h>
typedef pthread_t PfThread;
typedef pthread_mutex_t PfMutex;
typedef struct {
    pid_t pid;
    FILE *to_child;
    FILE *from_child;

}PfProcess;
#define PF_PATH_SEPARATOR '/'
#endif

/* travail d'un thread : fonction qui recoit un pointeur*/

typedef void (*PfThreadFunction)(void *argument);

/*processus ouvrier : lire les ordres dans input, 
ecrire les resultats dans output, rendre 0 si tout va bien
*/
typedef int (*PfWorkerFunction)(FILE *input, FILE *output);

/*elle est appelee pour chaque element, rend 0 pour tout arreter*/
typedef int (*PfDirectoryCallback)(const char *name, int is_directory, int64_t size, void *context);

/*Preparation generale, a appeler une fois au debut du programme*/
void pf_init(void);

/*demarrer un thread puis attendre qu'il ait fini (join)*/
int pf_thread_start(PfThread *thread, PfThreadFunction function, void *argument);
void pf_thread_join(PfThread thread);

/*verrous (mutex) : cle unique*/
void pf_mutex_init(PfMutex *mutex);
void pf_mutex_lock(PfMutex *mutex);
void pf_mutex_unlock(PfMutex *mutex);
void pf_mutex_destroy(PfMutex *mutex);

/*lancer un un ouvrier relie par deux tuyaux et l'attendre*/

int pf_process_spawn_worker(PfProcess *process, PfWorkerFunction worker);
int pf_process_wait(PfProcess *process);
/* Ferme le tuyau d'ordres d'un ouvrier : il verra alors la fin de son entree.
 * A utiliser a la place de fclose(process->to_child). */
void pf_process_close_input(PfProcess *process);

/*Fichiers et dossiers*/
FILE *pf_open_for_reading(const char *path);
int pf_seek(FILE *file, int64_t offset);
int pf_list_directory(const char *path, PfDirectoryCallback callback, void *context);

double pf_now_ms(void);
void pf_set_binary_mode(FILE *file);


#endif
