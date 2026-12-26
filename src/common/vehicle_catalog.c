/* The catalog of the new vehicle types of the active mods. See vehicle_catalog.h. */
#include "vehicle_catalog.h"

static ModTable table_of(const VehicleCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_vehicle;
    table.entries = (void *)catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(VehicleCatalogEntry, record);
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int vehicle_catalog_build(VehicleCatalog *catalog, const char *text, size_t length)
{
    ModTable table = table_of(catalog);

    mod_table_read(&table, text, length);
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

const VehicleCatalogEntry *vehicle_catalog_entry(const VehicleCatalog *catalog, int number)
{
    const int place = mod_type_place(&mod_type_vehicle, number);

    return place >= 0 && catalog->entries[place].mod[0] != 0 ? &catalog->entries[place] : NULL;
}

int vehicle_catalog_find(const VehicleCatalog *catalog, const char *mod, const char *name)
{
    const ModTable table = table_of(catalog);

    return mod_table_number(&table, mod, name);
}
