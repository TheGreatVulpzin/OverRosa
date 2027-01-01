/* The places of an item that hold other items: the magazine of a gun, a sight, a stock (mount.<name> of a record, mod_mounts.h).
 *
 * Each mount of a type has a number. Mount 0 is always the magazine, also for a type of the game with no record. The other mounts follow in the order
 * of the record. An item on a mount has the number in Item.parent_slot, and event 5 of the game carries that field, so the clients know the mount
 * with no new packet. A type with no other mount keeps the rules of the game: one item inside, or up to 5 of cash.
 *
 * An item in a container of a mod has a number past the mounts (item_containers.h).
 *
 * A piece is an item on a mount that is not the magazine. It stays with its item: it goes away with it, and it has no life of its own.
 * A piece cannot hold items, and an item that holds one cannot be a piece. */
#ifndef SR_ITEM_MOUNTS_H
#define SR_ITEM_MOUNTS_H

#include "mod_mounts.h"
#include "sr_runtime.h"

#define MAGAZINE_MOUNT 0

/* Read the mounts from the catalog of item_mods.c, which calls this after its own reload. */
void item_mounts_reload(void);

/* The number of mounts of a type, and at least 1. */
int item_mount_count(int type);
/* The number of a mount, or -1. */
int item_mount_find(int type, const char *name);
/* Say if a mount of the type "parent" takes an item of the type "child". The room does not count. */
int item_mount_takes(int parent, int child, int mount);
/* The first free mount of the item "parent" that takes the item "child", or -1. */
int item_mount_free(int parent, int child);
int item_mount_locked(int type, int mount);

/* The items on the mounts, with -1 for an empty one. This works on a client too: it knows only the parent of each item. */
void item_mounts_read(int item, int on[MOUNTS_MAX]);
/* The magazine of a gun, or -1. Only the server has it at hand. */
int item_magazine(const Item *gun);
/* Say if the item is a piece of another one. */
int item_is_piece(const Item *it);

/* Put "child" at its place on "parent". Return 0 when the game has its own place for it: the magazine of a gun with no mount.magazine. */
int item_mount_place(Item *child, const Item *parent);

/* Put "child" on a mount of "parent", or with -1 on the first free one that takes it. The players hear it, and both items get the event "attach"
 * (the magazine: "load"). Return 0 when no mount takes it. */
int item_attach(int parent, int child, int mount);
/* Take the item off a mount, into a hand of a human that is empty, or with -1 onto the ground. Return 0 for an empty or a locked mount. */
int item_detach(int parent, int mount, int human, int hand);

/* The event of an item that goes on another one or comes off it: attach, detach, load, unload, store or retrieve. The players hear the sound of a
 * magazine, or the effects of a mod for the event. */
void item_mount_tell(int parent, int child, EntityEvent event);

/* Put a loose item on a mount, with no test. */
void item_mount_link(int parent, int child, int mount);
/* Give a new item the items that its mounts start with. */
void item_mounts_fill(int item);
/* Take every item on the mounts out of the world. */
void item_mounts_clear(int item);

/* The pieces that a player keeps between two rounds, as types, for one item. -1 is an empty mount. */
typedef struct SavedPieces {
    short types[MOUNTS_MAX];
} SavedPieces;
void item_pieces_save(int item, SavedPieces *out);
void item_pieces_load(int item, const SavedPieces *saved);

#endif /* SR_ITEM_MOUNTS_H */
