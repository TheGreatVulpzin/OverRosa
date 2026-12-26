/* The item types that the mods add (slice S3 of docs/modular.md). See item_mods.c. */
#ifndef SR_ITEM_MODS_H
#define SR_ITEM_MODS_H

#include "bullet_catalog.h"
#include "item_catalog.h"
#include "items.h"

/* Read the item records of the active mods (asset_core) and put them in the item type table, after the base types. The types
 * of an earlier call go away first. Return the number of new item types. */
int item_mods_reload(void);

/* The catalog of the last reload. */
const ItemCatalog *item_mods_catalog(void);
const BulletCatalog *item_mods_bullets(void);

/* The number of "<mod id>:<name>" in the table, or -1. */
int item_mods_find(const char *mod, const char *name);

/* The draw code of an item type with a record: the number in the registry of models and textures, or -1 for a type with no record, a
 * type with no such file, or a number that the registry does not hold. */
int item_mods_model(int type);
int item_mods_texture(int type);

/* The record of an item type and the id of its mod, or NULL. A type of the base has a record only when a patch changed it, and its mod is "overrosa". */
const ItemCatalogEntry *item_mods_entry(int type);

/* The place of the magazine in a gun, in the axes of the gun (point.magazine), or NULL for a gun that uses the place of the base. */
const vec3 *item_mods_magazine(int type);

/* The item index of the gun that a sound of a magazine at this place belongs to: the nearest gun in a hand, or -1 with no gun near. */
int item_mods_reload_gun(const vec3 *place);

#endif /* SR_ITEM_MODS_H */
