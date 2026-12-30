/* The effects of the game and of the mods. A client reads them, and effect_play.c draws them. A server only checks their names (host_refs.c). */
#include "effect_mods.h"

#include <stdlib.h>

#include "item_mods.h"
#include "record_table.h"

static EffectCatalog catalog;

int effect_mods_reload(void)
{
    unsigned char changed[EFFECT_GAME_COUNT];
    ModTable table = effect_catalog_table(&catalog);

    free(record_table_read(&table, sizeof catalog.entries[0], changed));
    catalog.count = table.count;
    catalog.issue_count = table.issue_count;
    return catalog.count;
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
