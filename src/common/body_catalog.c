/* The body of the humans that the active mods choose. See body_catalog.h. */
#include "body_catalog.h"

#include <stdio.h>
#include <string.h>

/* The rules between the bodies: the room of each kind, and one default body for each kind. */
static int accept(const ModTable *table, void *data, char *why, size_t why_size)
{
    const BodyCatalogEntry *entries = table->entries;
    BodyRecord *record = data;
    int i, same = 0, defaults = 0;

    for (i = 0; i < table->count; i++)
        if (entries[i].record.entity == record->entity) {
            same++;
            defaults += entries[i].record.is_default;
        }
    if (same >= BODY_PER_KIND) {
        snprintf(why, why_size, "too many body records");
        return 0;
    }
    if (record->is_default && defaults > 0) {
        snprintf(why, why_size, "another body already has default=yes, ignoring this one");
        record->is_default = 0;
    }
    return 1;
}

int body_catalog_build(BodyCatalog *catalog, const ModSource *sources, int count, ModReadFn read, void *context)
{
    ModTable table = {0};

    table.type = &mod_type_body;
    table.entries = catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(BodyCatalogEntry, record);
    table.max = BODY_CATALOG_MAX;
    table.issues = catalog->issues;
    table.accept = accept;
    mod_table_load(&table, sources, count, read, context, 1);
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

const BodyCatalogEntry *body_catalog_find(const BodyCatalog *catalog, int entity, int number)
{
    int i, seen = 0;

    if (catalog == NULL || number < 0)
        return NULL;
    if (number == 0)
        number = body_catalog_default(catalog, entity);
    if (number == 0)
        return NULL;
    for (i = 0; i < catalog->count; i++)
        if (catalog->entries[i].record.entity == entity && ++seen == number)
            return &catalog->entries[i];
    return NULL;
}

int body_catalog_count(const BodyCatalog *catalog, int entity)
{
    int i, n = 0;

    if (catalog == NULL)
        return 0;
    for (i = 0; i < catalog->count; i++)
        if (catalog->entries[i].record.entity == entity)
            n++;
    return n;
}

int body_catalog_default(const BodyCatalog *catalog, int entity)
{
    int i, number = 0;

    for (i = 0; catalog != NULL && i < catalog->count; i++)
        if (catalog->entries[i].record.entity == entity) {
            number++;
            if (catalog->entries[i].record.is_default)
                return number;
        }
    return 0;
}

int body_catalog_number(const BodyCatalog *catalog, int entity, const char *key)
{
    const char *colon = key != NULL ? strchr(key, ':') : NULL;
    int i, number = 0;

    for (i = 0; colon != NULL && catalog != NULL && i < catalog->count; i++) {
        const BodyCatalogEntry *e = &catalog->entries[i];

        if (e->record.entity != entity)
            continue;
        number++;
        if (strlen(e->mod) == (size_t)(colon - key) && !strncmp(e->mod, key, (size_t)(colon - key)) && !strcmp(e->record.name, colon + 1))
            return number;
    }
    return 0;
}
