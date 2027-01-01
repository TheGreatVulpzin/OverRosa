/* The fights as a client sees them, for the condition "combat" of a sound. See combat_view.c. */
#ifndef SR_CLIENT_COMBAT_VIEW_H
#define SR_CLIENT_COMBAT_VIEW_H

#include "sr_types.h"

#ifdef SR_OVERROSA_TABLES

/* Forget all the fights, for a new game. */
void combat_view_clear(void);

/* An item shot. "vel" is the way of the bullet in one tick. */
void combat_view_shot(int item, const vec3 *pos, const vec3 *vel);
/* A bullet of the human "shooter" (-1 for one that nobody knows) hit a body at a place. */
void combat_view_hit(int shooter, const vec3 *pos);
/* An effect that shakes the camera is an explosion. "range" is how far it shakes. */
void combat_view_blast(const vec3 *pos, float range);

/* From 0 to 100. A number that is no human gives 0. */
float combat_view_level(int human);
/* One tick. Call it after the events of the tick. */
void combat_view_tick(void);

#else

static __inline void combat_view_clear(void) {}
static __inline void combat_view_shot(int item, const vec3 *pos, const vec3 *vel) { (void)item; (void)pos; (void)vel; }
static __inline void combat_view_hit(int shooter, const vec3 *pos) { (void)shooter; (void)pos; }
static __inline void combat_view_blast(const vec3 *pos, float range) { (void)pos; (void)range; }
static __inline float combat_view_level(int human) { (void)human; return 0.0f; }
static __inline void combat_view_tick(void) {}

#endif

#endif /* SR_CLIENT_COMBAT_VIEW_H */
