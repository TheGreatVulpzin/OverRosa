/* The names in the records of the mods that lead to nothing. See host_refs.h. */
#include "host_refs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "action_records.h"
#include "entity_look.h"
#include "mod_condition.h"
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
    ModTarget of;
    const char *kind = mod_target_name(target);
    const int prefixed = strchr(ref, ':') != NULL;
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE], full[MESSAGE_NAME_SIZE * 2];
    MessageMatch match;
    int i, t, base, known = 0;

    if (ref[0] == 0 || mod_name_equal(ref, MOD_NONE) || !mod_ref_split(ref, check->mod, mod, name, sizeof mod))
        return;
    base = mod_name_equal(mod, MOD_GAME);
    if (base && mod_game_find(target, name) >= 0)
        return;
    message_match_start(&match, name);
    for (t = 0; !base && (of = mod_target_kind(target, t)) != MOD_TARGET_NONE; t++) {
        const ModTable *table = table_of(check, of);

        if (table == NULL)
            continue;
        known = 1;
        if (mod_table_find(table, mod, name) >= 0)
            return;
        for (i = 0; i < table->count; i++) {
            const char *entry = (const char *)table->entries + (size_t)i * table->entry_size;

            if (mod_name_equal(entry, mod))
                message_match_add(&match, entry + table->record_at);
        }
    }
    if (!base && !known)
        return;
    if (match.best[0] == 0 && (base || !prefixed)) {
        base = 1;
        for (t = 0; (of = mod_target_kind(target, t)) != MOD_TARGET_NONE; t++)
            for (i = 0; i < mod_game_count(of); i++)
                message_match_add(&match, mod_game_name(of, i));
    }
    if (match.best[0] != 0 && (base || prefixed)) {
        snprintf(full, sizeof full, "%s:%s", base ? MOD_GAME : mod, match.best);
        snprintf(match.best, sizeof match.best, "%s", full);
    }
    snprintf(full, sizeof full, "a section [%s] with type=%s", name, target == MOD_TARGET_ENTITY ? "item, type=vehicle or type=prop" : kind);
    missing(check, key, kind, ref, &match, prefixed ? NULL : full);
}

/* The effects of the events, or their actions. */
static void check_look(const Check *check, const EntityLook *look, int action)
{
    int k;

    for (k = 0; k < look->event_count; k++) {
        char key[LOOK_NAME_SIZE + 8];

        snprintf(key, sizeof key, action ? "%s_action" : "%s_effect", look->events[k].name);
        check_name(check, key, action ? MOD_TARGET_ACTION : MOD_TARGET_EFFECT, action ? look->events[k].action : look->events[k].effect);
    }
}

/* The names in one value. "shown" is the key that a message shows. */
static void check_value(const Check *check, const ModKey *key, const char *shown, ModTarget target, const char *field)
{
    ModKey named = *key;
    char ref[MOD_REF_SIZE];

    named.name = shown;
    if (target == MOD_TARGET_NONE)
        return;
    if (key->kind == MOD_KEY_FILE)
        check_registry_file(check, &named, field);
    else if (key->kind == MOD_KEY_NAME)
        check_name(check, shown, target, field);
    else if (key->kind == MOD_KEY_NAMES)
        while (mod_list_next(&field, ref, sizeof ref))
            check_name(check, shown, target, ref);
}

/* The name of a key of a family: "mount.sight.item" from mount.<name>.item. */
static const char *family_key(const char *family, const char *part, char *out, size_t size)
{
    snprintf(out, size, "%.*s%s%s", (int)strcspn(family, "<"), family, part, strchr(family, '>') + 1);
    return out;
}

/* The names in the values of an attachment for the keys of its gun. */
static void check_changes(const Check *check, const ModKey *key, const ModChanges *changes)
{
    char shown[MOD_NAME_SIZE * 2];
    int i;

    for (i = 0; i < changes->count; i++) {
        const ModKey *row = changes->list[i].key;

        if (changes->list[i].op == '=')
            check_value(check, row, family_key(key->name, strchr(row->name, '.') + 1, shown, sizeof shown), row->target, changes->list[i].value);
    }
}

/* The names of the statuses in a condition. */
static void check_condition(const Check *check, const char *key, const char *text)
{
    Condition condition;
    int i;

    condition_read(text, &condition, NULL, 0);
    for (i = 0; i < condition.count; i++)
        if (condition.terms[i].value == CONDITION_STATUS)
            check_name(check, key, MOD_TARGET_STATUS, condition.names + condition.terms[i].name);
}

/* Every key of a record that names a file or a thing. */
static void check_record(const Check *check, const ModType *type, const char *record)
{
    const int count = mod_key_count(type);
    const int wants_item = type == &mod_type_action && action_wants_item((const ActionRecord *)(const void *)record);
    int k;

    for (k = 0; k < count; k++) {
        size_t base = 0;
        const ModKey *key = mod_key_at(type, k, &base);
        const char *group = record + base, *field = group + key->offset;
        const ModTarget target = wants_item && key->target == MOD_TARGET_ENTITY ? MOD_TARGET_ITEM : key->target;

        if (key->read == entity_look_read_event || key->read == entity_look_read_action)
            check_look(check, (const EntityLook *)(const void *)field, key->read == entity_look_read_action);
        else if (key->read == condition_read_key)
            check_condition(check, key->name, field);
        else if (key->kind == MOD_KEY_CHANGE)
            check_changes(check, key, (const ModChanges *)(const void *)field);
        else if (key->list != NULL) {
            const char *thing = group + key->list->first;
            const int things = *(const int *)(const void *)(group + key->list->count);
            char shown[MOD_NAME_SIZE * 2];
            int i;

            for (i = 0; i < things; i++, thing += key->list->step)
                check_value(check, key, family_key(key->name, thing, shown, sizeof shown), target, thing + key->offset);
        } else
            check_value(check, key, key->name, target, field);
    }
}

/* A chain of actions that never ends. The game stops it at the limit, and the author must know. */
static void check_chain(const Check *check, const ModTable *table, int place)
{
    char problem[MESSAGE_SIZE], text[HOST_ISSUE_SIZE];

    if (!action_chain_problem(table, place, problem, sizeof problem))
        return;
    snprintf(text, sizeof text, "%s: [%s] %s", check->mod, check->section, problem);
    warn(check->catalog, text);
}

/* Read the records of one type of all the mods. */
static int load(ModTable *table, const ModType *type, const ModBuildText *text)
{
    table->type = type;
    table->record_at = MOD_NAME_SIZE;
    table->entry_size = (MOD_NAME_SIZE + type->record_size + 7) & ~(size_t)7;
    table->grows = type->game_count == 0;
    if (!table->grows)
        table->entries = calloc((size_t)mod_type_places(type), table->entry_size);
    table->issues = calloc(MOD_TABLE_ISSUES, sizeof table->issues[0]);
    if ((!table->grows && table->entries == NULL) || table->issues == NULL)
        return 0;
    mod_table_read(table, text->bytes, text->length);
    return 1;
}

void host_refs_check(HostCatalog *catalog)
{
    Check check = {0};
    int i, t, good = catalog->records != NULL;

    check.catalog = catalog;
    for (t = 0; good && t < mod_type_count() && t < TYPES_MAX; t++)
        good = load(&check.tables[t], mod_type_at(t), &catalog->records->server);
    for (t = 0; good && t < mod_type_count() && t < TYPES_MAX; t++)
        for (i = 0; i < (check.tables[t].grows ? check.tables[t].count : mod_type_places(check.tables[t].type)); i++) {
            check.mod = (const char *)check.tables[t].entries + (size_t)i * check.tables[t].entry_size;
            check.section = check.mod + check.tables[t].record_at;
            if (check.mod[0] == 0)
                continue;
            check_record(&check, check.tables[t].type, check.section);
            if (check.tables[t].type == &mod_type_action)
                check_chain(&check, &check.tables[t], i);
        }
    for (t = 0; t < TYPES_MAX; t++) {
        free(check.tables[t].entries);
        free(check.tables[t].issues);
    }
}
