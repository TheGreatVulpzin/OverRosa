/* The catalog of the new item types of the active mods (slice S3 of docs/modular.md). The server and the client build it from the same files in the
 * same order, so the number of an entry is the same on both sides: the type CONTENT_ITEM_TYPES_BASE + its place. */
#ifndef SR_ITEM_CATALOG_H
#define SR_ITEM_CATALOG_H

#include "content_limits.h"
#include "item_records.h"

typedef struct ItemCatalogEntry {
    char mod[MOD_NAME_SIZE];
    ItemRecord record;
} ItemCatalogEntry;

typedef struct ItemCatalog {
    int count;
    int full; /* 1: there were too many records, so the catalog took none */
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    ItemCatalogEntry entries[CONTENT_NEW_ITEM_TYPES];
} ItemCatalog;

/* Drop the entries and read the sources (mod_table_load). Return the number of entries. */
int item_catalog_build(ItemCatalog *catalog, const ModSource *sources, int count, ModReadFn read, void *context, int client);

/* The item type number of <mod>:<name> (no case), or -1. */
int item_catalog_find(const ItemCatalog *catalog, const char *mod, const char *name);

/* The item type number that the name of a thing gives: overrosa:<name> is an item of the game, and a name with no mod id is an item of "mod". -1 when
 * no item has the name. */
int item_catalog_resolve(const ItemCatalog *catalog, const char *mod, const char *ref);

#endif /* SR_ITEM_CATALOG_H */
