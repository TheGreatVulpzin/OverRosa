/* The effects that the mods add. A client reads them, and effect_play.c draws them. A server only checks their names (host_refs.c). */
#include "effect_mods.h"

#include "item_mods.h"
#include "mod_files.h"

static EffectCatalog catalog;

int effect_mods_reload(void)
{
    size_t length;
    const char *text = mod_files_records(&length);

    return effect_catalog_build(&catalog, text, length);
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

int effect_mods_bullet_event(int bullet, const char *event)
{
    const BulletCatalog *bullets = item_mods_bullets();
    const int place = mod_type_place(&mod_type_bullet, bullet);
    const BulletCatalogEntry *entry = place >= 0 ? &bullets->entries[place] : NULL;

    return entry != NULL && entry->mod[0] != 0 ? effect_mods_find(entry->mod, entity_look_event(&entry->record.look, event)) : EFFECT_NOT_SET;
}
