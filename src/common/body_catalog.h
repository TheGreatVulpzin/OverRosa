/* The body of the humans that the active mods choose (slice S5d of docs/modular.md).
 *
 * The server and the client build it from the same files in the same order, so both see the same first record. The first version has one body
 * for the whole server: the first good record of the first mod that has one. A later record is kept for a body for each human. Only the files
 * of content/ hold bodies. The code has no dependency on the game.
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

/* The first entry, or NULL when no mod chooses a body. */
const BodyCatalogEntry *body_catalog_first(const BodyCatalog *catalog);

#endif /* SR_BODY_CATALOG_H */
