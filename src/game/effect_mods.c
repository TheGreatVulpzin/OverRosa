/* The effects that the mods add. A client reads them, and effect_play.c draws them. A server only checks their names (host_refs.c). */
#include "effect_mods.h"

#include <stdio.h>

#include "item_mods.h"
#include "vehicle_mods.h"

#define SOURCES_MAX 2048

static EffectCatalog catalog;

static int read_file(void *context, const char *file, char *buffer, size_t size)
{
    FILE *f = fopen(file, "rb");
    size_t n;

    (void)context;
    if (f == NULL)
        return -1;
    n = fread(buffer, 1, size + 1, f);
    fclose(f);
    return n > size ? -1 : (int)n;
}

int effect_mods_reload(void)
{
    static ItemSource sources[SOURCES_MAX];

    return effect_catalog_build(&catalog, sources, vehicle_mods_sources(sources, SOURCES_MAX), read_file, NULL);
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
