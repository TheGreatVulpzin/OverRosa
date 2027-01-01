/* A free place for a player or a thing that appears on the map, and the start of the world mode (type=spawn_point, common/map_records.h). */
#ifndef SR_SPAWN_POINTS_H
#define SR_SPAWN_POINTS_H

#include "map_places.h"

/* What needs the place, in place of a number of an object type. */
#define SPAWN_HUMAN (-1)
#define SPAWN_ITEM (-2)

/* The hip of a human that stands, over the ground. */
#define SPAWN_HIP 1.1f

/* Choose a free place of a list by the weights. "pos" gets the ground for a human and an item, and the center of a vehicle or a prop. "heading" is
 * in radians. Return 0 when no place is free. */
int spawn_place(const MapPlaceList *list, int what, vec3 *pos, float *heading);
/* The same for a list of names in a record of the mod "mod". */
int spawn_place_of(const char *mod, const char *location, int what, vec3 *pos, float *heading);

/* The level is whole, or the records are new: find the starts of the world mode. A map with points for humans gives its own ones in place of the
 * start of the game, and a mod adds more. */
void spawn_points_level_changed(void);
/* The start of a new player. Return 0 when the map and the mods did not change it: the game has its own one. */
int spawn_start(vec3 *pos, float *heading);

#endif /* SR_SPAWN_POINTS_H */
