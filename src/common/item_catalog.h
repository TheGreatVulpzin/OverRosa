/* The catalog of the new item types of the active mods (slice S3 of docs/modular.md). The server and the client
 * read it from the same records file (mod_build.h). The number of an entry is the item type: CONTENT_ITEM_TYPES_BASE + its place. */
#ifndef SR_ITEM_CATALOG_H
#define SR_ITEM_CATALOG_H

#include "content_limits.h"
#include "item_records.h"

typedef struct ItemCatalogEntry {
    char mod[MOD_NAME_SIZE];
    ItemRecord record;
} ItemCatalogEntry;

typedef struct ItemCatalog {
    int count; /* one more than the last place with a record. An entry with an empty "mod" holds nothing */
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    ItemCatalogEntry entries[CONTENT_NEW_ITEM_TYPES];
} ItemCatalog;

/* Drop the entries and read a records file (mod_table_read). No text gives an empty catalog. Return "count". */
int item_catalog_build(ItemCatalog *catalog, const char *text, size_t length);

/* The item type number of <mod>:<name> (no case), or -1. */
int item_catalog_find(const ItemCatalog *catalog, const char *mod, const char *name);

/* The item type number that the name of a thing gives: overrosa:<name> is an item of the game, and a name with no mod id is an item of "mod". -1 when
 * no item has the name. */
int item_catalog_resolve(const ItemCatalog *catalog, const char *mod, const char *ref);

#endif /* SR_ITEM_CATALOG_H */
