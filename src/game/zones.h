/* The zones of the map in the game (type=zone, common/map_records.h).
 *
 * Only the server and the local game run a zone. A zone looks at the things some times in a second. Something that is new in the shape comes in, and
 * something that is no longer there goes out, and then the action and the effect of the zone run. A player that dies, and a thing that is gone, goes
 * out with no event. An item counts when nobody holds it.
 *
 * Zones can overlap. Each one works by itself, so there is no order between them: a player in a zone with allow_weapons=no cannot fire, and a status
 * of two zones stays until the player leaves both. */
#ifndef SR_ZONES_H
#define SR_ZONES_H

#include "sr_types.h"

/* Read the rules of the zones, after the statuses, the effects and the actions. Return the number of the zones of the mods. */
int zones_reload(void);
/* The level is whole: find the places of the zones. */
void zones_level_changed(void);

/* A human was made at this index. */
void zones_human_created(int human);
/* One tick, after the items. */
void zones_tick(void);

/* Say if a zone lets a human fire a gun. */
int zones_allow_weapons(int human);
/* Say if a human is in a hospital that a mod changed: 1 or 0, or -1 when the hospitals are the ones of the game. */
int zones_in_hospital(const Human *human);

#endif /* SR_ZONES_H */
