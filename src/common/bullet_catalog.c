/* The catalog of the bullets of the active mods. See bullet_catalog.h. */
#include "bullet_catalog.h"

#include <string.h>

static ModTable table_of(const BulletCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_bullet;
    table.entries = (void *)catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(BulletCatalogEntry, record);
    table.unsafe_at = offsetof(BulletCatalogEntry, unsafe);
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int bullet_catalog_build(BulletCatalog *catalog, const char *text, size_t length)
{
    ModTable table = table_of(catalog);

    mod_table_read(&table, text, length);
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

const BulletCatalogEntry *bullet_catalog_entry(const BulletCatalog *catalog, int number)
{
    const int place = mod_type_place(&mod_type_bullet, number);

    return place >= 0 && catalog->entries[place].mod[0] != 0 ? &catalog->entries[place] : NULL;
}

int bullet_catalog_find(const BulletCatalog *catalog, const char *mod, const char *name)
{
    const ModTable table = table_of(catalog);

    return mod_table_number(&table, mod, name);
}

int bullet_catalog_resolve(const BulletCatalog *catalog, const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (!mod_ref_split(ref, mod, other, name, sizeof other))
        return -1;
    return bullet_catalog_find(catalog, other, name);
}
