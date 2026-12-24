/* The item types that the mods add (slice S3 of docs/modular.md). See item_mods.c. */
#ifndef SR_ITEM_MODS_H
#define SR_ITEM_MODS_H

#include "item_catalog.h"
#include "items.h"

/* Read the item records of the active mods (asset_core) and put them in the item type table, after the base types. The types
 * of an earlier call go away first. A client passes 1: it reads the shared fields only. Return the number of new item types. */
int item_mods_reload(int client);

/* The catalog of the last reload. */
const ItemCatalog *item_mods_catalog(void);

/* The number of "<mod id>:<name>" in the table, or -1. */
int item_mods_find(const char *mod, const char *name);

/* The draw code of a new item type: the number in the registry of models, textures and sounds, or -1 for a type of the base, a
 * type with no such file, or a number that the registry does not hold. */
int item_mods_model(int type);
int item_mods_texture(int type);
/* The picture of the muzzle flash, ITEM_FLASH_NONE, or -1 for the flash of the base. */
#define ITEM_FLASH_NONE (-2)
int item_mods_flash(int type);
int item_mods_sound_fire(int type);
int item_mods_sound_reload(int type);

/* The place of an item in the item that holds it, in the axes of the holder, or NULL for a type of the base. */
const vec3 *item_mods_mount(int type);

/* The type of the gun that a sound of a magazine at this place belongs to: the nearest gun in a hand, or -1 with no gun near. */
int item_mods_reload_gun(const vec3 *place);

#endif /* SR_ITEM_MODS_H */
