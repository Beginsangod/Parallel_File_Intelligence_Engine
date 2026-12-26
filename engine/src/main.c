#include "protocol.h"
#include "search.h"
#include "scanner.h"
#include "cancel.h"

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

typedef struct {
    const char *request_id;
} SearchContext;

static void on_match(const char *file, int line, const char *content, void *user) {
    const SearchContext *ctx = (const SearchContext *)user;
    protocol_emit_match(ctx->request_id, file, line, content);
}

static void handle_search(const ProtocolRequest *request, const CancelFlag *cancel) {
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
        /* Annulation : on regarde le drapeau avant chaque fichier.
         * S'il est leve, on previent l'interface ("cancelled" avec le nombre
         * de fichiers deja traites) et on s'arrete sans envoyer "completed".
         * Limite : un fichier deja commence est lu jusqu'au bout, donc sur un
         * tres gros fichier l'arret peut prendre un peu de temps. */
        if (cancel_flag_is_set(cancel)) {
            protocol_emit_cancelled(request->request_id, (int)i, (int)files.count);
            file_list_free(&files);
            return;
        }

        int n = search_file(files.items[i].path, request->keyword, request->case_sensitive, on_match, &ctx);
        /* 4. n >= 0 : ajouter à total_matches ; n == -1 : fichier illisible (voir plus bas) */
        if (n >= 0) {
            total_matches += n; 
        } else {
            fprintf(stderr, "le fichier: %s est illisible\n", files.items[i].path);
        }
        /* 5. progress (i + 1) / files.count */
        progress = (i + 1) / (int)files.count;
        protocol_emit_progress(request->request_id, (int)(i + 1), (int)files.count);
    }

    /* 6. completed : total_matches, nombre de fichiers traités */
    protocol_emit_completed(request->request_id, total_matches, (int)files.count);
    file_list_free(&files);
}

/* La commande "scan" : les statistiques d'un dossier, pour la page Data Explorer. */
static void handle_scan(const ProtocolRequest *request, const CancelFlag *cancel) {
    /* 1. Verifier qu'on a bien recu un dossier. */
    if (request->directory == NULL || request->directory[0] == '\0') {
        protocol_emit_error(request->request_id, "not Directory path");
        return;
    }

    /* 2. Lancer le chronometre, puis le scanner. */
    double started_at = pf_now_ms();
    FileList files;
    file_list_init(&files);
    if (!scanner_collect(request->directory, &files)) {
        protocol_emit_error(request->request_id, "unreadable folder");
        file_list_free(&files);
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

/* Le thread de travail : execute UNE commande, puis se termine.
 * Il recoit une copie de la requete et la libere lui-meme a la fin. */
static void run_job(void *argument) {
    ProtocolRequest *request = (ProtocolRequest *)argument;
    const CancelFlag *cancel = &current_job.cancel;

    if (strcmp(request->command, "scan") == 0) {
        handle_scan(request, cancel);
    } else if (strcmp(request->command, "search") == 0) {
        handle_search(request, cancel);
    } else {
        /* "analyze" et "duplicate" : pas encore branches, reponse vide. */
        protocol_emit_progress(request->request_id, 0, 0);
        protocol_emit_completed(request->request_id, 0, 0);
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
