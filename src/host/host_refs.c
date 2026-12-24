/* The names in the records of the mods that lead to nothing. See host_refs.h. */
#include "host_refs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "effect_catalog.h"
#include "host_sources.h"
#include "item_catalog.h"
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

static void missing(const Check *check, const char *key, const char *kind, const char *name)
{
    char text[HOST_ISSUE_SIZE];

    snprintf(text, sizeof text, "%.40s: [%.32s] %.27s: %s \"%.40s\" not found", check->mod, check->section, key, kind, name);
    warn(check->catalog, text);
}

static int has_file(const Check *check, const char *folder, const char *name, const char *extension)
{
    char path[OFFER_PATH_SIZE];
    int m, f;

    snprintf(path, sizeof path, "%s/%s%s", folder, name, extension);
    for (m = 0; m < check->catalog->mod_count; m++) {
        const HostMod *mod = &check->catalog->mods[m];

        if (host_stricmp(mod->id, check->mod) != 0)
            continue;
        for (f = 0; f < mod->file_count; f++)
            if (host_stricmp(mod->files[f].path, path) == 0)
                return 1;
    }
    return 0;
}

static void check_model(const Check *check, const char *key, const char *name)
{
    if (name[0] != 0 && !has_file(check, "model", name, ".csm"))
        missing(check, key, "model", name);
}

static void check_texture(const Check *check, const char *key, const char *name)
{
    if (name[0] != 0 && !has_file(check, "texture", name, ".png") && !has_file(check, "texture", name, ".dds"))
        missing(check, key, "texture", name);
}

static void check_effect(const Check *check, const char *key, const char *ref)
{
    if (ref[0] != 0 && effect_catalog_resolve(&check->records->effects, check->mod, ref) == EFFECT_NOT_SET)
        missing(check, key, "effect", ref);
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
        if (entry->record.sound[0] != 0 && !has_file(check, "sound", entry->record.sound, ".wav"))
            missing(check, "sound", "sound", entry->record.sound);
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
