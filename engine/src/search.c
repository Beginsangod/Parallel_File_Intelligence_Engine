#include <search.h>
#include <platform.h>

#include <ctype.h>

#define BUFFER_SIZE 4096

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

int search_file(const char *path, const char *keyword, int case_sensitive, MatchCallback cb, void *user) {
    FILE *fd = pf_open_for_reading(path);

    if(fd == NULL){
        return -1;
    }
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