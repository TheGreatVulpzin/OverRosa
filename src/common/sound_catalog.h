/* The catalog of the sounds of the active mods. The effect catalog holds it (effect_catalog.h), because an event can name a sound or an effect. */
#ifndef SR_SOUND_CATALOG_H
#define SR_SOUND_CATALOG_H

#include "sound_records.h"

typedef struct SoundCatalogEntry {
    char mod[MOD_NAME_SIZE];
    SoundRecord record;
} SoundCatalogEntry;

typedef struct SoundCatalog {
    int count; /* one more than the last place with a record. An entry with an empty "mod" holds nothing */
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    SoundCatalogEntry entries[SOUND_CATALOG_MAX];
} SoundCatalog;

/* Drop the entries and read a records file (mod_table_read). No text gives an empty catalog. Return "count". */
int sound_catalog_build(SoundCatalog *catalog, const char *text, size_t length);

/* The place of a sound of a mod (no case), or -1. */
int sound_catalog_find(const SoundCatalog *catalog, const char *mod, const char *name);

/* The entry of a place, or NULL when it holds nothing. */
const SoundCatalogEntry *sound_catalog_entry(const SoundCatalog *catalog, int place);

#endif /* SR_SOUND_CATALOG_H */
