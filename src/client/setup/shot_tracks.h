/* Which gun fired the bullet of a hit. See shot_tracks.c. */
#ifndef CL_SETUP_SHOT_TRACKS_H
#define CL_SETUP_SHOT_TRACKS_H

#include "sr_types.h"

/* Remember a shot: the item type of the gun, the type of the bullet, its start, its speed and the tick of the event. */
void shot_tracks_add(int gun, int bullet, const vec3 *pos, const vec3 *vel, int tick);

/* The item type of the gun whose bullet was at a place at a tick, or -1. "bullet" gets the type of the bullet, or -1. */
int shot_tracks_find(const vec3 *pos, int tick, int *bullet);

void shot_tracks_clear(void);

#endif /* CL_SETUP_SHOT_TRACKS_H */
