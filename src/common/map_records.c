/* The keys of a zone, a spawn point and a placement. See map_records.h. */
#include "map_records.h"

#include <stdio.h>

#include "mod_parts.h"

/* The numbers of the things of the game come before the first one of a mod. */
#define ZONE_FIRST 64
#define SPAWN_POINT_FIRST 16
#define GAME_ZONES 7
#define GAME_SPAWN_POINTS 1

static const char *const trigger_words[] = {"human", "driver", "vehicle", "item", "all", NULL};
/* The order of the paints of the client. */
static const char *const color_words[] = {"black", "red", "blue", "gray", "white", "gold", NULL};

#define FIELD(f) offsetof(ZoneRecord, f), sizeof(((ZoneRecord *)0)->f)
#define EVENT(key, field, kind, text) \
    {key, MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(field), .flags = MOD_KEY_SERVER, .target = kind, .help = text}

static const ModKey zone_keys[] = {
    {"size", MOD_KEY_VEC3, MOD_UNIT_LENGTH, FIELD(size), .min = 0, .max = 8192, .flags = MOD_KEY_SERVER,
     .help = "The box: width, height, depth. The place is the middle of its floor, and a height of 0 has no limit"},
    {"radius", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(radius), .min = 0.5, .max = 4096, .flags = MOD_KEY_SERVER, .help = "A round zone with no limit of height, in place of size"},
    {"triggered_by", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(triggered_by), .words = trigger_words, .standard = "human", .flags = MOD_KEY_SERVER,
     .help = "What starts the events of the zone"},
    {"condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(condition), .read = condition_read_key, .flags = MOD_KEY_SERVER,
     .expected = "a condition such as on_foot or money>=100", .help = "The zone counts only for a player with this true"},
    {"status", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(status), .target = MOD_TARGET_STATUS, .flags = MOD_KEY_SERVER,
     .help = "The status that a player has inside. A status with a duration runs out after the player leaves, and any other one ends at once"},
    {"allow_weapons", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(allow_weapons), .standard = "yes", .flags = MOD_KEY_SERVER, .help = "With no, a player inside cannot fire a gun"},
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
    {"player_start", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(player_start), .standard = "no", .flags = MOD_KEY_SERVER, .help = "A new player of the world mode can start here"},
};

#undef FIELD
#define FIELD(f) offsetof(PlacementRecord, f), sizeof(((PlacementRecord *)0)->f)
static const ModKey placement_keys[] = {
    {"entity", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(entity), .target = MOD_TARGET_ENTITY, .flags = MOD_KEY_NEEDED | MOD_KEY_SERVER,
     .help = "The item, the vehicle or the prop that stands here"},
    {"color", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(color), .words = color_words, .standard = "black", .flags = MOD_KEY_SERVER, .help = "The paint of a vehicle"},
    {"locked", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(locked), .standard = "no", .flags = MOD_KEY_SERVER, .help = "The door, the chest or the container starts locked"},
    {"respawn_time", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(respawn_time), .min = 1, .max = MOD_TICKS_DAY, .flags = MOD_KEY_SERVER,
     .help = "How long after the thing is gone a new one comes. With no key it comes back with a new round"},
    {"max_count", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(max_count), .min = 1, .max = PLACEMENT_COPIES_MAX, .standard = "1", .flags = MOD_KEY_SERVER,
     .help = "How many of the things from this place can be in the world. Above 1 a new one also comes when a player took the last one away"},
};
#undef FIELD

static const ModKeyGroup zone_groups[] = {MOD_PART(mod_part_place, ZoneRecord, place), MOD_OWN(zone_keys)};
static const ModKeyGroup spawn_point_groups[] = {MOD_PART(mod_part_place, SpawnPointRecord, place), MOD_OWN(spawn_point_keys)};
static const ModKeyGroup placement_groups[] = {MOD_PART(mod_part_place, PlacementRecord, place), MOD_OWN(placement_keys)};

static int finish_zone(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    const ZoneRecord *r = data;

    if (mod_place_problem(&r->place, why, why_size))
        return 0;
    if (mod_seen(seen, "size") && mod_seen(seen, "radius")) {
        snprintf(why, why_size, "size: cannot be used with radius");
        return 0;
    }
    if (mod_seen(seen, "size") && (r->size[0] <= 0.0f || r->size[2] <= 0.0f)) {
        snprintf(why, why_size, "size: the width and the depth must be above 0");
        return 0;
    }
    if (r->place.position.count > 0 && !mod_seen(seen, "size") && !mod_seen(seen, "radius")) {
        snprintf(why, why_size, "position: requires size or radius");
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

const ModType mod_type_zone = {
    .name = "zone", .record_size = sizeof(ZoneRecord), .max_sections = ZONE_MAX, .max_records = ZONE_MAX, .first_number = ZONE_FIRST, .game = MOD_TARGET_ZONE,
    .game_count = GAME_ZONES, .groups = zone_groups, .group_count = MOD_COUNT(zone_groups), .finish = finish_zone, .server_only = 1,
    .help = "The rules of a place of the map",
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
