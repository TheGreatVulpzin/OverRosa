/* The catalog of the new vehicle types of the active mods (slice S4 of docs/modular.md). The number of an entry is the object type
 * CONTENT_OBJECT_TYPES_BASE + its place, on the server and on the client. */
#ifndef SR_VEHICLE_CATALOG_H
#define SR_VEHICLE_CATALOG_H

#include "content_limits.h"
#include "vehicle_records.h"

typedef struct VehicleCatalogEntry {
    char mod[MOD_NAME_SIZE];
    VehicleRecord record;
} VehicleCatalogEntry;

typedef struct VehicleCatalog {
    int count;
    int full; /* 1: there were too many records, so the catalog took none */
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    VehicleCatalogEntry entries[CONTENT_NEW_VEHICLE_TYPES];
} VehicleCatalog;

/* Drop the entries and read the sources (mod_table_load). Return the number of entries. */
int vehicle_catalog_build(VehicleCatalog *catalog, const ModSource *sources, int count, ModReadFn read, void *context, int client);

/* The object type number of <mod>:<name> (no case), or -1. */
int vehicle_catalog_find(const VehicleCatalog *catalog, const char *mod, const char *name);

#endif /* SR_VEHICLE_CATALOG_H */
