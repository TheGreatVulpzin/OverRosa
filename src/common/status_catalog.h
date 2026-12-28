/* The catalog of the statuses of the active mods. The number of a status is 1 + its place, on the server, on the client and in the packet
 * (WIRE_TYPE_STATUS). */
#ifndef SR_STATUS_CATALOG_H
#define SR_STATUS_CATALOG_H

#include "status_records.h"

typedef struct StatusCatalogEntry {
    char mod[MOD_NAME_SIZE];
    int unsafe; /* 1: the mod has unsafe_limits */
    StatusRecord record;
} StatusCatalogEntry;

typedef struct StatusCatalog {
    /* One more than the last place with a record. An entry with an empty "mod" holds nothing. */
    int count;
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    StatusCatalogEntry entries[STATUS_MAX];
} StatusCatalog;

/* The record of a number, or NULL. */
const StatusCatalogEntry *status_catalog_entry(const StatusCatalog *catalog, int number);

/* Drop the entries and read a records file (mod_table_read). No text gives an empty catalog. Return "count". */
int status_catalog_build(StatusCatalog *catalog, const char *text, size_t length);

/* The number of the status that a record of the mod "mod" names (no case), or STATUS_NONE. */
int status_catalog_resolve(const StatusCatalog *catalog, const char *mod, const char *ref);

#endif /* SR_STATUS_CATALOG_H */
