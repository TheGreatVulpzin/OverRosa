/* The body of the humans that the active mods choose (slice S5d of docs/modular.md).
 *
 * The server and the client build it from the same files in the same order, so both see the same numbers. A record says which kind of entity it is
 * for (the key for=: human, item or object), and the bodies of one kind are numbered from 1 in the order of the files. The first body of the humans is
 * the default body of the server, and its hit rule is the one of the whole server. A packet of appearance (S5d) names a body by this number. Only the
 * files of content/ hold bodies. The code has no dependency on the game.
 */
#ifndef SR_BODY_CATALOG_H
#define SR_BODY_CATALOG_H

#include "body_records.h"
#include "item_catalog.h"

typedef struct BodyCatalogEntry {
    char mod[BODY_RECORD_NAME_SIZE];
    BodyRecord record;
} BodyCatalogEntry;

typedef struct BodyCatalog {
    int count;
    int issue_count;
    char issues[BODY_CATALOG_ISSUES][160];
    BodyCatalogEntry entries[BODY_CATALOG_MAX];
} BodyCatalog;

/* Drop the entries and read the sources in order. A source that is not a file of content/ is skipped. A bad record is an issue and takes no
 * place. A record after the last place of the catalog is an issue too. Return the number of entries. */
int body_catalog_build(BodyCatalog *catalog, const ItemSource *sources, int count, ItemReadFn read, void *context);

/* The first entry of the humans (the default body of the server), or NULL when no mod chooses a body for the humans. */
const BodyCatalogEntry *body_catalog_first(const BodyCatalog *catalog);

/* The entry with this number (from 1) among the bodies of the kind "entity" (BODY_FOR_HUMAN and so on), or NULL. A number of 0 is the default
 * body of the kind, that is, number 1. */
const BodyCatalogEntry *body_catalog_find(const BodyCatalog *catalog, int entity, int number);

/* How many bodies of the kind there are. */
int body_catalog_count(const BodyCatalog *catalog, int entity);

#endif /* SR_BODY_CATALOG_H */
