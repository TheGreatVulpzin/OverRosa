/* The records of the things of a map: the sections with type=location, type=spawn_point, type=placement and type=light. They come from a file
 * content/<file>.ini, or from the text in the file of a city, a building or a block (map_check.h).
 *
 * They do not repeat what the map has. A location is a place with a name and with rules: an area of a building, a building, or a new box. It can also
 * put a building on the map, put one in the place of another, or take one away. A spawn point is a place where things and players appear, a
 * placement is a thing that stands on the map, and a light shines with no thing.
 *
 * Only the server reads the first three, so they work for each client. The one exception is a location with a building or with sounds (loop.<state>): a client
 * builds the same map and plays the sounds there, so it gets the place, the shape, the building and the sounds, and no rule (ModType.client_key).
 *
 * The locations and the start of the game have records too (game_records.c), so a mod names them and a patch changes them. The code here has no
 * dependency on the game.
 */
#ifndef SR_MAP_RECORDS_H
#define SR_MAP_RECORDS_H

#include "map_place.h"
#include "mod_condition.h"
#include "mod_parts.h"
#include "mod_states.h"
#include "mod_records.h"

#define LOCATION_MAX 1024 /* of all the mods together, and so for the next two */
#define SPAWN_POINT_MAX 1024
#define PLACEMENT_MAX 1024
#define PLACEMENT_COPIES_MAX 100
#define LIGHT_MAX 32768

/* The order of the words of the key "triggered_by". */
typedef enum LocationTrigger { LOCATION_BY_HUMAN, LOCATION_BY_DRIVER, LOCATION_BY_VEHICLE, LOCATION_BY_ITEM, LOCATION_BY_ALL } LocationTrigger;

typedef struct LocationRecord {
    char name[MOD_NAME_SIZE];
    ModPlace place;
    float size[3]; /* width, height, depth. A height of 0 has no limit. All 0: the shape of the location */
    float radius;
    char building[MOD_REF_SIZE]; /* a file of data/building, MOD_NONE to take the building away, or an empty text */
    int triggered_by; /* LocationTrigger */
    char condition[CONDITION_SIZE];
    char status[MOD_REF_SIZE];
    int allow_weapons;
    char enter_action[MOD_REF_SIZE], leave_action[MOD_REF_SIZE], enter_effect[MOD_REF_SIZE], leave_effect[MOD_REF_SIZE];
    LookLoops loops; /* the states always and inside */
} LocationRecord;

typedef struct SpawnPointRecord {
    char name[MOD_NAME_SIZE];
    ModPlace place;
    float radius;
    int weight;
    int player_start;
} SpawnPointRecord;

typedef struct PlacementRecord {
    char name[MOD_NAME_SIZE];
    ModPlace place;
    char entity[MOD_REF_SIZE];
    int color;
    int locked;
    int respawn_time; /* ticks. 0: only a new round brings it back */
    int max_count;
} PlacementRecord;

typedef struct LightRecord {
    char name[MOD_NAME_SIZE];
    ModPlace place;
    ModLight light;  /* its direction turns with the place: right, up, back */
    int inside_only; /* 1: the light ends at the box of its location */
    ModRange delay;  /* ticks from a change of its condition to the change of the light. Each place has its own one in this range */
} LightRecord;

extern const ModType mod_type_location;
extern const ModType mod_type_spawn_point;
extern const ModType mod_type_placement;
extern const ModType mod_type_light;

#endif /* SR_MAP_RECORDS_H */
