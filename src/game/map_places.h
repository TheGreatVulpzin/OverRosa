/* The places of the map that is loaded (the names are in common/map_place.h).
 *
 * createlevel tells each building that it places. A name leads to the box of a building, to one of the 16 areas of its file, to a named point of it,
 * to a spawn point of the map file, or to a location, a spawn point or a prop of a record. The shops, the locations, the spawns and the placements all look
 * here, so a name has one meaning in each key, on the map of the game and on a new one.
 *
 * The records of the locations and of the spawn points are here too, because a name can lead to them. locations.h and spawn_points.h have their rules. */
#ifndef SR_MAP_PLACES_H
#define SR_MAP_PLACES_H

#include "building_chunks.h"
#include "map_records.h"
#include "sr_types.h"

#define MAP_POINT_REACH 2.0f /* a player is at a point from this far, in meters */
#define MAP_AREAS 16

typedef struct MapBuilding {
    const char *file;
    const char *label; /* "" when it has none */
    const char *kind;  /* the plain word of what the game does there, such as "guns", or "" */
    int x, z;          /* the place in the map file, in cells of 4 meters */
    int size_x, size_z, floors;
    int turns;         /* quarter turns of the file. The sizes and the areas are the ones after the turn */
    const BuildingAnchor *anchors; /* of the file, in cells, before the turn */
    int anchor_count;
    const BuildingArea *areas; /* MAP_AREAS of them, or NULL */
    int location; /* the location with the key "building" that put it here, or -1 */
    const char *old_file; /* the building of the city file that was here, or "". Its name still leads to this place */
    int old_x, old_z;
} MapBuilding;

typedef enum MapPlaceKind { MAP_PLACE_PROP, MAP_PLACE_POINT, MAP_PLACE_CIRCLE, MAP_PLACE_BOX } MapPlaceKind;

typedef struct MapPlace {
    MapPlaceKind kind;
    int prop;      /* MAP_PLACE_PROP: the object type. Each prop of the type in the world is the place */
    vec3 pos;      /* the middle of the floor. A thing there stands on it */
    float heading; /* radians, around the y axis */
    float width, depth;
    float height;  /* 0: no limit */
    float radius;  /* of a point and a circle */
    int weight;    /* of a spawn point, or 1 */
} MapPlace;

typedef struct MapPlaceList {
    int count, room;
    MapPlace *items; /* from malloc */
} MapPlaceList;

/* Forget the buildings. */
void map_places_clear(void);
void map_places_add(const MapBuilding *building);
/* The level is whole: find the places of the shops, the locations, the spawns and the placements again. */
void map_places_level_changed(void);
/* It changes when the places of the map or the records of the locations do. */
unsigned map_places_version(void);
/* Say if a name leads to a building: by its file, its label or its kind, and by its place in the map file. */
int map_building_is_named(const char *file, const char *label, const char *kind, int x, int z, const MapPlaceName *name);
/* Say if the map has a building. The records load before the first level. */
int map_places_ready(void);

/* Read the locations and the spawn points of the game and of the active mods. The actions, the shops, the locations and the placements come after it. */
void map_places_reload(void);
/* The last number of a location and of a spawn point, plus one. */
int map_location_end(void);
int map_spawn_point_end(void);
/* A record, or NULL for a number with none. "mod" may be NULL. */
const LocationRecord *map_location(int number, const char **mod);
const SpawnPointRecord *map_spawn_point(int number, const char **mod);
/* The number of the location <mod>:<name>, or -1. */
int map_location_find(const char *mod, const char *name);
/* Say if a patch of a mod changed a thing of the game. */
int map_location_is_changed(int number);
int map_spawn_point_is_changed(int number);

/* Add the places of a list of names, as a record of the mod "mod" wrote it. Return how many came. */
int map_places_find(MapPlaceList *list, const char *mod, const char *location);
/* Add the places of the keys of a record: the position, from each place of the location when it has one. */
int map_places_of(MapPlaceList *list, const char *mod, const ModPlace *place);
/* The key "location" of a location of the game, with no patch, or NULL. */
const char *map_game_location(const char *name);
/* The places of a location, and of a spawn point. */
int map_places_of_location(MapPlaceList *list, int number);
int map_places_of_spawn_point(MapPlaceList *list, int number);
/* The spawn points of the map file with a kind (CitySpawn.kind). */
int map_places_of_city(MapPlaceList *list, int kind);
void map_places_free(MapPlaceList *list);

/* Say if a place in the world is in it. */
int map_place_has(const MapPlace *place, const vec3 *pos);
/* The ground under x, z. "floor" is the height where the search starts, or MAP_NO_FLOOR for the ground of the city and of the land. */
#define MAP_NO_FLOOR (-1.0f)
float map_ground(float x, float z, float floor);

/* Tell the owner about a key with no place on this map. */
void map_places_warn(const char *mod, const char *name, const char *key, const char *result);

#endif /* SR_MAP_PLACES_H */
