/* The catalog of the effects of the active mods. See effect_catalog.h. */
#include "effect_catalog.h"

#include <string.h>

static ModTable table_of(const EffectCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_effect;
    table.entries = (void *)catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(EffectCatalogEntry, record);
    table.max = EFFECT_CATALOG_MAX;
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int effect_catalog_build(EffectCatalog *catalog, const ModSource *sources, int count, ModReadFn read, void *context)
{
    ModTable table = table_of(catalog);

    mod_table_load(&table, sources, count, read, context, 1);
    catalog->count = table.count;
    catalog->full = table.full;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

int effect_catalog_find(const EffectCatalog *catalog, const char *mod, const char *name)
{
    const ModTable table = table_of(catalog);

    return mod_table_find(&table, mod, name);
}

int effect_catalog_resolve(const EffectCatalog *catalog, const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    int base;

    if (ref == NULL || ref[0] == 0 || !mod_ref_split(ref, mod, other, name, sizeof other))
        return EFFECT_NOT_SET;
    if (strcmp(ref, MOD_NONE) == 0)
        return EFFECT_NONE;
    if (strcmp(other, MOD_BASE) != 0)
        return effect_catalog_find(catalog, other, name);
    base = mod_base_find(MOD_TARGET_EFFECT, name);
    return base >= 0 ? EFFECT_BASE_FIRST + base : EFFECT_NOT_SET;
}
