/* The body of the humans that the active mods choose (slice S5d of docs/modular.md).
 *
 * The server and the client build it from the same files in the same order, so both see the same numbers. A record says which kind of entity it is
 * for (the key for=: human, item or object), and the bodies of one kind are numbered from 1 in the order of the files. The first body of a kind with
 * default=yes is the default body of the kind. The hit rule of the default body of the humans is the one of the whole server. A packet of appearance (S5d) names a body by this number. Only the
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
    char issues[BODY_CATALOG_ISSUES][MESSAGE_SIZE + 128];
    BodyCatalogEntry entries[BODY_CATALOG_MAX];
} BodyCatalog;

/* Drop the entries and read the sources in order. A source that is not a file of content/ is skipped. A bad record is an issue and takes no
 * place. A record after the last place of the catalog is an issue too. Return the number of entries. */
int body_catalog_build(BodyCatalog *catalog, const ItemSource *sources, int count, ItemReadFn read, void *context);

/* The number of the default body of a kind, or 0 when no record of the kind has default=yes: the entities then keep the model of the game. */
int body_catalog_default(const BodyCatalog *catalog, int entity);

/* The entry with this number (from 1) among the bodies of the kind "entity" (BODY_FOR_HUMAN and so on), or NULL. A number of 0 is the default
 * body of the kind. */
const BodyCatalogEntry *body_catalog_find(const BodyCatalog *catalog, int entity, int number);

/* The number of the body with the key "<mod>:<section>" among the bodies of a kind, or 0. */
int body_catalog_number(const BodyCatalog *catalog, int entity, const char *key);

/* How many bodies of the kind there are. */
int body_catalog_count(const BodyCatalog *catalog, int entity);

#endif /* SR_BODY_CATALOG_H */
