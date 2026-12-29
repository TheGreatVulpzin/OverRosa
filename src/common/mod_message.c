/* The texts of the issues about the files of a mod. See mod_message.h. */
#include "mod_message.h"

#include <stdio.h>
#include <string.h>

/* A name that needs more changes than this is another name. */
#define MATCH_CHANGES_MAX 3

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

const char *message_shown(char out[MESSAGE_SHOWN_SIZE], const char *text)
{
    size_t i;

    for (i = 0; text[i] != 0 && i < MESSAGE_SHOWN_SIZE - 1; i++)
        out[i] = text[i] >= 32 && text[i] <= 126 ? text[i] : '?';
    out[i] = 0;
    if (text[i] != 0)
        memcpy(out + MESSAGE_SHOWN_SIZE - 4, "...", 4);
    return out;
}

/* The number of letters to add, drop, change or swap with the next one, to turn "a" into "b". */
static int changes(const char *a, size_t a_length, const char *b, size_t b_length)
{
    unsigned char rows[3][MESSAGE_NAME_SIZE + 1];
    unsigned char *before = rows[0], *last = rows[1], *now = rows[2];
    size_t i, k;

    for (k = 0; k <= b_length; k++)
        last[k] = (unsigned char)k;
    for (i = 1; i <= a_length; i++) {
        unsigned char *free_row = before;

        now[0] = (unsigned char)i;
        for (k = 1; k <= b_length; k++) {
            const int same = lower((unsigned char)a[i - 1]) == lower((unsigned char)b[k - 1]);
            int best = last[k - 1] + (same ? 0 : 1);

            if (last[k] + 1 < best)
                best = last[k] + 1;
            if (now[k - 1] + 1 < best)
                best = now[k - 1] + 1;
            if (i > 1 && k > 1 && lower((unsigned char)a[i - 1]) == lower((unsigned char)b[k - 2]) &&
                lower((unsigned char)a[i - 2]) == lower((unsigned char)b[k - 1]) && before[k - 2] + 1 < best)
                best = before[k - 2] + 1;
            now[k] = (unsigned char)best;
        }
        before = last;
        last = now;
        now = free_row;
    }
    return last[b_length];
}

void message_match_start(MessageMatch *match, const char *name)
{
    match->name = name;
    match->distance = MATCH_CHANGES_MAX + 1;
    match->best[0] = 0;
}

void message_match_add(MessageMatch *match, const char *candidate)
{
    const size_t a = strlen(match->name), b = strlen(candidate);
    const size_t longer = a > b ? a : b;
    /* One change for each three letters. A short name has many near names that mean another thing. */
    const int limit = longer / 3 < MATCH_CHANGES_MAX ? (int)(longer / 3) : MATCH_CHANGES_MAX;
    int distance;

    if (longer >= MESSAGE_NAME_SIZE || (a > b ? a - b : b - a) > MATCH_CHANGES_MAX)
        return;
    distance = changes(match->name, a, candidate, b);
    if (distance > limit || distance >= match->distance)
        return;
    match->distance = distance;
    strcpy(match->best, candidate);
}

void message_value(char *out, size_t size, const char *key, const char *value, const char *expected)
{
    char shown_key[MESSAGE_SHOWN_SIZE], shown[MESSAGE_SHOWN_SIZE];

    snprintf(out, size, "%s: invalid value \"%s\", expected %s", message_shown(shown_key, key), message_shown(shown, value), expected);
}

void message_invalid(char *out, size_t size, const char *what, const char *text, const char *expected)
{
    char shown[MESSAGE_SHOWN_SIZE];

    snprintf(out, size, "invalid %s \"%s\", expected %s", what, message_shown(shown, text), expected);
}

/* The words of a match, or an empty text. */
static void suggestion(char out[MESSAGE_SHOWN_SIZE + 24], const MessageMatch *match)
{
    char shown[MESSAGE_SHOWN_SIZE];

    out[0] = 0;
    if (match != NULL && match->best[0] != 0)
        snprintf(out, MESSAGE_SHOWN_SIZE + 24, ", did you mean \"%s\"?", message_shown(shown, match->best));
}

void message_name(char *out, size_t size, const char *what, const char *name, const MessageMatch *match)
{
    char shown[MESSAGE_SHOWN_SIZE], hint[MESSAGE_SHOWN_SIZE + 24];

    suggestion(hint, match);
    snprintf(out, size, "%s \"%s\"%s", what, message_shown(shown, name), hint);
}

void message_not_found(char *out, size_t size, const char *kind, const char *name, const MessageMatch *match, const char *expected)
{
    char shown[MESSAGE_SHOWN_SIZE], hint[MESSAGE_SHOWN_SIZE + 24];
    const int known = expected != NULL;

    suggestion(hint, match);
    snprintf(out, size, "%s \"%s\" not found%s%s", kind, message_shown(shown, name), hint[0] != 0 ? hint : known ? ", expected " : "",
             hint[0] == 0 && known ? expected : "");
}

void message_range(char *out, size_t size, double min, double max, int whole)
{
    if (whole && min == 0.0 && max == 1.0)
        snprintf(out, size, "0 or 1");
    else
        snprintf(out, size, "a %snumber from %.10g to %.10g", whole ? "whole " : "", min, max);
}

void message_vec3(char *out, size_t size, double min, double max)
{
    snprintf(out, size, "three numbers x, y, z from %.10g to %.10g", min, max);
}

void message_text(char *out, size_t size, int most)
{
    snprintf(out, size, "1 to %d printable ASCII characters", most);
}

void message_list(char *out, size_t size, const char *const *names, int count)
{
    size_t used = 0;
    int i;

    if (size == 0)
        return;
    out[0] = 0;
    for (i = 0; i < count && used < size; i++) {
        const int n = snprintf(out + used, size - used, "%s%s", i == 0 ? "" : i == count - 1 ? " or " : ", ", names[i]);

        if (n < 0)
            return;
        used += (size_t)n;
    }
}

void message_line(char *out, size_t size, int line, const char *section, const char *text)
{
    char at[16] = "";

    if (line > 0)
        snprintf(at, sizeof at, ":%d: ", line);
    snprintf(out, size, "%s%s%s%s%s", at, section[0] != 0 ? "[" : "", section, section[0] != 0 ? "] " : "", text);
}

void message_file(char *out, size_t size, const char *mod, const char *file, const char *text)
{
    snprintf(out, size, "%s%s%s%s%s", mod, mod[0] != 0 ? ": " : "", file, file[0] != 0 && text[0] != ':' ? ": " : "", text);
}

void message_fill(char *out, size_t size, const char *text, const MessageMark *marks, int count)
{
    size_t used = 0;
    int i;

    while (*text != 0 && used + 1 < size) {
        for (i = 0; i < count && strncmp(text, marks[i].mark, strlen(marks[i].mark)) != 0; i++)
            ;
        if (i == count) {
            out[used++] = *text++;
            continue;
        }
        text += strlen(marks[i].mark);
        snprintf(out + used, size - used, "%s", marks[i].value);
        used += strlen(out + used);
    }
    out[used] = 0;
}
