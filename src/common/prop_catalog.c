/* The catalog of the props of the active mods. See prop_catalog.h. */
#include "prop_catalog.h"

static ModTable table_of(const PropCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_prop;
    table.entries = (void *)catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(PropCatalogEntry, record);
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int prop_catalog_build(PropCatalog *catalog, const char *text, size_t length)
{
    ModTable table = table_of(catalog);

    mod_table_read(&table, text, length);
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

const PropCatalogEntry *prop_catalog_entry(const PropCatalog *catalog, int number)
{
    const int place = mod_type_place(&mod_type_prop, number);

    return place >= 0 && catalog->entries[place].mod[0] != 0 ? &catalog->entries[place] : NULL;
}

int prop_catalog_find(const PropCatalog *catalog, const char *mod, const char *name)
{
    const ModTable table = table_of(catalog);

    return mod_table_number(&table, mod, name);
}
