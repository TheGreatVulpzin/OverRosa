/* The lines of an ini file of a mod. See mod_lines.h. */
#include "mod_lines.h"

#include <string.h>

int mod_line_next(ModLines *lines, ModLine *line)
{
    const char *start = lines->text + lines->pos, *text = start;
    size_t left = lines->length - lines->pos, n = 0;

    if (left == 0)
        return 0;
    while (n < left && start[n] != '\n')
        n++;
    line->raw = start;
    line->raw_length = n < left ? n + 1 : n;
    line->number = ++lines->number;
    line->problem = n > MOD_LINE_MAX ? 1 : memchr(start, 0, n) != NULL ? 2 : 0;
    lines->pos += line->raw_length;
    while (n > 0 && (*text == ' ' || *text == '\t')) {
        text++;
        n--;
    }
    while (n > 0 && (text[n - 1] == ' ' || text[n - 1] == '\t' || text[n - 1] == '\r'))
        n--;
    if (line->problem)
        n = 0;
    memcpy(line->text, text, n);
    line->text[n] = 0;
    return 1;
}

int mod_line_is_header(const ModLine *line)
{
    size_t i = 0;

    while (i < line->raw_length && (line->raw[i] == ' ' || line->raw[i] == '\t'))
        i++;
    return i < line->raw_length && line->raw[i] == '[';
}

char *mod_line_split(char *text)
{
    char *equals = strchr(text, '='), *end, *value;

    if (equals == NULL)
        return NULL;
    for (end = equals; end > text && (end[-1] == ' ' || end[-1] == '\t'); end--)
        ;
    *end = 0;
    for (value = equals + 1; *value == ' ' || *value == '\t'; value++)
        ;
    return value;
}

int mod_line_is_comment(const char *text)
{
    return *text == 0 || *text == ';' || *text == '#';
}
