/* The bodies of the active mods (slice S5d of docs/modular.md).
 *
 * The server and the client read them from the same records file (mod_build.h), so both see the same numbers. A record says which kind of entity it
 * is for (the key applies_to: human, item or prop), and each kind has BODY_PER_KIND numbers, from 1. The table holds the kinds one after the other. The
 * first body of a kind with default=true is the default body of the kind. The hit rule of the default body of the humans is the one of the whole
 * server. A packet of appearance (S5d) names a body by its kind and its number. The code has no dependency on the game.
 */
#ifndef SR_BODY_CATALOG_H
#define SR_BODY_CATALOG_H

#include "body_records.h"

typedef struct BodyCatalogEntry {
    char mod[MOD_NAME_SIZE];
    BodyRecord record;
} BodyCatalogEntry;

typedef struct BodyCatalog {
    int count; /* one more than the last place with a record. An entry with an empty "mod" holds nothing */
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    BodyCatalogEntry entries[BODY_CATALOG_MAX];
} BodyCatalog;

/* Drop the entries and read a records file (mod_table_read). No text gives an empty catalog. Return the number of bodies. */
int body_catalog_build(BodyCatalog *catalog, const char *text, size_t length);

/* The number of the default body of a kind, or 0 when no record of the kind has default=true: the entities then keep the model of the game. */
int body_catalog_default(const BodyCatalog *catalog, int entity);

/* The entry with this number (from 1) among the bodies of the kind "entity" (BODY_FOR_HUMAN and so on), or NULL. A number of 0 is the default
 * body of the kind. */
const BodyCatalogEntry *body_catalog_find(const BodyCatalog *catalog, int entity, int number);

/* The number of the body with the key "<mod>:<section>" among the bodies of a kind, or 0. */
int body_catalog_number(const BodyCatalog *catalog, int entity, const char *key);

/* The highest number of a body of the kind, or 0. */
int body_catalog_count(const BodyCatalog *catalog, int entity);

#endif /* SR_BODY_CATALOG_H */
