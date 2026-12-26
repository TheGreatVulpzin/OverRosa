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
    table.unsafe_at = offsetof(ItemCatalogEntry, unsafe);
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int item_catalog_build(ItemCatalog *catalog, const char *text, size_t length)
{
    ModTable table = table_of(catalog);

    mod_table_read(&table, text, length);
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

const ItemCatalogEntry *item_catalog_entry(const ItemCatalog *catalog, int number)
{
    const int place = mod_type_place(&mod_type_item, number);

    return place >= 0 && catalog->entries[place].mod[0] != 0 ? &catalog->entries[place] : NULL;
}

int item_catalog_find(const ItemCatalog *catalog, const char *mod, const char *name)
{
    const ModTable table = table_of(catalog);

    return mod_table_number(&table, mod, name);
}

int item_catalog_resolve(const ItemCatalog *catalog, const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (!mod_ref_split(ref, mod, other, name, sizeof other))
        return -1;
    return item_catalog_find(catalog, other, name);
}
