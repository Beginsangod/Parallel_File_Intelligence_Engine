#ifndef SEARCH_H
#define SEARCH_H
#define ENGINE_TODO_SEARCH 1

typedef void (*MatchCallback) (const char* file, int line, const char* content, void* user);

/* Retourne le nombre de correspondances, ou -1 si le fichier est illisible. */
int search_file(const char *path, const char *keyword, int case_sensitive, MatchCallback cb, void *user);

#endif
