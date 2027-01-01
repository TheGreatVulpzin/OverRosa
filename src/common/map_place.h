/* The names of the places of a map, and the keys "location", "position" and "heading" that more than one type of record has.
 *
 *   overrosa:bar1@169,82   the building with this file that stands at x, z of the map file
 *   overrosa:bar1          each building with this file
 *   restaurant             each building with this label, or a spawn point of the map file
 *   restaurant.counter     a named point of a building
 *   overrosa:base1.area1   one of the 16 areas of a building file
 *   my_mod:plaza           a location, a spawn point or a prop of a mod
 *   my_mod:bar1.door       the same for a section in the file of a building or a block
 *   building/bar1          each building with this file, and nothing else with the name
 *   block/lamp_post        each copy of this block
 *
 * The last two forms are the place of a section that is in the file of a building or of a block (map_check.h).
 *
 * The map says where a thing is, and the mod says what happens there. So a mod works on the map of the game and on a new map. The code has no
 * dependency on the game: src/game/map_places.h finds the places. */
#ifndef SR_MAP_PLACE_H
#define SR_MAP_PLACE_H

#include "mod_keys.h"

#define MAP_LOCATION_SIZE 512

typedef enum MapFileKind { MAP_FILE_ANY, MAP_FILE_BUILDING, MAP_FILE_BLOCK } MapFileKind;
#define MAP_BUILDING_PREFIX "building/"
#define MAP_BLOCK_PREFIX "block/"

typedef struct MapPlaceName {
    MapFileKind file;          /* not MAP_FILE_ANY: "name" is only a file of this kind */
    char mod[MOD_NAME_SIZE];   /* empty: the name has no mod id */
    char name[MOD_NAME_SIZE];
    char point[MOD_NAME_SIZE]; /* a named point or an area of the building, or empty */
    int has_at;                /* 1: only the building that stands at x, z of the map file */
    int x, z;
} MapPlaceName;

/* Take the next place of a list and move "at" after it. Return 1, 0 at the end, or -1 for a place with a wrong form. */
int map_place_next(const char **at, MapPlaceName *place);

/* The name and the key "location" of the file of a building or a block: data/building/bar1.sbb gives "bar1" and "building/bar1". The city and a file
 * of content/ give two empty texts. Return 0 for a file whose name cannot be the start of the name of a record. */
int map_file_place(const char *path, char name[MOD_NAME_SIZE], char location[MOD_REF_SIZE]);

/* The reader of a list of places for a row of the key table. "field" is a text of MAP_LOCATION_SIZE bytes. */
int map_location_read_key(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);
#define MAP_LOCATION_EXPECTED "places such as overrosa:bar1@169,82, restaurant or restaurant.counter"

typedef struct ModPosition {
    float at[3]; /* x, y, z */
    int count;   /* 0: no key. 2: x and z, on the ground. 3: also the height */
} ModPosition;

typedef struct ModPlace {
    char location[MAP_LOCATION_SIZE];
    ModPosition position; /* in the world, or from the middle of the floor of the location */
    float heading;        /* degrees */
} ModPlace;

/* Say what is wrong with the keys of the part. Return 1 with a text in "why", or 0. */
int mod_place_problem(const ModPlace *place, char *why, size_t why_size);

extern const ModKey mod_part_place[3];

#endif /* SR_MAP_PLACE_H */
