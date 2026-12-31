/* Evite les avertissements de Visual Studio sur wcscpy/wcscat. */
#define _CRT_SECURE_NO_WARNINGS

#include "platform.h"

#include <fcntl.h>   /* _O_BINARY, _O_RDONLY, _O_WRONLY */
#include <io.h>      /* _open_osfhandle, _setmode, _fileno */
#include <process.h> /* _beginthreadex */
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* Preparation generale (rien a faire sous Windows, voir la version Linux). */
void pf_init(void) {
    /* Rien a preparer sous Windows. */
}

/* Windows ecrit ses chemins en "caracteres larges" (UTF-16), alors que notre
 * moteur utilise l'UTF-8 partout. Ces deux fonctions traduisent. */
static wchar_t *utf8_to_wide(const char *text) {
    int count = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    if (count <= 0) {
        return NULL;
    }
    wchar_t *wide = malloc((size_t)count * sizeof(wchar_t));
    if (wide != NULL) {
        MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, count);
    }
    return wide;
}

/* Traduction inverse : UTF-16 de Windows -> UTF-8 du moteur. */
static char *wide_to_utf8(const wchar_t *wide) {
    int count = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
    if (count <= 0) {
        return NULL;
    }
    char *text = malloc((size_t)count);
    if (text != NULL) {
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, count, NULL, NULL);
    }
    return text;
}

/* ---------- Threads ---------- */

typedef struct {
    PfThreadFunction function;
    void *argument;
} ThreadStart;

/* Point de depart de chaque thread : deballe le paquet ThreadStart et
 * appelle la vraie fonction (meme role que sous Linux). */
static unsigned __stdcall thread_trampoline(void *raw) {
    ThreadStart start = *(ThreadStart *)raw;
    free(raw);
    start.function(start.argument);
    return 0;
}

/* Demarre un thread qui executera function(argument). Rend 1 si ok. */
int pf_thread_start(PfThread *thread, PfThreadFunction function, void *argument) {
    ThreadStart *start = malloc(sizeof(*start));
    if (start == NULL) {
        return 0;
    }
    start->function = function;
    start->argument = argument;
    /* _beginthreadex = CreateThread, mais compatible avec fopen, malloc... */
    uintptr_t handle = _beginthreadex(NULL, 0, thread_trampoline, start, 0, NULL);
    if (handle == 0) {
        free(start);
        return 0;
    }
    *thread = (HANDLE)handle;
    return 1;
}

/* Attend qu'un thread ait fini, puis libere son HANDLE. */
void pf_thread_join(PfThread thread) {
    WaitForSingleObject(thread, INFINITE); /* attend la fin du thread */
    CloseHandle(thread);
}

/* ---------- Verrous ---------- */

void pf_mutex_init(PfMutex *mutex) { InitializeCriticalSection(mutex); }
void pf_mutex_lock(PfMutex *mutex) { EnterCriticalSection(mutex); }
void pf_mutex_unlock(PfMutex *mutex) { LeaveCriticalSection(mutex); }
void pf_mutex_destroy(PfMutex *mutex) { DeleteCriticalSection(mutex); }

/* ---------- Processus ---------- */

int pf_process_spawn_worker(PfProcess *process, PfWorkerFunction worker) {
    /* Windows ne sait pas copier un processus comme fork. On relance donc
     * notre propre executable avec l'option --worker : main() verra cette
     * option et appellera lui-meme la fonction de l'ouvrier. */
    (void)worker;

    SECURITY_ATTRIBUTES inherit = {sizeof(inherit), NULL, TRUE}; /* TRUE = heritable */
    HANDLE child_in_read, child_in_write, child_out_read, child_out_write;

    if (!CreatePipe(&child_in_read, &child_in_write, &inherit, 0)) {
        return 0;
    }
    if (!CreatePipe(&child_out_read, &child_out_write, &inherit, 0)) {
        CloseHandle(child_in_read);
        CloseHandle(child_in_write);
        return 0;
    }
    /* Les bouts gardes par le chef ne doivent pas etre transmis a l'enfant. */
    SetHandleInformation(child_in_write, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(child_out_read, HANDLE_FLAG_INHERIT, 0);

    /* Chemin de notre propre .exe, puis la ligne de commande "chemin" --worker */
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    wchar_t command[MAX_PATH + 16];
    wcscpy(command, L"\"");
    wcscat(command, exe);
    wcscat(command, L"\" --worker");

    STARTUPINFOW startup;
    ZeroMemory(&startup, sizeof(startup));
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;   /* on fournit nous-memes stdin/stdout */
    startup.hStdInput = child_in_read;        /* l'enfant lit ses ordres ici */
    startup.hStdOutput = child_out_write;     /* et ecrit ses resultats la */
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);

    PROCESS_INFORMATION info;
    BOOL ok = CreateProcessW(exe, command, NULL, NULL, TRUE, CREATE_NO_WINDOW,
                             NULL, NULL, &startup, &info);

    /* Les bouts de l'enfant appartiennent maintenant a l'enfant : on les ferme. */
    CloseHandle(child_in_read);
    CloseHandle(child_out_write);
    if (!ok) {
        CloseHandle(child_in_write);
        CloseHandle(child_out_read);
        return 0;
    }
    CloseHandle(info.hThread);
    process->handle = info.hProcess;

    /* On transforme les HANDLE Windows en FILE* pour utiliser fprintf/fgets. */
    int write_fd = _open_osfhandle((intptr_t)child_in_write, _O_WRONLY | _O_BINARY);
    int read_fd = _open_osfhandle((intptr_t)child_out_read, _O_RDONLY | _O_BINARY);
    process->to_child = write_fd >= 0 ? _fdopen(write_fd, "wb") : NULL;
    process->from_child = read_fd >= 0 ? _fdopen(read_fd, "rb") : NULL;
    return process->to_child != NULL && process->from_child != NULL;
}

/* Ferme les tuyaux du chef, attend la fin de l'ouvrier et rend son code de sortie. */
int pf_process_wait(PfProcess *process) {
    DWORD code = (DWORD)-1;
    if (process->to_child != NULL) {
        fclose(process->to_child);
        process->to_child = NULL;
    }
    if (process->from_child != NULL) {
        fclose(process->from_child);
        process->from_child = NULL;
    }
    WaitForSingleObject(process->handle, INFINITE);
    GetExitCodeProcess(process->handle, &code);
    CloseHandle(process->handle);
    return (int)code;
}

/* Ferme le tuyau d'ordres : l'ouvrier verra la fin de son entree. */
void pf_process_close_input(PfProcess *process) {
    if (process->to_child != NULL) {
        fclose(process->to_child);
        process->to_child = NULL;
    }
}


/* ---------- Fichiers et dossiers ---------- */

FILE *pf_open_for_reading(const char *path) {
    wchar_t *wide = utf8_to_wide(path);
    if (wide == NULL) {
        return NULL;
    }
    FILE *file = _wfopen(wide, L"rb");
    free(wide);
    return file;
}

/* Se place a l'octet `offset` du fichier (_fseeki64 accepte les fichiers > 2 Go). */
int pf_seek(FILE *file, int64_t offset) {
    return _fseeki64(file, offset, SEEK_SET) == 0;
}

/* Appelle callback(nom, est_un_dossier, taille, context) pour chaque element
 * du dossier (FindFirstFileW / FindNextFileW). Le parcours s'arrete si
 * callback rend 0. Rend 0 si le dossier ne s'ouvre pas. */
int pf_list_directory(const char *path, PfDirectoryCallback callback, void *context) {
    /* On cherche "dossier\*" = tout ce qui est dans le dossier. */
    size_t length = strlen(path);
    char *pattern = malloc(length + 3);
    if (pattern == NULL) {
        return 0;
    }
    memcpy(pattern, path, length);
    memcpy(pattern + length, "\\*", 3);
    wchar_t *wide_pattern = utf8_to_wide(pattern);
    free(pattern);
    if (wide_pattern == NULL) {
        return 0;
    }

    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW(wide_pattern, &found);
    free(wide_pattern);
    if (search == INVALID_HANDLE_VALUE) {
        return 0;
    }

    do {
        if (wcscmp(found.cFileName, L".") == 0 || wcscmp(found.cFileName, L"..") == 0) {
            continue;
        }
        if (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            continue; /* raccourcis et liens : ignores, comme sous Linux */
        }
        char *name = wide_to_utf8(found.cFileName);
        if (name == NULL) {
            continue;
        }
        int is_directory = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        int64_t size = ((int64_t)found.nFileSizeHigh << 32) | (int64_t)found.nFileSizeLow;
        int keep_going = callback(name, is_directory, is_directory ? 0 : size, context);
        free(name);
        if (!keep_going) {
            break;
        }
    } while (FindNextFileW(search, &found));

    FindClose(search);
    return 1;
}

/* ---------- Divers ---------- */

double pf_now_ms(void) {
    LARGE_INTEGER frequency, counter;
    QueryPerformanceFrequency(&frequency); /* nombre de "tics" par seconde */
    QueryPerformanceCounter(&counter);     /* nombre de "tics" depuis le demarrage */
    return (double)counter.QuadPart * 1000.0 / (double)frequency.QuadPart;
}

/* Mode binaire : sans lui, Windows changerait chaque "\n" en "\r\n". */
void pf_set_binary_mode(FILE *file) {
    /* Sans cela, Windows remplacerait chaque "\n" par "\r\n". */
    _setmode(_fileno(file), _O_BINARY);
}