/* The lines of an ini file of a mod: mod.ini and content/<file>.ini. Every reader of these files goes through this code, so a line means the
 * same for all of them. The code has no dependency on the game. */
#ifndef SR_MOD_LINES_H
#define SR_MOD_LINES_H

#include <stddef.h>

#include "mod_keys.h"

typedef struct ModLine {
    const char *raw; /* the whole line, with its end */
    size_t raw_length;
    int number;
    int problem; /* 1: too long, 2: a null byte. The text is then empty */
    char text[MOD_LINE_MAX + 2]; /* with no space at both ends */
} ModLine;

/* The place in a file. Set "text" and "length", and leave the rest 0. */
typedef struct ModLines {
    const char *text;
    size_t length, pos;
    int number;
} ModLines;

/* Take the next line. Return 0 at the end. */
int mod_line_next(ModLines *lines, ModLine *line);

/* Say if a line starts a section. A bad line does too when its first byte says so. Without this rule its keys would go to the section before it. */
int mod_line_is_header(const ModLine *line);

/* Split "key=value" in place. Return the value, or NULL for a line with no "=". */
char *mod_line_split(char *text);

int mod_line_is_comment(const char *text);

#endif /* SR_MOD_LINES_H */
