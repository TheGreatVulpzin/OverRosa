/* The catalog of the statuses of the active mods. See status_catalog.h. */
#include "status_catalog.h"

#include <stdlib.h>
#include <string.h>

static ModTable table_of(const StatusCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_status;
    table.entries = catalog->entries;
    table.grows = 1;
    table.room = catalog->room;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(StatusCatalogEntry, record);
    table.unsafe_at = offsetof(StatusCatalogEntry, unsafe);
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int status_catalog_build(StatusCatalog *catalog, const char *text, size_t length)
{
    ModTable table = table_of(catalog);

    mod_table_read(&table, text, length);
    catalog->entries = table.entries;
    catalog->room = table.room;
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

void status_catalog_free(StatusCatalog *catalog)
{
    free(catalog->entries);
    memset(catalog, 0, sizeof *catalog);
}

const StatusCatalogEntry *status_catalog_entry(const StatusCatalog *catalog, int number)
{
    const int place = mod_type_place(&mod_type_status, number);

    return place >= 0 && place < catalog->count && catalog->entries[place].mod[0] != 0 ? &catalog->entries[place] : NULL;
}

int status_catalog_resolve(const StatusCatalog *catalog, const char *mod, const char *ref)
{
    const ModTable table = table_of(catalog);
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    int number;

    if (ref == NULL || ref[0] == 0 || !mod_ref_split(ref, mod, other, name, sizeof other))
        return STATUS_NONE;
    number = mod_table_number(&table, other, name);
    return number > STATUS_NONE ? number : STATUS_NONE;
}
