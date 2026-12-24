/* The names in the records of the mods that lead to nothing. See host_refs.h. */
#include "host_refs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "effect_catalog.h"
#include "host_sources.h"
#include "item_catalog.h"
#include "mod_message.h"
#include "vehicle_catalog.h"

#ifdef _WIN32
#define host_stricmp _stricmp
#else
#include <strings.h>
#define host_stricmp strcasecmp
#endif

typedef struct Records {
    ItemCatalog items;
    VehicleCatalog vehicles;
    EffectCatalog effects;
} Records;

typedef struct Check {
    HostCatalog *catalog;
    const Records *records;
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
    char path[OFFER_PATH_SIZE], expected[OFFER_PATH_SIZE + 16], wanted[OFFER_PATH_SIZE], file[OFFER_PATH_SIZE];
    MessageMatch match;
    int m, f, used;

    if (name[0] == 0)
        return;
    /* A name with the extension is a common mistake. The match looks at the name without it. */
    snprintf(path, sizeof path, "%s/%s", kind, name);
    if (!file_name(wanted, path, kind, extensions, count))
        snprintf(wanted, sizeof wanted, "%s", name);
    message_match_start(&match, wanted);
    for (m = 0; m < check->catalog->mod_count; m++) {
        const HostMod *mod = &check->catalog->mods[m];

        if (host_stricmp(mod->id, check->mod) != 0)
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

static void check_model(const Check *check, const char *key, const char *name)
{
    static const char *const extensions[] = {".csm"};

    check_file(check, key, "model", name, extensions, 1);
}

static void check_texture(const Check *check, const char *key, const char *name)
{
    static const char *const extensions[] = {".png", ".dds"};

    check_file(check, key, "texture", name, extensions, 2);
}

static void check_sound(const Check *check, const char *key, const char *name)
{
    static const char *const extensions[] = {".wav"};

    check_file(check, key, "sound", name, extensions, 1);
}

/* The names of a mod and, for a name with no prefix, the names of the base game with their prefix. */
static void check_effect(const Check *check, const char *key, const char *ref)
{
    const EffectCatalog *effects = &check->records->effects;
    const char *colon = strchr(ref, ':');
    const char *name = colon != NULL ? colon + 1 : ref;
    char mod[ITEM_RECORD_NAME_SIZE], full[MESSAGE_NAME_SIZE];
    MessageMatch match;
    int i, base;

    if (ref[0] == 0 || effect_catalog_resolve(effects, check->mod, ref) != EFFECT_NOT_SET)
        return;
    if (colon != NULL)
        snprintf(mod, sizeof mod, "%.*s", (int)(colon - ref), ref);
    else
        snprintf(mod, sizeof mod, "%s", check->mod);
    base = strcmp(mod, LOOK_BASE_MOD) == 0;
    message_match_start(&match, name);
    for (i = 0; !base && i < effects->count; i++)
        if (host_stricmp(effects->entries[i].mod, mod) == 0)
            message_match_add(&match, effects->entries[i].record.name);
    if (match.best[0] == 0 && (base || colon == NULL)) {
        base = 1;
        for (i = 0; i < BASE_EFFECT_COUNT; i++)
            message_match_add(&match, effect_base_name(i));
    }
    if (match.best[0] != 0 && (base || colon != NULL)) {
        snprintf(full, sizeof full, "%s:%s", base ? LOOK_BASE_MOD : mod, match.best);
        strcpy(match.best, full);
    }
    snprintf(full, sizeof full, "a section [%.63s] with type=effect", name);
    missing(check, key, "effect", ref, &match, colon == NULL ? full : NULL);
}

static void check_items(Check *check)
{
    int i, k;

    for (i = 0; i < check->records->items.count; i++) {
        const ItemCatalogEntry *entry = &check->records->items.entries[i];

        check->mod = entry->mod;
        check->section = entry->record.name;
        check_model(check, "model", entry->record.model);
        check_texture(check, "texture", entry->record.texture);
        for (k = 0; k < entry->record.look.event_count; k++) {
            char key[LOOK_NAME_SIZE + 4];

            snprintf(key, sizeof key, "on_%s", entry->record.look.events[k].name);
            check_effect(check, key, entry->record.look.events[k].effect);
        }
    }
}

static void check_vehicles(Check *check)
{
    int i;

    for (i = 0; i < check->records->vehicles.count; i++) {
        const VehicleCatalogEntry *entry = &check->records->vehicles.entries[i];

        check->mod = entry->mod;
        check->section = entry->record.name;
        check_model(check, "model", entry->record.model);
        check_texture(check, "texture", entry->record.texture);
        check_model(check, "wheel_model", entry->record.wheel_model);
        check_texture(check, "wheel_texture", entry->record.wheel_texture);
    }
}

static void check_effects(Check *check)
{
    int i, k;

    for (i = 0; i < check->records->effects.count; i++) {
        const EffectCatalogEntry *entry = &check->records->effects.entries[i];

        check->mod = entry->mod;
        check->section = entry->record.name;
        if (!effect_model_is_base(entry->record.model))
            check_model(check, "model", entry->record.model);
        check_texture(check, "texture", entry->record.texture);
        check_sound(check, "sound", entry->record.sound);
        for (k = 0; k < entry->record.with_count; k++)
            check_effect(check, "with", entry->record.with[k]);
        check_effect(check, "on_land", entry->record.on_land);
        check_effect(check, "on_end", entry->record.on_end);
    }
}

void host_refs_check(HostCatalog *catalog, const HostFs *fs, const char *root)
{
    const int most = CONTENT_MAX_MODS * CONTENT_MOD_FILES;
    const int items = host_sources_add(catalog, root, "items", 0, NULL, 0, most);
    const int count = host_sources_add(catalog, root, CONTENT_FOLDER, 1, NULL, items, most);
    ItemSource *sources = calloc((size_t)count + 1, sizeof *sources);
    Records *records = calloc(1, sizeof *records);
    Check check = {0};
    int i;

    if (sources != NULL && records != NULL && count > 0) {
        host_sources_add(catalog, root, "items", 0, sources, 0, count);
        host_sources_add(catalog, root, CONTENT_FOLDER, 1, sources, items, count);
        item_catalog_build(&records->items, sources, count, host_sources_read, (void *)fs, 1);
        vehicle_catalog_build(&records->vehicles, sources, count, host_sources_read, (void *)fs, 1);
        effect_catalog_build(&records->effects, sources, count, host_sources_read, (void *)fs);
        /* No other part of a host reads the effects, so a bad effect record is told here. */
        for (i = 0; i < records->effects.issue_count && i < EFFECT_CATALOG_ISSUES; i++)
            warn(catalog, records->effects.issues[i]);
        check.catalog = catalog;
        check.records = records;
        check_items(&check);
        check_vehicles(&check);
        check_effects(&check);
    }
    free(sources);
    free(records);
}
