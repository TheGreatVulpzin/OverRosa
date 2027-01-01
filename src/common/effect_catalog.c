/* The catalog of the effects of the active mods. See effect_catalog.h. */
#include "effect_catalog.h"

#include <stdio.h>
#include <string.h>

static ModTable table_of(const EffectCatalog *catalog)
{
    ModTable table = {0};

    table.type = &mod_type_effect;
    table.entries = (void *)catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(EffectCatalogEntry, record);
    table.count = catalog->count;
    table.issues = (void *)catalog->issues;
    return table;
}

int effect_catalog_build(EffectCatalog *catalog, const char *text, size_t length)
{
    ModTable table = table_of(catalog);

    mod_table_read(&table, text, length);
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    sound_catalog_build(&catalog->sounds, text, length);
    return catalog->count;
}

int effect_catalog_find(const EffectCatalog *catalog, const char *mod, const char *name)
{
    const ModTable table = table_of(catalog);

    return mod_table_find(&table, mod, name);
}

int effect_catalog_resolve(const EffectCatalog *catalog, const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    int base, found;

    if (ref == NULL || ref[0] == 0 || !mod_ref_split(ref, mod, other, name, sizeof other))
        return EFFECT_NOT_SET;
    if (strcmp(ref, MOD_NONE) == 0)
        return EFFECT_NONE;
    if (strcmp(other, MOD_GAME) != 0) {
        found = effect_catalog_find(catalog, other, name);
        if (found >= 0)
            return found;
        found = sound_catalog_find(&catalog->sounds, other, name);
        return found >= 0 ? EFFECT_SOUND_FIRST + found : EFFECT_NOT_SET;
    }
    base = mod_game_find(MOD_TARGET_EFFECT, name);
    return base >= 0 ? EFFECT_BASE_FIRST + base : EFFECT_NOT_SET;
}

static int has_effect(const EffectCatalog *catalog, int effect)
{
    return effect >= 0 && effect < catalog->count && catalog->entries[effect].mod[0] != 0;
}

int effect_catalog_to_wire(const EffectCatalog *catalog, int effect)
{
    if (effect >= EFFECT_BASE_FIRST && effect < EFFECT_BASE_FIRST + BASE_EFFECT_COUNT)
        return effect - EFFECT_BASE_FIRST;
    if (sound_catalog_entry(&catalog->sounds, effect - EFFECT_SOUND_FIRST) != NULL)
        return SOUND_WIRE_MODS + effect - EFFECT_SOUND_FIRST;
    return has_effect(catalog, effect) ? EFFECT_WIRE_MODS + effect : -1;
}

int effect_catalog_from_wire(const EffectCatalog *catalog, int number)
{
    if (number >= 0 && number < BASE_EFFECT_COUNT)
        return EFFECT_BASE_FIRST + number;
    if (sound_catalog_entry(&catalog->sounds, number - SOUND_WIRE_MODS) != NULL)
        return EFFECT_SOUND_FIRST + number - SOUND_WIRE_MODS;
    return has_effect(catalog, number - EFFECT_WIRE_MODS) ? number - EFFECT_WIRE_MODS : EFFECT_NOT_SET;
}

int effect_catalog_key(const EffectCatalog *catalog, int effect, char *out, size_t size)
{
    const SoundCatalogEntry *sound = sound_catalog_entry(&catalog->sounds, effect - EFFECT_SOUND_FIRST);
    const char *mod, *name;
    int length;

    if (effect >= EFFECT_BASE_FIRST && effect < EFFECT_BASE_FIRST + BASE_EFFECT_COUNT) {
        mod = MOD_GAME;
        name = mod_game_name(MOD_TARGET_EFFECT, effect - EFFECT_BASE_FIRST);
    } else if (has_effect(catalog, effect)) {
        mod = catalog->entries[effect].mod;
        name = catalog->entries[effect].record.name;
    } else if (sound != NULL) {
        mod = sound->mod;
        name = sound->record.name;
    } else {
        return 0;
    }
    length = snprintf(out, size, "%s:%s", mod, name);
    return length > 0 && (size_t)length < size;
}
