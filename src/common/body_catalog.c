/* The body of the humans that the active mods choose. See body_catalog.h. */
#include "body_catalog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "content_file.h"

static void note(BodyCatalog *catalog, const char *mod, const char *file, const char *text)
{
    if (catalog->issue_count < BODY_CATALOG_ISSUES)
        snprintf(catalog->issues[catalog->issue_count], sizeof catalog->issues[0], "mod %s, %s: %s", mod, file, text);
    catalog->issue_count++;
}

int body_catalog_build(BodyCatalog *catalog, const ItemSource *sources, int count, ItemReadFn read, void *context)
{
    BodyRecord *records = (BodyRecord *)calloc(BODY_FILE_MAX_SECTIONS, sizeof *records);
    char *text = (char *)malloc(ITEM_FILE_MAX_BYTES + 1), *filtered = (char *)malloc(ITEM_FILE_MAX_BYTES + 1);
    int s;

    memset(catalog, 0, sizeof *catalog);
    if (sources == NULL || count <= 0 || read == NULL || records == NULL || text == NULL || filtered == NULL) {
        free(records);
        free(text);
        free(filtered);
        return 0;
    }
    for (s = 0; s < count; s++) {
        BodyIssue issues[BODY_CATALOG_ISSUES];
        BodyParse parse;
        int length, sections, added, r, k;

        if (!sources[s].content)
            continue;
        length = read(context, sources[s].file, text, ITEM_FILE_MAX_BYTES);
        if (length < 0) {
            note(catalog, sources[s].mod, sources[s].file, "the file cannot be read");
            continue;
        }
        length = content_filter(text, (size_t)length, CONTENT_TYPE_BODY, filtered, ITEM_FILE_MAX_BYTES + 1, &sections, NULL);
        if (length < 0) {
            note(catalog, sources[s].mod, sources[s].file, "the file is too long");
            continue;
        }
        if (sections == 0)
            continue;
        memset(&parse, 0, sizeof parse);
        parse.records = records;
        parse.max = BODY_FILE_MAX_SECTIONS;
        parse.issues = issues;
        parse.max_issues = BODY_CATALOG_ISSUES;
        added = body_records_parse(&parse, filtered, (size_t)length);
        if (added < 0) {
            note(catalog, sources[s].mod, sources[s].file, "the file is too long");
            continue;
        }
        for (k = 0; k < parse.issue_count && k < BODY_CATALOG_ISSUES; k++) {
            char why[BODY_ISSUE_TEXT_SIZE + BODY_RECORD_NAME_SIZE + 24];

            snprintf(why, sizeof why, "line %d, section %s: %s", issues[k].line, issues[k].section, issues[k].text);
            note(catalog, sources[s].mod, sources[s].file, why);
        }
        for (r = 0; r < added; r++) {
            if (catalog->count >= BODY_CATALOG_MAX || body_catalog_count(catalog, records[r].entity) >= BODY_PER_KIND) {
                note(catalog, sources[s].mod, sources[s].file, "too many body records");
                break;
            }
            if (records[r].is_default && body_catalog_default(catalog, records[r].entity) != 0) {
                note(catalog, sources[s].mod, sources[s].file, "another body has default=yes already, so this one is not the default");
                records[r].is_default = 0;
            }
            snprintf(catalog->entries[catalog->count].mod, sizeof catalog->entries[0].mod, "%s", sources[s].mod);
            catalog->entries[catalog->count].record = records[r];
            catalog->count++;
        }
    }
    free(records);
    free(text);
    free(filtered);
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
