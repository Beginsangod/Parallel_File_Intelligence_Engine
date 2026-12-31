#include <search.h>
#include <platform.h>

#include <ctype.h>

#define BUFFER_SIZE 4096

/* Cherche `word` n'importe ou dans `line` (longueur lenghtLine).
 * Pour chaque position i de la ligne, on avance caractere par caractere
 * tant que la ligne et le mot sont identiques ; si on arrive au bout du mot
 * ('\0'), le mot est present. Avec case_sensitive = 0, on compare en
 * minuscules (tolower), donc "Error" trouve "ERROR".
 * Rend 1 si le mot est trouve, 0 sinon. */
int comparaison(char* line,const char* word, int case_sensitive, int lenghtLine) {
    int j = 0;
    int n = 0;
    for (int i = 0; i < lenghtLine; i++)
    {
        n = i;

        if (case_sensitive == 0)
        {
            while (tolower((unsigned char)line[n]) == tolower((unsigned char)word[j]))
            {
                j++;
                n++;
                if (word[j] == '\0')
                {
                    return 1;
                }
            }
            j = 0;
        } else
        {
            while (line[n] == word[j])
            {
                j++;
                n++;
                if (word[j] == '\0')
                {
                    return 1;
                }
            }
            j = 0;
        }
    }
    return 0;
}

/* Lit le fichier `path` par blocs de BUFFER_SIZE octets, reconstruit les
 * lignes une par une, et appelle cb(path, numero, ligne, user) pour chaque
 * ligne qui contient `keyword`.
 * - Les "\r" sont ignores (fichiers Windows en "\r\n").
 * - Limite : une ligne est coupee a 1023 caracteres ; un mot place plus loin
 *   n'est pas vu.
 * - La derniere ligne, si elle ne finit pas par "\n", est traitee apres la boucle.
 * Rend le nombre de lignes trouvees, ou -1 si le fichier ne s'ouvre pas. */
int search_file(const char *path, const char *keyword, int case_sensitive, MatchCallback cb, void *user) {
    FILE *fd = pf_open_for_reading(path);

    if(fd == NULL){
        return -1;
    }
    /* buffer : le bloc lu ; line : la ligne en cours de construction. */
    char buffer[BUFFER_SIZE];
    char line[1024];

    int position = 0;  
    ssize_t otect_read;
    int number = 0, matches = 0;

    while ((otect_read = fread(buffer, sizeof(char), BUFFER_SIZE, fd)) > 0 )
    {
        for (ssize_t i = 0; i < otect_read; i++)
        {
            if (buffer[i] == '\r')
            {
                continue;
            } else if (buffer[i] == '\n')
            {
                number++;
                line[position] = '\0';
               if ((comparaison(line , keyword, case_sensitive, position)))
               {    
                    cb(path, number, line, user);
                    matches++;
               }
               position = 0;
            } else if (position < 1023){
                line[position++] = buffer[i];
            }
        }
    }
    if (position > 0) {
        number++;
        line[position] = '\0';
        if (comparaison(line , keyword, case_sensitive, position))
        {    
            cb(path, number, line, user);
            matches++;
        }
    }
    fclose(fd);
    return matches;
}