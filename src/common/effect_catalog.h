/* The catalog of the effects of the active mods. The server and the client read it from the same records file (mod_build.h), so a number
 * names the same effect on both sides. The code has no dependency on the game. */
#ifndef SR_EFFECT_CATALOG_H
#define SR_EFFECT_CATALOG_H

#include "effect_records.h"
#include "sound_catalog.h"

/* The number of an effect of a mod is its place in the catalog. The effects of the base game come after the last of them, and then the sounds: a sound
 * can play where an effect can. */
#define EFFECT_NOT_SET (-1) /* nothing names an effect, so the base game shows its own */
#define EFFECT_NONE (-2)    /* the name is "none": nothing shows */
#define EFFECT_BASE_FIRST EFFECT_CATALOG_MAX
#define EFFECT_SOUND_FIRST (EFFECT_BASE_FIRST + EFFECT_WIRE_MODS)

typedef struct EffectCatalogEntry {
    char mod[MOD_NAME_SIZE];
    EffectRecord record;
} EffectCatalogEntry;

typedef struct EffectCatalog {
    int count; /* one more than the last place with a record. An entry with an empty "mod" holds nothing */
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    EffectCatalogEntry entries[EFFECT_CATALOG_MAX];
    SoundCatalog sounds;
} EffectCatalog;

/* Drop the entries and read a records file (mod_table_read). No text gives an empty catalog. Return "count". */
int effect_catalog_build(EffectCatalog *catalog, const char *text, size_t length);

/* The number of an effect of a mod (no case), or -1. */
int effect_catalog_find(const EffectCatalog *catalog, const char *mod, const char *name);

/* The number of the effect or the sound that a text names. An effect wins over a sound with the same name. A name with no mod id is an effect of "mod", and the prefix "overrosa:" names an effect of the base
 * game. A text that is NULL or empty, or that names no effect, gives EFFECT_NOT_SET. */
int effect_catalog_resolve(const EffectCatalog *catalog, const char *mod, const char *ref);

/* The number of an effect in a packet: the effects of the game from 0, and then the ones of the mods from EFFECT_WIRE_MODS, and the
 * sounds of the mods from SOUND_WIRE_MODS. They are the numbers of the records file, and they stay when EFFECT_CATALOG_MAX changes. Return -1 for a number that is no effect. */
int effect_catalog_to_wire(const EffectCatalog *catalog, int effect);
/* The other way. An effect that this side does not have gives EFFECT_NOT_SET. */
int effect_catalog_from_wire(const EffectCatalog *catalog, int number);

/* The full name of an effect, "<mod>:<name>" or "overrosa:<name>". Return 0 when the number is no effect or the room is too small. */
int effect_catalog_key(const EffectCatalog *catalog, int effect, char *out, size_t size);

#endif /* SR_EFFECT_CATALOG_H */
