/* The containers of the mods: items that other items go into (container.<key> of a record, mod_containers.h).
 *
 * An item in a container has CONTAINER_SLOT in Item.parent_slot. The numbers below it are the mounts (item_mounts.h), so one item can have both, and
 * a client knows a stored item with no new packet. A stored item is not in Item.children, which has only 8 places for the mounts. The list of the
 * contents is in item_containers.c. A stored item is in the world of the server, but no player sees it. When its container goes away, it falls to
 * the ground.
 *
 * The rules of a container run on the server only. A client knows that a type is a container, if one is open, and what is in it. The briefcase of the game has no
 * record of a mod, so it keeps the rules of the game. */
#ifndef SR_ITEM_CONTAINERS_H
#define SR_ITEM_CONTAINERS_H

#include "mod_containers.h"
#include "sr_types.h"

#define CONTAINER_SLOT 8

/* Read the containers from the catalog of item_mods.c, which calls this after its own reload. */
void item_containers_reload(void);

int item_is_container(int type);
/* Say if the use key opens and closes a container of a type. */
int item_container_has_lid(int type);
/* The slots of a type, or 0. */
int item_container_slots(int type);
/* Say if the item is in a container, and not on a mount. */
int item_is_stored(const Item *it);
/* Say if each rule of the item "parent" lets the item "child" in now. */
int item_container_takes(int parent, int child);

/* ---- the storage of a chest ----
 *
 * A chest is a prop with container.slots. An item cannot be in an object, so each chest has one hidden item of its own, and that one is the container. Its
 * type is CONTENT_ITEM_TYPE_STORAGE and Item.info is the object, so a client knows both with no new packet. No player sees it or takes it. */

void item_storage_reload(void);
/* Return the new item, or -1. */
int item_storage_make(int object);
/* The object of a storage, or -1. */
int item_storage_object(const Item *it);
/* The storage of an object, or -1. */
int item_storage_find(int object);
/* Say if the item is a thing on the ground that a player can take. */
int item_is_loose(const Item *it);

/* ---- the contents ---- */

/* Put a loose item at the end of the contents, with no test, or take a stored one out. */
void item_contents_add(int parent, int child);
void item_contents_remove(int child);
/* The contents in the order in which they went in, from the last one to the first one, or -1. Only the server has this list. */
int item_contents_last(int item);
int item_contents_before(int child);
/* On a client an event says that an item went in. It keeps the order with a number for each item. */
void item_contents_mark(int child);
/* The contents of a container for the screen, the first one first. Return how many there are, at most "most". */
int item_contents_list(int item, int *out, int most);

/* Put a loose item or an item of a hand in a container, or take a stored item out, into an empty hand or with -1 onto the ground. Both items get
 * the event. Return 0 when it does not go. */
int item_store(int parent, int child);
int item_retrieve(int child, int human, int hand);

/* The state of one container. Each change returns 0 when nothing changed. A locked container does not open. */
int item_container_is_open(const Item *it);
int item_container_is_locked(int item);
/* Say if items go in and out now. A client does not know the lock (CONTAINER_HUD_LOCKED). */
int item_container_is_reachable(int item);
int item_container_open(int item, int open);
int item_container_lock(int item, int locked);
/* A new item starts closed. */
void item_container_created(int item);
/* The use key. Return 0 for an item that does not open. */
int item_container_use(int item);

/* What the display knows about a container in a hand, in the 8 bits over the type in Player.hud_inventory: the used slots, or the lock. */
#define CONTAINER_HUD_LOCKED 255
int item_container_hud(int item);

/* What a condition asks. An empty item has no rounds, no magazine and nothing in it. The mass is the one of the item with all that it holds. */
int item_is_empty(int item);
int item_is_full(int item);
float item_whole_mass(int item);

/* What the containers of one player hold between two rounds, with all that is in those things. */
#define SAVED_THINGS_MAX 256
#define SAVED_ROOTS 56
typedef struct SavedThing {
    short type, ammo;
    short parent; /* the place in the list, or -1 - root */
    unsigned char slot, locked; /* "slot" is CONTAINER_SLOT for a stored thing, or a mount */
} SavedThing;

typedef struct SavedContents {
    int count;
    unsigned char locked[SAVED_ROOTS];
    SavedThing things[SAVED_THINGS_MAX];
} SavedContents;

void item_contents_clear(SavedContents *saved);
/* "root" is a number of the caller for the item. "stays" says if a player keeps an item of a type. */
void item_contents_save(SavedContents *saved, int root, int item, int (*stays)(int type));
void item_contents_load(const SavedContents *saved, int root, int item);

#endif /* SR_ITEM_CONTAINERS_H */
