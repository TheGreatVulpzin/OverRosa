/* The containers of the mods: items that other items go into (container.<key> of a record, mod_containers.h).
 *
 * An item in a container has a place from CONTAINER_FIRST in Item.parent_slot. The numbers below it are the mounts (item_mounts.h), so one item can
 * have both, and a client knows a stored item with no new packet. A stored item is in the world of the server, but no player sees it. When its
 * container goes away, it falls to the ground.
 *
 * The rules of a container run on the server only. A client knows that a type is a container, and if one is open. The briefcase of the game has no
 * record of a mod, so it keeps the rules of the game. */
#ifndef SR_ITEM_CONTAINERS_H
#define SR_ITEM_CONTAINERS_H

#include "mod_containers.h"
#include "sr_types.h"

#define CONTAINER_FIRST 8

/* Read the containers from the catalog of item_mods.c, which calls this after its own reload. */
void item_containers_reload(void);

int item_is_container(int type);
/* Say if the item is in a container, and not on a mount. */
int item_is_stored(const Item *it);
/* The free place of the item "parent" for the item "child", or -1 when a rule says no. */
int item_container_place(int parent, int child);

/* Put a loose item or an item of a hand in a container, or take a stored item out, into an empty hand or with -1 onto the ground. Both items get
 * the event. Return 0 when it does not go. */
int item_store(int parent, int child);
int item_retrieve(int child, int human, int hand);

/* The state of one container. Each change returns 0 when nothing changed. A locked container does not open. */
int item_container_is_open(const Item *it);
int item_container_is_locked(int item);
int item_container_open(int item, int open);
int item_container_lock(int item, int locked);
/* A new item starts closed. */
void item_container_created(int item);
/* The use key. Return 0 for an item that does not open. */
int item_container_use(int item);

/* What a condition asks. An empty item has no rounds, no magazine and nothing in it. The mass is the one of the item with all that it holds. */
int item_is_empty(int item);
int item_is_full(int item);
float item_whole_mass(int item);

/* What the containers of one player hold between two rounds, with all that is in those things. */
#define SAVED_THINGS_MAX 64
#define SAVED_ROOTS 56
typedef struct SavedThing {
    short type, ammo;
    short parent; /* the place in the list, or -1 - root */
    unsigned char slot, locked;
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
