/* The catalog of the effects of the active mods. See effect_catalog.h. */
#include "effect_catalog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "content_file.h"

static const char *const base_names[BASE_EFFECT_COUNT] = {
    "flash", "casing", "shot_rifle", "shot_smg", "shot_magnum", "magazine", "casing_land", "hit_wall", "hit_body", "hit_metal",
};

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int equal_no_case(const char *a, const char *b)
{
    for (; *a != 0 && lower((unsigned char)*a) == lower((unsigned char)*b); a++, b++)
        ;
    return lower((unsigned char)*a) == lower((unsigned char)*b);
}

static void note(EffectCatalog *catalog, const ItemSource *source, const char *text)
{
    if (catalog->issue_count < EFFECT_CATALOG_ISSUES)
        message_file(catalog->issues[catalog->issue_count], sizeof catalog->issues[0], source->mod, source->file, text);
    catalog->issue_count++;
}

/* Add the effects of one file. "records" has room for one file. */
static void add_file(EffectCatalog *catalog, const ItemSource *source, const char *text, size_t length, EffectRecord *records)
{
    ItemIssue issues[4];
    EffectParse parse = {0};
    int added, i;

    parse.records = records;
    parse.max = EFFECT_FILE_MAX_SECTIONS;
    parse.issues = issues;
    parse.max_issues = 4;
    added = effect_records_parse(&parse, text, length);
    for (i = 0; i < parse.issue_count; i++) {
        char why[ITEM_ISSUE_TEXT_SIZE + ITEM_RECORD_NAME_SIZE + 24];

        message_line(why, sizeof why, issues[i].line, issues[i].section, issues[i].text);
        note(catalog, source, why);
    }
    for (i = 0; i < added; i++) {
        if (effect_catalog_find(catalog, source->mod, records[i].name) >= 0) {
            note(catalog, source, "duplicate section name in this mod");
        } else if (catalog->count >= EFFECT_CATALOG_MAX) {
            note(catalog, source, "too many effects");
            return;
        } else {
            EffectCatalogEntry *entry = &catalog->entries[catalog->count++];

            snprintf(entry->mod, sizeof entry->mod, "%s", source->mod);
            entry->record = records[i];
        }
    }
}

int effect_catalog_build(EffectCatalog *catalog, const ItemSource *sources, int count, ItemReadFn read, void *context)
{
    EffectRecord *records = (EffectRecord *)malloc(EFFECT_FILE_MAX_SECTIONS * sizeof *records);
    char *text = (char *)malloc(ITEM_FILE_MAX_BYTES + 1), *filtered = (char *)malloc(ITEM_FILE_MAX_BYTES + 1);
    int s;

    memset(catalog, 0, sizeof *catalog);
    for (s = 0; s < count && records != NULL && text != NULL && filtered != NULL; s++) {
        int length, sections = 0;

        if (!sources[s].content)
            continue;
        length = read(context, sources[s].file, text, ITEM_FILE_MAX_BYTES);
        if (length >= 0)
            length = content_filter(text, (size_t)length, CONTENT_TYPE_EFFECT, filtered, ITEM_FILE_MAX_BYTES + 1, &sections, NULL);
        if (length < 0)
            note(catalog, &sources[s], "cannot read file");
        else if (sections > 0)
            add_file(catalog, &sources[s], filtered, (size_t)length, records);
    }
    free(records);
    free(text);
    free(filtered);
    return catalog->count;
}

int effect_catalog_find(const EffectCatalog *catalog, const char *mod, const char *name)
{
    int i;

    for (i = 0; i < catalog->count; i++)
        if (equal_no_case(catalog->entries[i].mod, mod) && equal_no_case(catalog->entries[i].record.name, name))
            return i;
    return -1;
}

const char *effect_base_name(int number)
{
    return base_names[number];
}

int effect_catalog_resolve(const EffectCatalog *catalog, const char *mod, const char *ref)
{
    const char *colon;
    char other[ITEM_RECORD_NAME_SIZE];
    size_t n;
    int i;

    if (ref == NULL || ref[0] == 0)
        return EFFECT_NOT_SET;
    if (strcmp(ref, LOOK_REF_NONE) == 0)
        return EFFECT_NONE;
    colon = strchr(ref, ':');
    if (colon == NULL)
        return effect_catalog_find(catalog, mod, ref);
    n = (size_t)(colon - ref);
    if (n >= sizeof other)
        return EFFECT_NOT_SET;
    memcpy(other, ref, n);
    other[n] = 0;
    if (strcmp(other, LOOK_BASE_MOD) != 0)
        return effect_catalog_find(catalog, other, colon + 1);
    for (i = 0; i < BASE_EFFECT_COUNT; i++)
        if (strcmp(base_names[i], colon + 1) == 0)
            return EFFECT_BASE_FIRST + i;
    return EFFECT_NOT_SET;
}
