/* The names in the records of the mods that lead to nothing. See host_refs.h. */
#include "host_refs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "entity_look.h"
#include "host_sources.h"
#include "mod_message.h"

#ifdef _WIN32
#define host_stricmp _stricmp
#else
#include <strings.h>
#define host_stricmp strcasecmp
#endif

#define TYPES_MAX 16

/* The records of every type. A new type needs no code here: the rows of its keys say which names it has. */
typedef struct Check {
    HostCatalog *catalog;
    ModTable tables[TYPES_MAX]; /* in the order of mod_type_at */
    /* The section that the check reads now. */
    const char *mod, *section;
} Check;

static void warn(HostCatalog *catalog, const char *text)
{
    if (catalog->warning_count < HOST_MAX_WARNINGS)
        snprintf(catalog->warnings[catalog->warning_count++], HOST_ISSUE_SIZE, "%s", text);
}

/* The warning of a name that leads to nothing: the closest name when one is near, or else what the check expects. */
static void missing(const Check *check, const char *key, const char *kind, const char *name, const MessageMatch *match, const char *expected)
{
    char problem[MESSAGE_SIZE], text[HOST_ISSUE_SIZE];

    message_not_found(problem, sizeof problem, kind, name, match, expected);
    snprintf(text, sizeof text, "%s: [%s] %s: %s", check->mod, check->section, key, problem);
    warn(check->catalog, text);
}

/* The path without the folder and one of the extensions, or 0 when the path is another kind of file. */
static int file_name(char out[OFFER_PATH_SIZE], const char *path, const char *folder, const char *const *extensions, int count)
{
    const size_t skip = strlen(folder), length = strlen(path);
    int e;

    if (length <= skip + 1 || length >= OFFER_PATH_SIZE || path[skip] != '/')
        return 0;
    memcpy(out, path, skip);
    out[skip] = 0;
    if (host_stricmp(out, folder) != 0)
        return 0;
    for (e = 0; e < count; e++) {
        const size_t end = strlen(extensions[e]);

        if (length > skip + 1 + end && host_stricmp(path + length - end, extensions[e]) == 0) {
            memcpy(out, path + skip + 1, length - skip - 1 - end);
            out[length - skip - 1 - end] = 0;
            return 1;
        }
    }
    return 0;
}

/* Look for the file <folder>/<name> with one of the extensions in the mod of the section. */
static void check_file(const Check *check, const char *key, const char *kind, const char *name, const char *const *extensions, int count)
{
    char owner[MOD_REF_SIZE], plain[MOD_REF_SIZE], path[OFFER_PATH_SIZE], expected[OFFER_PATH_SIZE + 16], wanted[OFFER_PATH_SIZE], file[OFFER_PATH_SIZE];
    MessageMatch match;
    int m, f, used;

    if (name[0] == 0 || !mod_ref_split(name, check->mod, owner, plain, sizeof owner))
        return;
    name = plain;
    /* A name with the extension is a common mistake. The match looks at the name without it. */
    snprintf(path, sizeof path, "%s/%s", kind, name);
    if (!file_name(wanted, path, kind, extensions, count))
        snprintf(wanted, sizeof wanted, "%s", name);
    message_match_start(&match, wanted);
    for (m = 0; m < check->catalog->mod_count; m++) {
        const HostMod *mod = &check->catalog->mods[m];

        if (host_stricmp(mod->id, owner) != 0)
            continue;
        for (f = 0; f < mod->file_count; f++) {
            if (!file_name(file, mod->files[f].path, kind, extensions, count))
                continue;
            if (host_stricmp(file, name) == 0)
                return;
            message_match_add(&match, file);
        }
    }
    used = snprintf(expected, sizeof expected, "%s/%s%s", kind, wanted, extensions[0]);
    if (count > 1 && used > 0 && (size_t)used < sizeof expected)
        snprintf(expected + used, sizeof expected - (size_t)used, " or %s", extensions[1]);
    missing(check, key, kind, name, &match, expected);
}

static void check_registry_file(const Check *check, const ModKey *key, const char *name)
{
    static const char *const models[] = {".csm"}, *const textures[] = {".png", ".dds"}, *const sounds[] = {".wav"};
    const char *folder = mod_target_name(key->target);

    if ((key->flags & MOD_KEY_GAME) != 0 && strncmp(name, MOD_GAME_PREFIX, strlen(MOD_GAME_PREFIX)) == 0)
        return;
    if (key->target == MOD_TARGET_MODEL)
        check_file(check, key->name, folder, name, models, 1);
    else if (key->target == MOD_TARGET_TEXTURE)
        check_file(check, key->name, folder, name, textures, 2);
    else if (key->target == MOD_TARGET_SOUND)
        check_file(check, key->name, folder, name, sounds, 1);
}

/* The records that a kind of thing has, or NULL for a kind that no record makes. */
static const ModTable *table_of(const Check *check, ModTarget target)
{
    int t;

    for (t = 0; t < mod_type_count() && t < TYPES_MAX; t++)
        if (strcmp(mod_type_at(t)->name, mod_target_name(target)) == 0)
            return &check->tables[t];
    return NULL;
}

/* The name of a thing. The closest name comes from the same mod and, for a name with no prefix, from the game too. */
static void check_name(const Check *check, const char *key, ModTarget target, const char *ref)
{
    const ModTable *table = table_of(check, target);
    const char *kind = mod_target_name(target);
    const int prefixed = strchr(ref, ':') != NULL;
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE], full[MESSAGE_NAME_SIZE * 2];
    MessageMatch match;
    int i, base;

    if (ref[0] == 0 || mod_name_equal(ref, MOD_NONE) || !mod_ref_split(ref, check->mod, mod, name, sizeof mod))
        return;
    base = mod_name_equal(mod, MOD_GAME);
    if (base ? mod_game_find(target, name) >= 0 : table == NULL || mod_table_find(table, mod, name) >= 0)
        return;
    message_match_start(&match, name);
    for (i = 0; !base && i < table->count; i++) {
        const char *entry = (const char *)table->entries + (size_t)i * table->entry_size;

        if (mod_name_equal(entry, mod))
            message_match_add(&match, entry + table->record_at);
    }
    if (match.best[0] == 0 && (base || !prefixed)) {
        base = 1;
        for (i = 0; i < mod_game_count(target); i++)
            message_match_add(&match, mod_game_name(target, i));
    }
    if (match.best[0] != 0 && (base || prefixed)) {
        snprintf(full, sizeof full, "%s:%s", base ? MOD_GAME : mod, match.best);
        snprintf(match.best, sizeof match.best, "%s", full);
    }
    snprintf(full, sizeof full, "a section [%s] with type=%s", name, kind);
    missing(check, key, kind, ref, &match, prefixed ? NULL : full);
}

static void check_look(const Check *check, const EntityLook *look)
{
    int k;

    for (k = 0; k < look->event_count; k++) {
        char key[LOOK_NAME_SIZE + 8];

        snprintf(key, sizeof key, "%s_effect", look->events[k].name);
        check_name(check, key, MOD_TARGET_EFFECT, look->events[k].effect);
    }
}

/* Every key of a record that names a file or a thing. */
static void check_record(const Check *check, const ModType *type, const char *record)
{
    const int count = mod_key_count(type);
    int k;

    for (k = 0; k < count; k++) {
        size_t base = 0;
        const ModKey *key = mod_key_at(type, k, &base);
        const char *field = record + base + key->offset;
        char ref[MOD_REF_SIZE];

        if (key->read == entity_look_read_event)
            check_look(check, (const EntityLook *)(const void *)field);
        else if (key->target == MOD_TARGET_NONE)
            continue;
        else if (key->kind == MOD_KEY_FILE)
            check_registry_file(check, key, field);
        else if (key->kind == MOD_KEY_NAME)
            check_name(check, key->name, key->target, field);
        else if (key->kind == MOD_KEY_NAMES)
            while (mod_list_next(&field, ref, sizeof ref))
                check_name(check, key->name, key->target, ref);
    }
}

/* Read the records of one type of all the mods. */
static int load(ModTable *table, const ModType *type, const ModSource *sources, int count, const HostFs *fs)
{
    table->type = type;
    table->record_at = MOD_NAME_SIZE;
    table->entry_size = (MOD_NAME_SIZE + type->record_size + 7) & ~(size_t)7;
    table->max = type->max_records;
    table->entries = calloc((size_t)table->max, table->entry_size);
    table->issues = calloc(MOD_TABLE_ISSUES, sizeof table->issues[0]);
    if (table->entries == NULL || table->issues == NULL)
        return 0;
    mod_table_load(table, sources, count, host_sources_read, (void *)fs, 0);
    return 1;
}

void host_refs_check(HostCatalog *catalog, const HostFs *fs, const char *root)
{
    ModSource *sources;
    const int count = host_sources(catalog, root, &sources);
    Check check = {0};
    int i, t, good = count > 0;

    check.catalog = catalog;
    for (t = 0; good && t < mod_type_count() && t < TYPES_MAX; t++) {
        good = load(&check.tables[t], mod_type_at(t), sources, count, fs);
        for (i = 0; good && i < check.tables[t].issue_count && i < MOD_TABLE_ISSUES; i++)
            warn(catalog, check.tables[t].issues[i]);
    }
    for (t = 0; good && t < mod_type_count() && t < TYPES_MAX; t++)
        for (i = 0; i < check.tables[t].count; i++) {
            check.mod = (const char *)check.tables[t].entries + (size_t)i * check.tables[t].entry_size;
            check.section = check.mod + check.tables[t].record_at;
            check_record(&check, check.tables[t].type, check.section);
        }
    for (t = 0; t < TYPES_MAX; t++) {
        free(check.tables[t].entries);
        free(check.tables[t].issues);
    }
    free(sources);
}
