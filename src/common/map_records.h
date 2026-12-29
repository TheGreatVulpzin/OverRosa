/* The records of the things of a map: the sections of content/<file>.ini with type=zone, type=spawn_point and type=placement.
 *
 * They do not repeat what the map has. A zone gives rules to a place: an area of a building, a building, or a new box. A spawn point is a place where
 * things and players appear, and a placement is a thing that stands on the map. Only the server reads them, so they work for each client.
 *
 * The zones and the start of the game have records too (game_records.c), so a mod names them and a patch changes them. The code here has no
 * dependency on the game.
 */
#ifndef SR_MAP_RECORDS_H
#define SR_MAP_RECORDS_H

#include "map_place.h"
#include "mod_condition.h"
#include "mod_records.h"

#define ZONE_MAX 1024 /* of all the mods together, and so for the next two */
#define SPAWN_POINT_MAX 1024
#define PLACEMENT_MAX 1024
#define PLACEMENT_COPIES_MAX 100

/* The order of the words of the key "triggered_by". */
typedef enum ZoneTrigger { ZONE_BY_HUMAN, ZONE_BY_DRIVER, ZONE_BY_VEHICLE, ZONE_BY_ITEM, ZONE_BY_ALL } ZoneTrigger;

typedef struct ZoneRecord {
    char name[MOD_NAME_SIZE];
    ModPlace place;
    float size[3]; /* width, height, depth. A height of 0 has no limit. All 0: the shape of the location */
    float radius;
    int triggered_by; /* ZoneTrigger */
    char condition[CONDITION_SIZE];
    char status[MOD_REF_SIZE];
    int allow_weapons;
    char enter_action[MOD_REF_SIZE], leave_action[MOD_REF_SIZE], enter_effect[MOD_REF_SIZE], leave_effect[MOD_REF_SIZE];
} ZoneRecord;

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

extern const ModType mod_type_zone;
extern const ModType mod_type_spawn_point;
extern const ModType mod_type_placement;

#endif /* SR_MAP_RECORDS_H */
