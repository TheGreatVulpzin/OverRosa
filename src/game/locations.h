/* The locations of the map in the game (type=location, common/map_records.h).
 *
 * Only the server and the local game run a location. A location looks at the things some times in a second. Something that is new in the shape comes in, and
 * something that is no longer there goes out, and then the action and the effect of the location run. A player that dies, and a thing that is gone, goes
 * out with no event. An item counts when nobody holds it.
 *
 * Locations can overlap. Each one works by itself, so there is no order between them: a player in a location with allow_weapons=false cannot fire, and a status
 * of two locations stays until the player leaves both. */
#ifndef SR_LOCATIONS_H
#define SR_LOCATIONS_H

#include "sr_types.h"

/* Read the rules of the locations, after the statuses, the effects and the actions. Return the number of the locations of the mods. */
int locations_reload(void);
/* The level is whole: find the places of the locations. */
void locations_level_changed(void);

/* A human was made at this index. */
void locations_human_created(int human);
/* One tick, after the items. */
void locations_tick(void);

/* Say if a location lets a human fire a gun. */
int locations_allow_weapons(int human);
/* Say if a human is in a hospital that a mod changed: 1 or 0, or -1 when the hospitals are the ones of the game. */
int locations_in_hospital(const Human *human);

#endif /* SR_LOCATIONS_H */
