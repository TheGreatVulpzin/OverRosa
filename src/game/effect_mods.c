/* The effects that the mods add. A client reads them, and effect_play.c draws them. A server only checks their names (host_refs.c). */
#include "effect_mods.h"

#include "item_mods.h"
#include "mod_files.h"

static EffectCatalog catalog;

int effect_mods_reload(void)
{
    const ModSource *sources;
    const int count = mod_files(&sources);

    return effect_catalog_build(&catalog, sources, count, mod_file_read, NULL);
}

const EffectCatalog *effect_mods_catalog(void)
{
    return &catalog;
}

int effect_mods_find(const char *mod, const char *ref)
{
    return effect_catalog_resolve(&catalog, mod, ref);
}

int effect_mods_item_event(int type, const char *event)
{
    const ItemCatalogEntry *entry = item_mods_entry(type);

    return entry != NULL ? effect_mods_find(entry->mod, entity_look_event(&entry->record.look, event)) : EFFECT_NOT_SET;
}
