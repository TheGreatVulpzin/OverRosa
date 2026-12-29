/* The things that stand on the map: the ones of the map file (PLCE) and the placements of the mods (type=placement, common/map_records.h).
 *
 * Only the server and the local game make them. A new round puts one at each place. With respawn_time a new one comes after the old one is gone. */
#ifndef SR_PLACEMENTS_H
#define SR_PLACEMENTS_H

/* Read the placements of the active mods, after the items, the vehicles and the props. Return the number of them. */
int placements_reload(void);
/* The level is whole: find the places. */
void placements_level_changed(void);
/* The round starts, and the world is empty: make the things. */
void placements_start(void);
/* One tick, after the items. */
void placements_tick(void);
/* Say if an item still waits at its place. Then it does not lose its life as another loose item does. */
int placements_holds(int item);

#endif /* SR_PLACEMENTS_H */
