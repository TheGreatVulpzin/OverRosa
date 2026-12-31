/* The keys of an input. See input_records.h. */
#include "input_records.h"

#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define FIELD(f) offsetof(InputRecord, f), sizeof(((InputRecord *)0)->f)
#define MARK "{input."

static int read_key(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    const int code = key_code_read(value);

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    *(int *)field = code;
    return code != KEY_CODE_NONE;
}

static const ModKey own[] = {
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The name that the player sees in Keybindings. With no key it is the name of the section"},
    {"key", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(key), .read = read_key, .expected = "a key such as H, Page Up or Mouse 4",
     .help = "The key at the start. The player can change it. With no key the player chooses one"},
    {"condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(condition), .read = condition_read_key, .expected = "a condition such as driver or on_foot", .flags = MOD_KEY_SERVER,
     .help = "When the key works"},
    {"press_action", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(press_action), .target = MOD_TARGET_ACTION, .flags = MOD_KEY_SERVER,
     .help = "The action when the key goes down. Self is the vehicle of the player, or the item in the hand on foot"},
    {"release_action", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(release_action), .target = MOD_TARGET_ACTION, .flags = MOD_KEY_SERVER,
     .help = "The action when the key goes up. Self is the one of the press"},
    {"press_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(press_effect), .target = MOD_TARGET_EFFECT, .flags = MOD_KEY_SERVER, .help = "The effect when the key goes down"},
    {"release_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(release_effect), .target = MOD_TARGET_EFFECT, .flags = MOD_KEY_SERVER, .help = "The effect when the key goes up"},
};

static const ModKeyGroup groups[] = {MOD_OWN(own)};

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    InputRecord *r = data;

    (void)seen;
    (void)why;
    (void)why_size;
    if (r->title[0] == 0)
        snprintf(r->title, sizeof r->title, "%.*s", MOD_TITLE_SIZE - 1, r->name);
    return 1;
}

const ModType mod_type_input = {
    .name = "input", .record_size = sizeof(InputRecord), .max_sections = INPUT_MAX, .max_records = INPUT_MAX, .first_number = 0,
    .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish, .help = "A key of the mod. The player can change it in Keybindings",
};

int input_catalog_build(InputCatalog *catalog, const char *text, size_t length)
{
    ModTable table = {0};

    table.type = &mod_type_input;
    table.entries = catalog->entries;
    table.grows = 1;
    table.room = catalog->room;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(InputEntry, record);
    table.count = catalog->count;
    table.issues = catalog->issues;
    mod_table_read(&table, text, length);
    catalog->entries = table.entries;
    catalog->room = table.room;
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

const InputEntry *input_catalog_entry(const InputCatalog *catalog, int number)
{
    return number >= 0 && number < catalog->count && catalog->entries[number].mod[0] != 0 ? &catalog->entries[number] : NULL;
}

/* ---- the marks in a text ---- */

/* The next mark. "start" gets its place and "at" the place after it. */
static int find_mark(const char **at, const char **start, char *name, size_t size)
{
    const char *found = *at;

    while ((found = strstr(found, MARK)) != NULL) {
        const char *from = found + sizeof MARK - 1, *end = strchr(from, '}');

        if (end == NULL)
            return 0;
        if (end > from && (size_t)(end - from) < size) {
            memcpy(name, from, (size_t)(end - from));
            name[end - from] = 0;
            *start = found;
            *at = end + 1;
            return 1;
        }
        found = from;
    }
    return 0;
}

int input_mark_next(const char **at, char *name, size_t size)
{
    const char *start;

    return find_mark(at, &start, name, size);
}

/* Add a part of a text. Return 0 when it does not fit, and then "out" has what fits. */
static int put(char *out, size_t size, size_t *used, const char *text, size_t length)
{
    const size_t room = size - *used - 1, part = length < room ? length : room;

    memcpy(out + *used, text, part);
    *used += part;
    out[*used] = 0;
    return part == length;
}

int input_marks_add_mod(const char *text, const char *mod, char *out, size_t size)
{
    const char *at = text, *from = text, *start;
    char name[MOD_REF_SIZE], full[MOD_REF_SIZE * 2];
    size_t used = 0;
    int fits = 1;

    out[0] = 0;
    while (find_mark(&at, &start, name, sizeof name)) {
        const int length = snprintf(full, sizeof full, MARK "%s%s%s}", strchr(name, ':') != NULL ? "" : mod, strchr(name, ':') != NULL ? "" : ":", name);

        fits &= put(out, size, &used, from, (size_t)(start - from)) && put(out, size, &used, full, (size_t)length);
        from = at;
    }
    return put(out, size, &used, from, strlen(from)) && fits;
}

void input_marks_fill(char *out, size_t size, const char *text, InputKeyName key_name, void *user)
{
    const char *at = text, *from = text, *start;
    char name[MOD_REF_SIZE];
    size_t used = 0;

    out[0] = 0;
    while (find_mark(&at, &start, name, sizeof name)) {
        const char *key = key_name(user, name);

        put(out, size, &used, from, (size_t)(start - from));
        put(out, size, &used, key, strlen(key));
        from = at;
    }
    put(out, size, &used, from, strlen(from));
}
