#include "protocol.h"
#include "search.h"
#include "scanner.h"
#include "analyzer.h" /* CORRECTION : "Analyzer.h" ne compile pas sous Linux (le fichier est en minuscules) */
#include "duplicate.h"
#include "cancel.h"
#include "aggregator.h"
#include "thread_manager.h"

#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_BUFFER_SIZE 4096

/*
 * Organisation du moteur : 2 threads.
 *
 *  - Le thread principal (main) lit stdin ligne par ligne et ne fait
 *    QUE ca. Il reste donc toujours disponible pour recevoir "cancel".
 *  - Un thread de travail execute la commande en cours (search, scan...).
 *
 * Avant, main executait la commande lui-meme : pendant une longue recherche
 * il ne lisait plus stdin, donc un "cancel" n'etait lu qu'une fois la
 * recherche terminee. Il ne servait a rien.
 *
 * Un seul travail a la fois, dans l'ordre d'arrivee : si une commande arrive
 * pendant qu'un travail tourne, main attend la fin de ce travail avant de
 * lancer la suivante (comme avant, les commandes restent traitees dans
 * l'ordre). En usage normal ca n'arrive pas : l'interface desactive ses
 * boutons tant qu'un travail tourne.
 */

/* Ce que les deux threads partagent sur le travail en cours. */
typedef struct {
    PfMutex lock;          /* protege running et request_id */
    int running;           /* 1 tant que le thread de travail tourne */
    char request_id[129];  /* id du travail en cours (128 caracteres max, comme cote Electron) */
    CancelFlag cancel;     /* drapeau d'annulation (atomique, voir cancel.h) */

    /* Utilises seulement par main, donc sans verrou : */
    int has_thread;        /* 1 si "thread" n'a pas encore ete joint */
    PfThread thread;
} CurrentJob;

static CurrentJob current_job;
static int load_files(const ProtocolRequest *request, FileList *files);

typedef struct {
    const FileList *files;
    const char *keyword;
    int case_sensitive;
    Aggregator *agg;
} SearchJob;

typedef struct {
    const FileList *files;
    FileAnalysis *results;     /* results[index] : une case par fichier, une seule écriture chacune */
    Aggregator *agg;
} AnalyzeJob;

/* Tâche pour toute les fonctionnalités. */
static int search_task(size_t index, void *user) {
    SearchJob *job = (SearchJob *)user;
    int n = search_file(job->files->items[index].path, job->keyword, job->case_sensitive, aggregator_on_match, job->agg);
    aggregator_file_done(job->agg, n >= 0);
    if (n < 0) {
        /* CORRECTION : "\n" ajoute, sinon les messages se collent dans la console. */
        fprintf(stderr, "Fichier %s illisible\n", job->files->items[index].path);
        return 1;
    }
    return 0;
}

static int analyze_task(size_t index, void *user) {
    AnalyzeJob *job = (AnalyzeJob *)user;
    int status = analyzer_analyse_file(job->files->items[index].path, &job->results[index]);
    aggregator_file_done(job->agg, status == 0);
    /* CORRECTION : analyzer_analyse_file rend 0 quand tout va bien et -1 en cas
     * d'echec. Avant, "Fichier illisible" s'affichait pour les fichiers LUS. */
    if (status != 0) {
        fprintf(stderr, "Fichier %s illisible\n", job->files->items[index].path);
        return 1;
    }
    return 0;
}

/* Vérifie le dossier et le scanne. Retourne 1 si ok, 0 si une erreur a été émise.
 * ATTENTION a l'appel : 1 = succes, donc on s'arrete sur  if (!load_files(...))
 * CORRECTION : la liste est initialisee ici, pour qu'aucun appelant ne puisse
 * l'oublier (handle_analyse et handle_duplicate l'oubliaient : plantage). */
static int load_files(const ProtocolRequest *request, FileList *files) {
    file_list_init(files);

    if (request->directory == NULL || request->directory[0] == '\0')
    {
        protocol_emit_error(request->request_id , "not Directory path");
        return 0;
    }

    if (!scanner_collect(request->directory, files)) {
        protocol_emit_error(request->request_id, "unreadable folder");
        file_list_free(files);
        return 0;
    }
    return 1;
}

static void handle_search(const ProtocolRequest *request, const CancelFlag *cancel) {
    if (request->keyword == NULL || request->keyword[0] == '\0')
    {
        protocol_emit_error(request->request_id, "not keyword");
        return;
    }
    
    FileList files;
    /* CORRECTION : "!" ajoute. Avant, on quittait quand le dossier etait BON
     * (plus aucun evenement apres "started"), et on continuait quand il etait
     * mauvais (error puis completed). */
    if (!load_files(request, &files)) {
        return;
    }

    Aggregator *agg =  aggregator_create(request->request_id, (int)files.count);
    if (agg == NULL)
    {
        protocol_emit_error(request->request_id, "Echec initialisation de l'aggregator");
        file_list_free(&files); /* CORRECTION : la liste n'etait pas liberee ici */
        return;
    }
    
    SearchJob job;
    job.agg = agg;
    job.case_sensitive = request->case_sensitive;
    job.files = &files;
    job.keyword = request->keyword;

    if(thread_manager_run(files.count, request->threads_per_process, search_task, &job, cancel) == -1){
        protocol_emit_error(request->request_id, "Le thread Manager a rencontré un problème");
        aggregator_destroy(agg);
        file_list_free(&files);
        return;
    }

    if(cancel_flag_is_set(cancel)) {
        aggregator_cancelled(agg);
    } else {
        aggregator_finish(agg);
    }
    aggregator_destroy(agg);
    file_list_free(&files);
}

/* La commande "scan" : les statistiques d'un dossier, pour la page Data Explorer. */
static void handle_scan(const ProtocolRequest *request, const CancelFlag *cancel) {
    /* 2. Lancer le chronometre, puis le scanner. */
    double started_at = pf_now_ms();
    FileList files;
    if (!load_files(request, &files)) { /* CORRECTION : "!" ajoute (voir handle_search) */
        return;
    }

    /* Annulation : scanner_collect ne peut pas etre interrompu en route,
     * donc on ne verifie qu'apres. Si "cancel" est arrive pendant le
     * parcours, on n'envoie pas les statistiques. */
    if (cancel_flag_is_set(cancel)) {
        protocol_emit_cancelled(request->request_id, 0, (int)files.count);
        file_list_free(&files);
        return;
    }

    /* 3. Envoyer les statistiques, puis dire que c'est fini. */
    protocol_emit_scan_result(request->request_id, request->directory,
                              (long long)files.directory_count, (long long)files.count,
                              (long long)files.total_bytes, pf_now_ms() - started_at);
    protocol_emit_completed(request->request_id, 0, (int)files.count);

    /* 4. Rendre la memoire de la liste. */
    file_list_free(&files);
}

/* Libere le tableau de resultats d'analyse : chaque case, puis le tableau.
 * CORRECTION : avant, analyzer_file_info_free(job.results) ne liberait que
 * la case 0 et jamais le tableau lui-meme (fuite memoire). */
static void free_analysis_results(FileAnalysis *results, size_t count) {
    if (results == NULL) return;
    for (size_t i = 0; i < count; i++) {
        analyzer_file_info_free(&results[i]); /* sans danger sur une case jamais remplie (calloc) */
    }
    free(results);
}

static void handle_analyse(const ProtocolRequest *request, const CancelFlag *cancel) {
    FileList files;
    /* CORRECTION : le resultat de load_files etait ignore. */
    if (!load_files(request, &files)) {
        return;
    }

    /* CORRECTION : calloc (cases a zero, donc liberables meme si une tache ne
     * les remplit pas, par exemple apres un cancel) et resultat verifie.
     * "count ? count : 1" : malloc(0) peut rendre NULL sur un dossier vide. */
    FileAnalysis *results = calloc(files.count ? files.count : 1, sizeof(FileAnalysis));
    if (results == NULL) {
        protocol_emit_error(request->request_id, "out of memory");
        file_list_free(&files);
        return;
    }

    Aggregator *agg = aggregator_create(request->request_id, (int)files.count);
    if (agg == NULL)
    {
        protocol_emit_error(request->request_id, "Echec initialisation de l'aggregator");
        free_analysis_results(results, files.count);
        file_list_free(&files);
        return;
    }

    AnalyzeJob job;
    job.agg = agg;
    job.files = &files;
    job.results = results;

    if(thread_manager_run(files.count, request->threads_per_process, analyze_task, &job, cancel) == -1){
        protocol_emit_error(request->request_id, "Le thread Manager a rencontré un problème");
        aggregator_destroy(agg);
        free_analysis_results(results, files.count);
        file_list_free(&files);
        return;
    }

    if(cancel_flag_is_set(cancel)) {
        aggregator_cancelled(agg);
    } else {
        aggregator_finish(agg);
    }
    /* NOTE : les resultats (lignes, mots, taille par fichier) sont calcules mais
     * pas encore envoyes a l'interface : il faudra un evenement dedie dans
     * docs/PROTOCOL.md (par exemple "analyze_result"). */
    aggregator_destroy(agg);
    free_analysis_results(results, files.count);
    file_list_free(&files);
}

static void handle_duplicate(const ProtocolRequest *request, const CancelFlag *cancel) {
    FileList files;
    /* CORRECTION : "!" ajoute, et la liste est maintenant initialisee dans
     * load_files (avant : liste non initialisee = plantage du moteur). */
    if (!load_files(request, &files)) {
        return;
    }
    protocol_emit_progress(request->request_id, 0, (int)files.count);

    if(cancel_flag_is_set(cancel)) {
        /* CORRECTION : 0 fichier traite (et non request->processes, qui est le
         * nombre de processus demandes par l'interface). */
        protocol_emit_cancelled(request->request_id, 0, (int)files.count);
        file_list_free(&files);
        return;
    } 

    DuplicateReport report;
    duplicate_report_init(&report);
    if(duplicate_find_groups(&files, &report) != 0) {
        protocol_emit_error(request->request_id , "Duplicate failed");
        file_list_free(&files);
        duplicate_report_free(&report);
        return ;
    }

    /* Nombre de fichiers "en trop" : un groupe de 3 copies = 2 doublons. */
    int extra = 0;

    for (size_t i = 0; i < report.count; i++)
    {
        extra += (int)report.groups[i].count - 1;
    }
    
    /* CORRECTION : tous les fichiers ont ete compares, donc processed_files =
     * files.count (et non request->processes). */
    protocol_emit_progress(request->request_id, (int)files.count, (int)files.count);
    protocol_emit_completed(request->request_id, extra, (int)files.count);

    duplicate_report_free(&report);
    file_list_free(&files);
}

/* Le thread de travail : execute UNE commande, puis se termine.
 * Il recoit une copie de la requete et la libere lui-meme a la fin. */
static void run_job(void *argument) {
    ProtocolRequest *request = (ProtocolRequest *)argument;
    const CancelFlag *cancel = &current_job.cancel;

    if (strcmp(request->command, "scan") == 0) {
        handle_scan(request, cancel);
    } else if (strcmp(request->command, "search") == 0) {
        handle_search(request, cancel);
    } else if (strcmp(request->command, "analyze") == 0 /* CORRECTION : etait "analyZe", jamais reconnu */) {
        handle_analyse(request, cancel);
    } else if (strcmp(request->command, "duplicate") == 0) {
        handle_duplicate(request, cancel);
    }

    protocol_request_free(request);
    free(request);

    /* Dire a main que le travail est fini : un "cancel" arrivant
     * maintenant ne correspondra plus a aucun travail. */
    pf_mutex_lock(&current_job.lock);
    current_job.running = 0;
    pf_mutex_unlock(&current_job.lock);
}

/* Attend la fin du thread de travail precedent, s'il y en a un.
 * S'il est deja fini, rend la main tout de suite. */
static void wait_previous_job(void) {
    if (current_job.has_thread) {
        pf_thread_join(current_job.thread);
        current_job.has_thread = 0;
    }
}

static int is_job_command(const char *command) {
    return strcmp(command, "search") == 0 || strcmp(command, "scan") == 0 ||
           strcmp(command, "analyze") == 0 || strcmp(command, "duplicate") == 0;
}

/* Lance une commande dans un nouveau thread de travail. */
static void start_job(ProtocolRequest *request) {
    /* Un seul travail a la fois : on attend que le precedent soit fini. */
    wait_previous_job();

    /* Le thread recoit sa propre copie de la requete. On "deplace" les
     * chaines (request_id, directory...) vers la copie, puis on remet
     * l'original a zero pour que main ne les libere pas une deuxieme fois. */
    ProtocolRequest *copy = (ProtocolRequest *)malloc(sizeof(*copy));
    if (copy == NULL) {
        protocol_emit_error(request->request_id, "out of memory");
        return;
    }
    *copy = *request;
    protocol_request_init(request);

    pf_mutex_lock(&current_job.lock);
    snprintf(current_job.request_id, sizeof(current_job.request_id), "%s", copy->request_id);
    cancel_flag_reset(&current_job.cancel); /* nouveau travail : drapeau baisse */
    current_job.running = 1;
    pf_mutex_unlock(&current_job.lock);

    /* "started" est envoye ici, avant le demarrage du thread, pour qu'il
     * arrive toujours avant les evenements du travail. */
    protocol_emit_started(copy->request_id);

    if (!pf_thread_start(&current_job.thread, run_job, copy)) {
        protocol_emit_error(copy->request_id, "cannot start worker thread");
        pf_mutex_lock(&current_job.lock);
        current_job.running = 0;
        pf_mutex_unlock(&current_job.lock);
        protocol_request_free(copy);
        free(copy);
        return;
    }
    current_job.has_thread = 1;
}

/* La commande "cancel" : {"request_id":"<id du travail a annuler>","command":"cancel"}
 * On ne fait que lever le drapeau. C'est le thread de travail qui, en le
 * voyant, s'arrete et envoie l'evenement "cancelled". */
static void handle_cancel(const ProtocolRequest *request) {
    pf_mutex_lock(&current_job.lock);
    int found = current_job.running &&
                strcmp(current_job.request_id, request->request_id) == 0;
    if (found) {
        cancel_flag_request(&current_job.cancel);
    }
    pf_mutex_unlock(&current_job.lock);

    if (!found) {
        /* Travail deja fini, ou id inconnu : rien a annuler. */
        protocol_emit_error(request->request_id, "no running job with this request_id");
    }
}

int main(void) {
    pf_init();
    protocol_init(); /* verrou sur stdout : deux threads y ecrivent */
    pf_mutex_init(&current_job.lock);
    cancel_flag_reset(&current_job.cancel);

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

        if (strcmp(request.command, "cancel") == 0) {
            handle_cancel(&request); /* immediat, meme si un travail tourne */
        } else if (is_job_command(request.command)) {
            start_job(&request);
        } else {
            protocol_emit_error(request.request_id, "unknown command");
        }

        protocol_request_free(&request);
    }

    /* stdin est ferme (Electron s'arrete, ou fin d'un test) : on laisse le
     * travail en cours se terminer normalement avant de quitter. */
    wait_previous_job();
    pf_mutex_destroy(&current_job.lock);
    return 0;
}
