/* The records of item types: the sections of content/<file>.ini with type=item (slice S3 of docs/modular.md). The rows of the keys are in
 * item_records.c and mod_parts.c. The code has no dependency on the game. */
#ifndef SR_ITEM_RECORDS_H
#define SR_ITEM_RECORDS_H

#include "mod_containers.h"
#include "mod_mounts.h"
#include "mod_parts.h"
#include "mod_records.h"
#include "mod_states.h"

#define ITEM_FITS_MAX 16
#define ITEM_FITS_SIZE 512

typedef enum ItemHold { ITEM_HOLD_RIFLE, ITEM_HOLD_PISTOL } ItemHold;

typedef struct ItemRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE]; /* the name that the player reads */
    float mass;
    float size[3];
    /* The names of the files in the registries. An empty text means that the record has none. */
    char model[MOD_REF_SIZE];
    char texture[MOD_REF_SIZE];
    int hold_type; /* ItemHold */
    int ammo;
    int keep_when_empty; /* 1: an item with no use left stays */
    /* The item types that this item goes into (a magazine in a gun), as a list of names. The game resolves them. */
    char fits_in[ITEM_FITS_SIZE];
    char fits_mount[MOD_WORD_SIZE]; /* the mount of the things in fits_in */
    int slot_size; /* the places that it takes in a container */
    ModGun gun;
    ModMounts mounts;
    ModAttachment attachment;
    ModContainer container;
    ModPhone phone;
    ModLockKey key;
    ModMoney money;
    /* The game reads the points grip (the right hand holds it) and muzzle (the end of the barrel). The events are in docs/mod-keys.md (section 5). */
    EntityLook look;
    LookLoops loops;
    ModStates states;
    ModSale sale;
} ItemRecord;

extern const ModType mod_type_item;

#endif /* SR_ITEM_RECORDS_H */
