/* The values of the owner of a server for the options of the mods. See mod_options.h. */
#include "mod_options.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_lines.h"
#include "mod_message.h"

/* ---- the file ---- */

static int tell_line(ModOptionFile *out, int line, const char *section, const char *text)
{
    char at[MOD_TABLE_ISSUE_SIZE], full[MOD_TABLE_ISSUE_SIZE], shown[MESSAGE_SHOWN_SIZE];

    message_line(at, sizeof at, line, message_shown(shown, section), text);
    message_file(full, sizeof full, "", MOD_OPTIONS_FILE, at);
    return mod_texts_add(&out->problems, full);
}

/* Copy a text to the memory of the list. */
static const char *keep(char **at, const char *text)
{
    char *start = *at;

    strcpy(start, text);
    *at += strlen(text) + 1;
    return start;
}

int mod_options_read(const char *text, size_t length, ModOptionFile *out)
{
    ModLines lines = {0};
    ModLine line;
    const char *mod = NULL;
    char *at, why[MESSAGE_SIZE];
    int room = 0, good = 1, full = 0;

    memset(out, 0, sizeof *out);
    /* The brackets, the "=" and the end of a line give the room for the end of each text. The last line can have no end. */
    out->memory = at = malloc(length + 2);
    if (at == NULL)
        return 0;
    lines.text = text;
    lines.length = length;
    while (good && !full && mod_line_next(&lines, &line)) {
        size_t n = strlen(line.text);
        char *value;

        if (mod_line_is_header(&line)) {
            mod = NULL;
            if (line.problem || n < 3 || line.text[n - 1] != ']') {
                message_invalid(why, sizeof why, "section header", line.text, "[<id of the mod>]");
                good = tell_line(out, line.number, "", why);
                continue;
            }
            line.text[n - 1] = 0;
            mod = keep(&at, line.text + 1);
            continue;
        }
        if (line.problem) {
            good = tell_line(out, line.number, mod != NULL ? mod : "", line.problem == 1 ? "line too long" : "line with a null byte");
            continue;
        }
        if (mod_line_is_comment(line.text))
            continue;
        value = mod_line_split(line.text);
        if (value == NULL || line.text[0] == 0) {
            message_invalid(why, sizeof why, "line", line.text, "<option>=<value>");
            good = tell_line(out, line.number, mod != NULL ? mod : "", why);
            continue;
        }
        if (mod == NULL) {
            good = tell_line(out, line.number, "", "option with no section, expected [<id of the mod>] before it");
            continue;
        }
        if (out->count == MOD_OPTION_VALUES_MAX) {
            snprintf(why, sizeof why, "too many values (max %d), ignored the rest", MOD_OPTION_VALUES_MAX);
            good = tell_line(out, line.number, mod, why);
            full = 1;
            continue;
        }
        if (out->count == room) {
            ModOptionValue *grown;

            room = room == 0 ? 32 : room * 2;
            grown = realloc(out->values, (size_t)room * sizeof *grown);
            if (grown == NULL) {
                good = 0;
                continue;
            }
            out->values = grown;
        }
        out->values[out->count].mod = mod;
        out->values[out->count].option = keep(&at, line.text);
        out->values[out->count].value = keep(&at, value);
        out->count++;
    }
    if (!good)
        mod_options_free(out);
    return good;
}

void mod_options_free(ModOptionFile *file)
{
    free(file->values);
    free(file->problems.items);
    free(file->memory);
    memset(file, 0, sizeof *file);
}

/* ---- the options of a mod ---- */

static void tell_unknown(const ModPackage *package, const char *name, ModOptionTell tell, void *user)
{
    char why[MESSAGE_SIZE];
    MessageMatch match;
    int i;

    message_match_start(&match, name);
    for (i = 0; i < package->option_count; i++)
        message_match_add(&match, package->options[i].name);
    message_name(why, sizeof why, "unknown option", name, &match);
    tell(user, why);
}

void mod_options_apply(ModPackage *package, const ModOptionValue *values, int count, ModOptionTell tell, void *user)
{
    unsigned char seen[MOD_OPTIONS_MAX] = {0};
    int v, i;

    for (v = 0; v < count; v++) {
        char label[MOD_OPTION_NAME_SIZE + 16], why[MESSAGE_SIZE], text[MESSAGE_SIZE + MOD_OPTION_VALUE_SIZE + 16];
        ModOption *option;

        if (values[v].mod == NULL || values[v].option == NULL || values[v].value == NULL || !mod_name_equal(values[v].mod, package->id))
            continue;
        for (i = 0; i < package->option_count && strcmp(package->options[i].name, values[v].option) != 0; i++)
            ;
        if (i == package->option_count) {
            if (tell != NULL)
                tell_unknown(package, values[v].option, tell, user);
            continue;
        }
        option = &package->options[i];
        snprintf(label, sizeof label, "option %s", option->name);
        if (option->player) {
            snprintf(text, sizeof text, "%s: each player sets it (side=player), ignored", label);
            if (tell != NULL)
                tell(user, text);
            continue;
        }
        if (seen[i] && tell != NULL) {
            snprintf(text, sizeof text, "%s: more than one value, using the last one", label);
            tell(user, text);
        }
        seen[i] = 1;
        if (!mod_option_set(option, label, values[v].value, why, sizeof why) && tell != NULL) {
            snprintf(text, sizeof text, "%s, using \"%s\"", why, option->value);
            tell(user, text);
        }
    }
}
