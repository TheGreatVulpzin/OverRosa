/* The catalog of the new item types of the active mods. See item_catalog.h. */
#include "item_catalog.h"

#include <string.h>

static ModTable table_of(const ItemCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_item;
    table.entries = (void *)catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(ItemCatalogEntry, record);
    table.max = CONTENT_NEW_ITEM_TYPES;
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int item_catalog_build(ItemCatalog *catalog, const ModSource *sources, int count, ModReadFn read, void *context, int client)
{
    ModTable table = table_of(catalog);

    mod_table_load(&table, sources, count, read, context, client);
    catalog->count = table.count;
    catalog->full = table.full;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

int item_catalog_find(const ItemCatalog *catalog, const char *mod, const char *name)
{
    const ModTable table = table_of(catalog);
    const int at = mod_table_find(&table, mod, name);

    return at >= 0 ? CONTENT_ITEM_TYPES_BASE + at : -1;
}

int item_catalog_resolve(const ItemCatalog *catalog, const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (!mod_ref_split(ref, mod, other, name, sizeof other))
        return -1;
    return strcmp(other, MOD_BASE) == 0 ? mod_base_find(MOD_TARGET_ITEM, name) : item_catalog_find(catalog, other, name);
}
