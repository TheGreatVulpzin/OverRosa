/* The keys "container.": a thing that other things go into, such as a bag, a case or a safe.
 *
 * An item goes in when each rule of the container says so. The common rules have a key of their own (accepts, rejects, max_mass, max_item_length),
 * and container.condition does the others: container.condition=other.empty. A container can hold a container, up to CONTAINER_LEVELS of them one in
 * the other. The game does these rules in src/game/item_containers.c. The code here has no dependency on the game.
 */
#ifndef SR_MOD_CONTAINERS_H
#define SR_MOD_CONTAINERS_H

#include "mod_condition.h"
#include "mod_keys.h"

/* An item of the game has room for 8 others, with the ones on its mounts. */
#define CONTAINER_SLOTS_MAX 8
#define CONTAINER_LEVELS 4
#define CONTAINER_LIST_MAX 64
#define CONTAINER_LIST_SIZE 512

/* The order of the words of container.nesting. */
typedef enum ContainerNesting { CONTAINER_NESTS, CONTAINER_NESTS_EMPTY, CONTAINER_NESTS_NOT } ContainerNesting;

typedef struct ModContainer {
    int slots; /* 0: not a container */
    char accepts[CONTAINER_LIST_SIZE], rejects[CONTAINER_LIST_SIZE]; /* lists of names. An empty "accepts" takes everything */
    char condition[CONDITION_SIZE]; /* self is the container, other is the item, and user is the player that holds them */
    float max_mass;        /* of all the things in it together. 0: no limit */
    float max_item_length; /* 0: no limit */
    int nesting;           /* ContainerNesting */
    int requires_open;
    int locked;
    char open_model[MOD_REF_SIZE];
} ModContainer;

/* Say what is wrong with the keys of a container next to "mounts" other places. Return 1 with a text in "why", or 0. */
int mod_container_problem(const ModContainer *container, const ModSeen *seen, int mounts, char *why, size_t why_size);

extern const ModKey mod_part_container[10];

#endif /* SR_MOD_CONTAINERS_H */
