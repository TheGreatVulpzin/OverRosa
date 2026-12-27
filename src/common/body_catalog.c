/* The bodies of the active mods. See body_catalog.h. */
#include "body_catalog.h"

static ModTable table_of(const BodyCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_body;
    table.entries = (void *)catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(BodyCatalogEntry, record);
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int body_catalog_build(BodyCatalog *catalog, const char *text, size_t length)
{
    ModTable table = table_of(catalog);
    int i, bodies = 0;

    mod_table_read(&table, text, length);
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    for (i = 0; i < catalog->count; i++)
        bodies += catalog->entries[i].mod[0] != 0;
    return bodies;
}

const BodyCatalogEntry *body_catalog_find(const BodyCatalog *catalog, int entity, int number)
{
    const BodyCatalogEntry *entry;

    if (catalog == NULL || entity < 1 || entity > BODY_KINDS || number < 0 || number > BODY_PER_KIND)
        return NULL;
    if (number == 0)
        number = body_catalog_default(catalog, entity);
    if (number == 0)
        return NULL;
    entry = &catalog->entries[(entity - 1) * BODY_PER_KIND + number - 1];
    return entry->mod[0] != 0 ? entry : NULL;
}

int body_catalog_count(const BodyCatalog *catalog, int entity)
{
    int number = BODY_PER_KIND;

    while (number > 0 && body_catalog_find(catalog, entity, number) == NULL)
        number--;
    return number;
}

int body_catalog_default(const BodyCatalog *catalog, int entity)
{
    int number;

    for (number = 1; number <= BODY_PER_KIND; number++) {
        const BodyCatalogEntry *entry = body_catalog_find(catalog, entity, number);

        if (entry != NULL && entry->record.is_default)
            return number;
    }
    return 0;
}

int body_catalog_number(const BodyCatalog *catalog, int entity, const char *key)
{
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    ModTable table;
    int at;

    if (catalog == NULL || key == NULL || !mod_ref_split(key, "", mod, name, sizeof mod))
        return 0;
    table = table_of(catalog);
    at = mod_table_find(&table, mod, name);
    return at >= 0 && at / BODY_PER_KIND == entity - 1 ? at % BODY_PER_KIND + 1 : 0;
}
