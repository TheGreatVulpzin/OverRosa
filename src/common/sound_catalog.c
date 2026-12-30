/* The catalog of the sounds of the active mods. See sound_catalog.h. */
#include "sound_catalog.h"

static ModTable table_of(const SoundCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_sound;
    table.entries = (void *)catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(SoundCatalogEntry, record);
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int sound_catalog_build(SoundCatalog *catalog, const char *text, size_t length)
{
    ModTable table = table_of(catalog);

    mod_table_read(&table, text, length);
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

int sound_catalog_find(const SoundCatalog *catalog, const char *mod, const char *name)
{
    const ModTable table = table_of(catalog);

    return mod_table_find(&table, mod, name);
}

const SoundCatalogEntry *sound_catalog_entry(const SoundCatalog *catalog, int place)
{
    return place >= 0 && place < catalog->count && catalog->entries[place].mod[0] != 0 ? &catalog->entries[place] : NULL;
}
