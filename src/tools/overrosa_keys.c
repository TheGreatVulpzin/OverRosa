/* Print the keys that a mod can write, as the page docs/mod-keys-built.md. The text comes from the table of the readers (mod_keys.h), so the page
 * always says what this build reads.
 *
 *   overrosa_keys          print the page
 *   overrosa_keys <file>   compare the page with a file. The exit code is 1 when they differ
 */
#include <stdio.h>
#include <string.h>

#include "mod_keys.h"

#define PAGE_SIZE (256 * 1024)

static char page[PAGE_SIZE];
static size_t used;

static void put(const char *text)
{
    const size_t length = strlen(text);

    if (used + length + 1 > sizeof page)
        return;
    memcpy(page + used, text, length + 1);
    used += length;
}

/* A text in a cell of a table. "|" ends a cell, and "<" starts a tag. */
static void put_cell(const char *text)
{
    char one[2] = {0};

    for (; *text != 0; text++) {
        one[0] = *text;
        put(*text == '|' ? "\\|" : *text == '<' ? "&lt;" : one);
    }
}

static void put_key(const ModType *type, const ModKey *key)
{
    char value[MESSAGE_SIZE];

    mod_key_expected(key, value, sizeof value);
    put("| `");
    put(key->name);
    put("` | ");
    put_cell(value);
    if ((key->flags & MOD_KEY_PLAY) != 0)
        put(" (open)");
    put(" | ");
    put((key->flags & MOD_KEY_NEEDED) != 0 ? "needed" : key->standard != NULL ? key->standard : "");
    put(" | ");
    put(type->server_only || (key->flags & MOD_KEY_SERVER) != 0 ? "server" : "both");
    put(" | ");
    put_cell(key->help);
    put(" |\n");
}

static void put_names(ModTarget target)
{
    const int count = mod_game_count(target);
    int i;

    if (count == 0)
        return;
    put("\n- ");
    put(mod_target_name(target));
    put(": ");
    for (i = 0; i < count; i++) {
        put(i > 0 ? ", `" MOD_GAME_PREFIX : "`" MOD_GAME_PREFIX);
        put(mod_game_name(target, i));
        put("`");
    }
}

static void make_page(void)
{
    int t, k;

    put("# The keys that this build reads\n\n"
        "`overrosa_keys` makes this page from the table of the readers. Do not edit it by hand. [mod-keys.md](mod-keys.md) has the keys that are "
        "planned too.\n\n"
        "A key with the side \"server\" does not go to a client. A key with no standard value is empty or 0 when a section does not have it. A mod with "
        "`unsafe_limits=true` can go past a limit with the mark \"open\".\n");
    for (t = 0; t < mod_type_count(); t++) {
        const ModType *type = mod_type_at(t);

        put("\n## type=");
        put(type->name);
        put("\n\n");
        put(type->help);
        put(".\n\n| Key | Value | Standard | Side | What it does |\n| --- | --- | --- | --- | --- |\n");
        for (k = 0; k < mod_key_count(type); k++)
            put_key(type, mod_key_at(type, k, NULL));
    }
    put("\n## The names of the game\n");
    for (t = MOD_TARGET_NONE + 1; t < MOD_TARGET_COUNT; t++)
        put_names((ModTarget)t);
    put("\n");
}

/* Compare with no regard to the end of a line, because git can change it. */
static int same_as_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    size_t at = 0;
    int c;

    if (f == NULL)
        return 0;
    while ((c = fgetc(f)) != EOF) {
        if (c == '\r')
            continue;
        if (at >= used || page[at] != (char)c)
            break;
        at++;
    }
    fclose(f);
    return c == EOF && at == used;
}

int main(int argc, char **argv)
{
    make_page();
    if (argc < 2) {
        fwrite(page, 1, used, stdout);
        return 0;
    }
    if (same_as_file(argv[1]))
        return 0;
    fprintf(stderr, "%s is old. Run: overrosa_keys > %s\n", argv[1], argv[1]);
    return 1;
}
