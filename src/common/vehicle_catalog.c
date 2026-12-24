/* The catalog of the new vehicle types of the active mods. See vehicle_catalog.h. */
#include "vehicle_catalog.h"

static ModTable table_of(const VehicleCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_vehicle;
    table.entries = (void *)catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(VehicleCatalogEntry, record);
    table.max = CONTENT_NEW_VEHICLE_TYPES;
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int vehicle_catalog_build(VehicleCatalog *catalog, const ModSource *sources, int count, ModReadFn read, void *context, int client)
{
    ModTable table = table_of(catalog);

    mod_table_load(&table, sources, count, read, context, client);
    catalog->count = table.count;
    catalog->full = table.full;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

int vehicle_catalog_find(const VehicleCatalog *catalog, const char *mod, const char *name)
{
    const ModTable table = table_of(catalog);
    const int at = mod_table_find(&table, mod, name);

    return at >= 0 ? CONTENT_OBJECT_TYPES_BASE + at : -1;
}
