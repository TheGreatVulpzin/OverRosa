/* The buildings that the level builder places: the ones of the city file, with the changes of the mods (type=location with the key "building",
 * common/map_records.h).
 *
 * The city file never changes. Each time the level is built, the changes go on a list of the buildings, so a mod that goes away leaves the map as it
 * was. The server and the clients build the same list from the same files: a client gets each location with a building, and this code uses no other
 * location, spawn point or prop, because a client does not have them.
 *
 * A building that does not fit does not enter: on a street, on another building, on the canal or out of the map. The console names the mod. */
#ifndef SR_MAP_BUILDINGS_H
#define SR_MAP_BUILDINGS_H

#include "building_chunks.h"
#include "sr_types.h"

#define MAP_BUILDINGS_MAX 1024 /* the limit of a city file */

typedef struct PlannedBuilding {
    char name[64]; /* the file */
    int x, z, turns;
    int gone;      /* 1: a mod took it away, and only its place is left */
    int city;      /* its number in the city file, or -1 for a new one */
    int location;  /* the number of the location that put it here or took it away, or -1 */
    /* The building of the city file that was here. The new one has its names too, and does its job unless the new file has a role of its own. */
    char old_name[64];
    int old_x, old_z;
    BuildingRole old_role;
    /* Only map_buildings_plan uses these: the cells after the turns, of the building and of the one in the city file. */
    int size_x, size_z, floors;
    int old_size_x, old_size_z, old_turns;
} PlannedBuilding;

/* Make the list, after the streets of the level. Return the count. The buildings of the city file come first, in its order. */
int map_buildings_plan(void);
const PlannedBuilding *map_buildings_at(int number);

/* The role of a building, or NULL. "chunks" are the ones of its file, and "room" holds a role of the city file. */
const BuildingRole *map_buildings_role(const PlannedBuilding *building, const BuildingChunks *chunks, BuildingRole *room);
/* What the level builder makes of it: 0 to 4 for the base of a team, and 9 to 15 for a building with a kind (BuildingRole.kind). */
int map_buildings_kind(const PlannedBuilding *building, const BuildingRole *role);

/* The building stands, or its place is empty: give it to the names of the places (map_places.h). "chunks" may be NULL for an empty place. */
void map_buildings_placed(const PlannedBuilding *building, const BuildingChunks *chunks, const BuildingRole *role, int kind);

#endif /* SR_MAP_BUILDINGS_H */
