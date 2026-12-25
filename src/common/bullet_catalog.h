/* The catalog of the bullets of the active mods. The number of a bullet is CONTENT_BULLET_TYPES_BASE + its place, on the server and on the client. */
#ifndef SR_BULLET_CATALOG_H
#define SR_BULLET_CATALOG_H

#include "content_limits.h"
#include "bullet_records.h"

typedef struct BulletCatalogEntry {
    char mod[MOD_NAME_SIZE];
    BulletRecord record;
} BulletCatalogEntry;

typedef struct BulletCatalog {
    int count; /* one more than the last place with a record. An entry with an empty "mod" holds nothing */
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    BulletCatalogEntry entries[CONTENT_NEW_BULLET_TYPES];
} BulletCatalog;

/* Drop the entries and read a records file (mod_table_read). No text gives an empty catalog. Return "count". */
int bullet_catalog_build(BulletCatalog *catalog, const char *text, size_t length);

/* The bullet number of <mod>:<name> (no case), or -1. */
int bullet_catalog_find(const BulletCatalog *catalog, const char *mod, const char *name);

/* The bullet number that the name of a thing gives: overrosa:<name> is a bullet of the game, and a name with no mod id is a bullet of "mod". -1 when
 * no bullet has the name. */
int bullet_catalog_resolve(const BulletCatalog *catalog, const char *mod, const char *ref);

#endif /* SR_BULLET_CATALOG_H */
