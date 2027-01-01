/* The keys of a location, a spawn point, a placement and a light. See map_records.h. */
#include "map_records.h"

#include <math.h>
#include <stdio.h>

#include "mod_parts.h"

/* The numbers of the things of the game come before the first one of a mod. */
#define LOCATION_FIRST 64
#define SPAWN_POINT_FIRST 16
#define GAME_LOCATIONS 7
#define GAME_SPAWN_POINTS 1

static const char *const trigger_words[] = {"human", "driver", "vehicle", "item", "all", NULL};
/* The order of the paints of the client. */
static const char *const color_words[] = {"black", "red", "blue", "gray", "white", "gold", NULL};

#define FIELD(f) offsetof(LocationRecord, f), sizeof(((LocationRecord *)0)->f)
#define EVENT(key, field, kind, text) \
    {key, MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(field), .flags = MOD_KEY_SERVER, .target = kind, .help = text}

static const ModKey location_keys[] = {
    {"size", MOD_KEY_VEC3, MOD_UNIT_LENGTH, FIELD(size), .min = 0, .max = 8192,
     .help = "The box: width, height, depth. The place is the middle of its floor, and a height of 0 has no limit"},
    {"radius", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(radius), .min = 0.5, .max = 4096, .help = "A round location with no limit of height, in place of size"},
    {"building", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(building), .flags = MOD_KEY_GAME | MOD_KEY_HIDE, .target = MOD_TARGET_BUILDING,
     .help = "The building that stands here from the next round on. With position it is a new one. With only location it takes the place of the building there, and none takes "
             "that one away"},
    {"triggered_by", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(triggered_by), .words = trigger_words, .standard = "human", .flags = MOD_KEY_SERVER,
     .help = "What starts the events of the location"},
    {"condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(condition), .read = condition_read_key, .flags = MOD_KEY_SERVER,
     .expected = "a condition such as on_foot or money>=100", .help = "The location counts only for a player with this true"},
    {"status", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(status), .target = MOD_TARGET_STATUS, .flags = MOD_KEY_SERVER,
     .help = "The status that a player has inside. A status with a duration runs out after the player leaves, and any other one ends at once"},
    {"allow_weapons", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(allow_weapons), .standard = "true", .flags = MOD_KEY_SERVER, .help = "With false, a player inside cannot fire a gun"},
    EVENT("enter_action", enter_action, MOD_TARGET_ACTION, "The action that runs when something comes in"),
    EVENT("leave_action", leave_action, MOD_TARGET_ACTION, "The action that runs when something goes out"),
    EVENT("enter_effect", enter_effect, MOD_TARGET_EFFECT, "What the players see and hear when something comes in"),
    EVENT("leave_effect", leave_effect, MOD_TARGET_EFFECT, "What the players see and hear when something goes out"),
};

#undef FIELD
#define FIELD(f) offsetof(SpawnPointRecord, f), sizeof(((SpawnPointRecord *)0)->f)
static const ModKey spawn_point_keys[] = {
    {"radius", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(radius), .min = 0, .max = 64, .flags = MOD_KEY_SERVER, .help = "Any free place in this circle"},
    {"weight", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(weight), .min = 1, .max = 1000, .standard = "1", .flags = MOD_KEY_SERVER, .help = "How often the game takes it, next to the other ones"},
    {"player_start", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(player_start), .standard = "false", .flags = MOD_KEY_SERVER, .help = "A new player of the world mode can start here"},
};

#undef FIELD
#define FIELD(f) offsetof(PlacementRecord, f), sizeof(((PlacementRecord *)0)->f)
static const ModKey placement_keys[] = {
    {"entity", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(entity), .target = MOD_TARGET_ENTITY, .flags = MOD_KEY_NEEDED | MOD_KEY_SERVER,
     .help = "The item, the vehicle or the prop that stands here"},
    {"color", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(color), .words = color_words, .standard = "black", .flags = MOD_KEY_SERVER, .help = "The paint of a vehicle"},
    {"locked", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(locked), .standard = "false", .flags = MOD_KEY_SERVER, .help = "The door, the chest or the container starts locked"},
    {"respawn_time", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(respawn_time), .min = 1, .max = MOD_TICKS_DAY, .flags = MOD_KEY_SERVER,
     .help = "How long after the thing is gone a new one comes. With no key it comes back with a new round"},
    {"max_count", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(max_count), .min = 1, .max = PLACEMENT_COPIES_MAX, .standard = "1", .flags = MOD_KEY_SERVER,
     .help = "How many of the things from this place can be in the world. Above 1 a new one also comes when a player took the last one away"},
};

#undef FIELD
#define FIELD(f) offsetof(LightRecord, f), sizeof(((LightRecord *)0)->f)
static const ModKey light_keys[] = {
    {"inside_only", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(inside_only), .standard = "false",
     .help = "With true, the light does not go out of the building, the area, the block or the size of its location"},
    {"delay", MOD_KEY_RANGE, MOD_UNIT_TIME, FIELD(delay), .min = 0, .max = MOD_TICKS_DAY / 24,
     .help = "The time before the light goes on or off after its condition changes. With low..high, each copy of the light has its own time"},
};
#undef FIELD

static const ModKeyGroup location_groups[] = {MOD_PART(mod_part_place, LocationRecord, place), MOD_OWN(location_keys), MOD_PART(mod_part_loop_effect, LocationRecord, loops)};
static const ModKeyGroup spawn_point_groups[] = {MOD_PART(mod_part_place, SpawnPointRecord, place), MOD_OWN(spawn_point_keys)};
static const ModKeyGroup light_groups[] = {MOD_PART(mod_part_place, LightRecord, place), MOD_PART(mod_part_light, LightRecord, light), MOD_OWN(light_keys)};
static const ModKeyGroup placement_groups[] = {MOD_PART(mod_part_place, PlacementRecord, place), MOD_OWN(placement_keys)};

/* The rules of a location with a building. A building stands on the cells of the map. */
static int building_problem(const LocationRecord *r, char *why, size_t why_size)
{
    const int none = mod_name_equal(r->building, MOD_NONE);
    const char *at = r->place.location;
    MapPlaceName name;

    if (none && r->place.position.count > 0)
        snprintf(why, why_size, "building: none cannot be used with position");
    else if (r->place.position.count == 3)
        snprintf(why, why_size, "position: with building, requires x, z only");
    else if (fmodf(r->place.heading, 90.0f) != 0.0f)
        snprintf(why, why_size, "heading: with building, requires a multiple of 90");
    else {
        while (map_place_next(&at, &name) == 1)
            if (name.point[0] != 0) {
                snprintf(why, why_size, "location: \"%s\" is a part of a building, building requires a whole building", name.point);
                return 1;
            }
        return 0;
    }
    return 1;
}

static int finish_location(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    const LocationRecord *r = data;

    if (mod_place_problem(&r->place, why, why_size) || !entity_loops_check(&r->loops, LOCATION_STATES, why, why_size))
        return 0;
    if (mod_seen(seen, "size") && mod_seen(seen, "radius")) {
        snprintf(why, why_size, "size: cannot be used with radius");
        return 0;
    }
    if (mod_seen(seen, "size") && (r->size[0] <= 0.0f || r->size[2] <= 0.0f)) {
        snprintf(why, why_size, "size: the width and the depth must be above 0");
        return 0;
    }
    if (r->building[0] != 0)
        return !building_problem(r, why, why_size);
    if (r->place.position.count > 0 && !mod_seen(seen, "size") && !mod_seen(seen, "radius")) {
        snprintf(why, why_size, "position: requires size, radius or building");
        return 0;
    }
    return 1;
}

static int finish_spawn_point(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    (void)seen;
    return !mod_place_problem(&((const SpawnPointRecord *)data)->place, why, why_size);
}

static int finish_placement(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    const PlacementRecord *r = data;

    if (mod_place_problem(&r->place, why, why_size))
        return 0;
    if (mod_seen(seen, "max_count") && r->respawn_time == 0) {
        snprintf(why, why_size, "max_count: requires respawn_time");
        return 0;
    }
    return 1;
}

static int finish_light(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    const LightRecord *r = data;

    if (mod_place_problem(&r->place, why, why_size) || !mod_light_check(&r->light, why, why_size))
        return 0;
    if (r->inside_only && r->place.location[0] == 0) {
        snprintf(why, why_size, "inside_only: requires location");
        return 0;
    }
    if (mod_seen(seen, "delay") && r->light.condition[0] == 0) {
        snprintf(why, why_size, "delay: requires condition");
        return 0;
    }
    return 1;
}

const ModType mod_type_location = {
    .name = "location", .record_size = sizeof(LocationRecord), .max_sections = LOCATION_MAX, .max_records = LOCATION_MAX, .first_number = LOCATION_FIRST, .game = MOD_TARGET_LOCATION,
    .game_count = GAME_LOCATIONS, .groups = location_groups, .group_count = MOD_COUNT(location_groups), .finish = finish_location, .client_key = "building loop.",
    .help = "A place of the map: its rules, and the building that stands there",
};
const ModType mod_type_spawn_point = {
    .name = "spawn_point", .record_size = sizeof(SpawnPointRecord), .max_sections = SPAWN_POINT_MAX, .max_records = SPAWN_POINT_MAX, .first_number = SPAWN_POINT_FIRST,
    .game = MOD_TARGET_SPAWN_POINT, .game_count = GAME_SPAWN_POINTS, .groups = spawn_point_groups, .group_count = MOD_COUNT(spawn_point_groups),
    .finish = finish_spawn_point, .server_only = 1, .help = "A place where players and things appear",
};
const ModType mod_type_placement = {
    .name = "placement", .record_size = sizeof(PlacementRecord), .max_sections = PLACEMENT_MAX, .max_records = PLACEMENT_MAX, .first_number = 0,
    .groups = placement_groups, .group_count = MOD_COUNT(placement_groups), .finish = finish_placement, .server_only = 1,
    .help = "A thing that stands on the map",
};
const ModType mod_type_light = {
    .name = "light", .record_size = sizeof(LightRecord), .max_sections = LIGHT_MAX, .max_records = LIGHT_MAX, .first_number = 0,
    .groups = light_groups, .group_count = MOD_COUNT(light_groups), .finish = finish_light, .help = "A light on the map with no thing",
};
