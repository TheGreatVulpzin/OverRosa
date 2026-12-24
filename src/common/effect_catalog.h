/* The catalog of the effects of the active mods. The server and the client build it from the same files in the same order, so a number names
 * the same effect on both sides. The code has no dependency on the game. */
#ifndef SR_EFFECT_CATALOG_H
#define SR_EFFECT_CATALOG_H

#include "effect_records.h"

/* The number of an effect of a mod is its place in the catalog. The effects of the base game come after the last of them. */
#define EFFECT_NOT_SET (-1) /* nothing names an effect, so the base game shows its own */
#define EFFECT_NONE (-2)    /* the name is "none": nothing shows */
#define EFFECT_BASE_FIRST EFFECT_CATALOG_MAX

/* The order of the names of MOD_TARGET_EFFECT (mod_names.c). */
typedef enum BaseEffect {
    BASE_FLASH,       /* the muzzle flash */
    BASE_CASING,      /* a casing flies out of the gun */
    BASE_SHOT_RIFLE,  /* the three sounds of a shot */
    BASE_SHOT_SMG,
    BASE_SHOT_MAGNUM,
    BASE_MAGAZINE,    /* the sound of a magazine */
    BASE_CASING_LAND, /* the sound of a casing on the ground */
    BASE_HIT_WALL,    /* all that a bullet does on a wall: a mark, a sound and debris */
    BASE_HIT_BODY,    /* a sound and blood */
    BASE_HIT_METAL,   /* a sound and sparks */
    BASE_EFFECT_COUNT
} BaseEffect;

typedef struct EffectCatalogEntry {
    char mod[MOD_NAME_SIZE];
    EffectRecord record;
} EffectCatalogEntry;

typedef struct EffectCatalog {
    int count;
    int full; /* 1: there were too many records, so the catalog took none */
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    EffectCatalogEntry entries[EFFECT_CATALOG_MAX];
} EffectCatalog;

/* Drop the entries and read the sections with type=effect of the files of content/, in order. A bad record, a name that comes twice in a mod
 * and a record past the room are issues and take no place. Return the number of entries. */
int effect_catalog_build(EffectCatalog *catalog, const ModSource *sources, int count, ModReadFn read, void *context);

/* The number of an effect of a mod (no case), or -1. */
int effect_catalog_find(const EffectCatalog *catalog, const char *mod, const char *name);

/* The number of the effect that a text names. A name with no mod id is an effect of "mod", and the prefix "overrosa:" names an effect of the base
 * game. A text that is NULL or empty, or that names no effect, gives EFFECT_NOT_SET. */
int effect_catalog_resolve(const EffectCatalog *catalog, const char *mod, const char *ref);

#endif /* SR_EFFECT_CATALOG_H */
