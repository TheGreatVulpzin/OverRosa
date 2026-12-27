/* The people. See humans.c. */
#ifndef SR_HUMANS_H
#define SR_HUMANS_H

#include <stdint.h>

#include "sr_types.h"

void humansimulation(void);
/* The end of a search over the objects: 1024, or the place after the last object in use when that is higher. humansimulation
 * sets it in each tick. */
extern int object_search_end;

/* human_body.c */
void deletehuman(uint32_t human);
void human_applydamage(int human, int damage, const vec3 *hit, const vec3 *force);
int createjointbond(int human, int bone_a, int target, const vec3 *pos);
void human_createmuscleball(int human, int parent, int bone, const vec3 *pos);
void human_buildmuscles(int human);
void setitempositionhuman(int item, int human);
void setupbody(void);
int createhuman(float *pos, float *rot, int player);
/* The most humans that the server uses now: SR_HUMAN_NARROW, or SR_HUMAN_CAPACITY when every peer is wide
 * (net/server.c, update_human_limit). */
extern int sr_human_limit;

/* human_pose.c */
void human_calculatelegangles(int human);
void human_collisionhuman(int human);

/* human_items.c */
void human_itemsimulation(int human);
/* A client chose an item of a container that the human has in a hand. It goes to the other hand. */
void human_take_stored(int human, int container, int item);

/* human_arms.c */
void human_calculatearmangles(int human);
void human_calcarmtorque(int human);

#endif /* SR_HUMANS_H */
