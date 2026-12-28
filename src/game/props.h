/* The props in the world: a crate that the physics moves, a static thing, a door on a hinge and a chest (docs/modular.md, part 5 of step 3).
 *
 * A static prop and a door are fixed: after the solver, props_tick puts each of their points in its place. So they need no bond, and they cannot
 * drift. The points have a very large mass, so nothing pushes them. A door has one free value, the angle on its hinge. While it is not
 * locked, its points have their real mass, and the change of their speed in the solver turns the door.
 *
 * Only the server runs the rules. A client knows a prop by its type, and the state comes in a field of the packet of the vehicles
 * (prop_net_state). */
#ifndef SR_PROPS_H
#define SR_PROPS_H

#include "entity_look.h"
#include "sr_types.h"

int prop_is(int type);
/* Say if the solver does not move the prop: a static one or a door. */
int prop_is_static(int type);
int prop_is_door(int type);

/* A new object. */
void prop_created(int object);
/* The end of the physics of a tick. */
void props_tick(void);

/* "human" is the user of the events of this tick that have no user of their own, such as a damage. */
void prop_set_user(int object, int human);
void prop_event(int object, EntityEvent name);
/* The object goes away. What is in a chest falls to the ground. */
void prop_removed(int object);
void prop_hurt(int object, int damage);
int prop_is_whole(int object);

/* Say if a place is as near to a prop as its use_distance. */
int prop_in_reach(int object, const vec3 *pos);

/* The prop that a human on foot looks at and can use now, or -1. It works on a client too. */
int prop_looked_at(const Human *human);
/* The use key on a prop. */
void prop_use(int object, int human);

/* Each change returns 0 when nothing changed. A locked door does not open. "human" may be -1. */
int prop_open(int object, int open, int human);
int prop_lock(int object, int locked);
int prop_is_open(int object);
int prop_is_locked(int object);

/* The item that holds what is in a chest, or -1 (item_containers.h). */
int prop_storage(int object);
/* Say if items go in and out of the chest now. It works on a client too. */
int prop_storage_is_reachable(int object);

#endif /* SR_PROPS_H */
