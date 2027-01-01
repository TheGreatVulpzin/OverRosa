/* The catalog of the props of the active mods. The number of an entry is the object type CONTENT_PROP_TYPES_BASE + its place, on the server and on
 * the client. */
#ifndef SR_PROP_CATALOG_H
#define SR_PROP_CATALOG_H

#include "content_limits.h"
#include "prop_records.h"

typedef struct PropCatalogEntry {
    char mod[MOD_NAME_SIZE];
    PropRecord record;
} PropCatalogEntry;

typedef struct PropCatalog {
    /* One more than the last place with a record. An entry with an empty "mod" holds nothing. */
    int count;
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    PropCatalogEntry entries[CONTENT_NEW_PROP_TYPES];
} PropCatalog;

/* The record of an object type, or NULL. */
const PropCatalogEntry *prop_catalog_entry(const PropCatalog *catalog, int number);

/* Drop the entries and read a records file (mod_table_read). No text gives an empty catalog. Return "count". */
int prop_catalog_build(PropCatalog *catalog, const char *text, size_t length);

/* The object type of <mod>:<name> (no case), or -1. */
int prop_catalog_find(const PropCatalog *catalog, const char *mod, const char *name);

#endif /* SR_PROP_CATALOG_H */
