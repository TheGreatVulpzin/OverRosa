/* The records of item types: the sections of content/<file>.ini with type=item (slice S3 of docs/modular.md). The rows of the keys are in
 * item_records.c and mod_parts.c. The code has no dependency on the game. */
#ifndef SR_ITEM_RECORDS_H
#define SR_ITEM_RECORDS_H

#include "mod_parts.h"
#include "mod_records.h"

#define ITEM_FITS_MAX 16
#define ITEM_FITS_SIZE 256

typedef enum ItemHold { ITEM_HOLD_RIFLE, ITEM_HOLD_PISTOL } ItemHold;

typedef struct ItemRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE]; /* the name that the player reads */
    float mass;
    float size[3];
    /* The names of the files in the registries. An empty text means that the record has none. */
    char model[MOD_NAME_SIZE];
    char texture[MOD_NAME_SIZE];
    int hold_type; /* ItemHold */
    int ammo;
    /* The item types that this item goes into (a magazine in a gun), as a list of names. The game resolves them. */
    char fits_in[ITEM_FITS_SIZE];
    ModGun gun;
    /* The game reads these points: grip (the right hand holds it), muzzle (the end of the barrel) and magazine (the center of the magazine in a
     * gun). It plays these events of a gun: fire, load, unload, hit_wall, hit_body, hit_metal. */
    EntityLook look;
    ModSale sale;
} ItemRecord;

extern const ModType mod_type_item;

#endif /* SR_ITEM_RECORDS_H */
