/* The manifest of a mod (mod.ini): lines of key=value. */
#include "mod_manifest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_keys.h"

/* Cut the spaces at both ends of a text in place. Return the start. */
static char *trim(char *text)
{
    char *end;

    while (*text == ' ' || *text == '\t')
        text++;
    end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n'))
        end--;
    *end = 0;
    return text;
}

/* Copy a value into a field. Return 0 when it does not fit. */
static int copy(char *field, size_t size, const char *value)
{
    if (strlen(value) >= size)
        return 0;
    strcpy(field, value);
    return 1;
}

static void wrong_value(ModManifest *out, const char *key, const char *value, const char *expected)
{
    if (out->wrong[0] == 0)
        message_value(out->wrong, sizeof out->wrong, key, value, expected);
}

int mod_manifest_parse(char *text, ModManifest *out)
{
    char expected_format[16];
    char *line, *next;

    memset(out, 0, sizeof *out);
    snprintf(expected_format, sizeof expected_format, "%d", MOD_FORMAT);
    for (line = text; line != NULL; line = next) {
        char *equals, *key, *value;

        next = strchr(line, '\n');
        if (next != NULL)
            *next++ = 0;
        key = trim(line);
        if (*key == '[')
            break;
        if (*key == 0 || *key == '#' || *key == ';')
            continue;
        equals = strchr(key, '=');
        if (equals == NULL)
            continue;
        *equals = 0;
        value = trim(equals + 1);
        key = trim(key);
        if (strcmp(key, "id") == 0) {
            if (!copy(out->id, sizeof out->id, value))
                return 0;
        } else if (strcmp(key, "name") == 0) {
            if (!copy(out->name, sizeof out->name, value))
                return 0;
        } else if (strcmp(key, "version") == 0) {
            if (!copy(out->version, sizeof out->version, value))
                return 0;
        } else if (strcmp(key, "format") == 0) {
            char *end;
            long number = strtol(value, &end, 10);

            if (*value != 0 && *end == 0 && number >= 1 && number <= 1000)
                out->format = (int)number;
            else
                wrong_value(out, key, value, expected_format);
        } else if (strcmp(key, "required") == 0) {
            const int yes = mod_yes_no(value);

            if (yes < 0)
                wrong_value(out, key, value, MESSAGE_EXPECT_YES_NO);
            out->has_required = 1;
            out->required = yes == 1;
        } else if (strcmp(key, MOD_LIBRARY_KEY) == 0) {
            out->library = mod_yes_no(value) == 1;
        } else if (strcmp(key, "requires") == 0) {
            if (!copy(out->requires, sizeof out->requires, value))
                return 0;
        } else if (strcmp(key, "optional") == 0) {
            if (!copy(out->optional, sizeof out->optional, value))
                return 0;
        }
    }
    return 1;
}

const char *mod_manifest_problem(const ModManifest *manifest, const char *folder, char *why, size_t why_size, int *newer)
{
    if (newer != NULL)
        *newer = manifest->format > MOD_FORMAT;
    if (manifest->wrong[0] != 0 && manifest->format <= MOD_FORMAT) {
        snprintf(why, why_size, "%s", manifest->wrong);
    } else if (manifest->id[0] == 0 || manifest->name[0] == 0 || manifest->version[0] == 0 || manifest->format == 0) {
        message_name(why, why_size, "missing key",
                     manifest->id[0] == 0 ? "id" : manifest->name[0] == 0 ? "name" : manifest->version[0] == 0 ? "version" : "format", NULL);
    } else if (mod_name_equal(manifest->id, MOD_GAME)) {
        snprintf(why, why_size, "id: \"%s\" is reserved for the game", MOD_GAME);
    } else if (strcmp(manifest->id, folder) != 0) {
        char expected[MESSAGE_NAME_SIZE];

        snprintf(expected, sizeof expected, "the folder name \"%s\"", folder);
        message_value(why, why_size, "id", manifest->id, expected);
    } else if (manifest->format > MOD_FORMAT) {
        snprintf(why, why_size, "format: requires a newer version of OverRosa");
    } else if (manifest->format < MOD_FORMAT) {
        snprintf(why, why_size, "format: invalid value \"%d\", expected %d", manifest->format, MOD_FORMAT);
    } else {
        return NULL;
    }
    return why;
}
