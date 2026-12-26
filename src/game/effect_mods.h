/* The effects that the mods add (the records with type=effect). See effect_mods.c. */
#ifndef SR_EFFECT_MODS_H
#define SR_EFFECT_MODS_H

#include "effect_catalog.h"

/* Read the effects of the active mods. The effects of an earlier call go away first. Return the number of effects. */
int effect_mods_reload(void);

/* The catalog of the last reload. */
const EffectCatalog *effect_mods_catalog(void);

/* The number of the effect that a text names. A name with no mod id is an effect of "mod". A text that is NULL or empty, or that names no
 * effect, gives EFFECT_NOT_SET. */
int effect_mods_find(const char *mod, const char *ref);

/* The effect of an event of an item type. A type of the base gives EFFECT_NOT_SET. */
int effect_mods_item_event(int type, const char *event);
/* The effect of an event of a bullet type. */
int effect_mods_bullet_event(int bullet, const char *event);

#endif /* SR_EFFECT_MODS_H */
