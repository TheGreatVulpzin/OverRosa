/* The buildings that the level builder places. See map_buildings.h. */
#include "map_buildings.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "actions.h"
#include "assets.h"
#include "block_mesh.h"
#include "buildings.h"
#include "city_chunks.h"
#include "logic.h"
#include "map_places.h"
#include "sr_os.h"
#include "sr_runtime.h"

#define g_building sr_data_building
#define g_level_editor sr_data_level_editor
#define TURNS 4
#define CELL 4.0f
#define FIRST_CELL 1
#define LAST_CELL 510
#define FIRST_FLOOR 6 /* the level of the ground floor */
#define TOP_FLOOR 64
/* The canal has no ground, and the start of the world mode is a slab at a fixed place (level.c). */
#define CANAL_FIRST 0x88
#define CANAL_LAST 0x97
#define START_X 0x1ea
#define START_Z 0x9b
#define START_SIZE 8

static PlannedBuilding plan[MAP_BUILDINGS_MAX];
static int plan_count;

const PlannedBuilding *map_buildings_at(int number)
{
    return &plan[number];
}

/* ---- the job of a building ---- */

static int is_replaced(const PlannedBuilding *b)
{
    return b->city >= 0 && b->location >= 0;
}

const BuildingRole *map_buildings_role(const PlannedBuilding *b, const BuildingChunks *chunks, BuildingRole *room)
{
    const CityRole *placed = b->city >= 0 ? city_chunks_role(city_loaded_chunks(), (uint32_t)b->city) : NULL;

    /* The role of a new file wins over the role of the place that it takes. */
    if (is_replaced(b) && chunks->role.present)
        return &chunks->role;
    if (placed != NULL) {
        memset(room, 0, sizeof *room);
        room->present = 1;
        room->kind = placed->kind;
        room->max_rows = placed->max_rows;
        memcpy(room->label, placed->label, sizeof room->label);
        memcpy(room->title, placed->title, sizeof room->title);
        return room;
    }
    if (chunks->role.present)
        return &chunks->role;
    return is_replaced(b) && b->old_role.present ? &b->old_role : NULL;
}

int map_buildings_kind(const PlannedBuilding *b, const BuildingRole *role)
{
    const char *job = is_replaced(b) ? b->old_name : b->name;

    /* A second base of a team would take the doors and the cars of the first one, so a mod adds only the walls. */
    if (b->city >= 0 && building_file_team(job) >= 0)
        return building_file_team(job);
    if (role != NULL)
        return role->kind;
    return building_file_kind(job);
}

/* ---- the cells ---- */

static int in_range(int at, int first, int size)
{
    return at >= first && at < first + size;
}

static int is_street(int x, int z)
{
    int i;

    for (i = 0; i < g_city.num_intersections; i++) {
        const CityIntersection *a = &g_city.intersections[i];

        if (x >= a->x - a->extent[2] && x < a->x + a->extent[0] && z >= a->z - a->extent[3] && z < a->z + a->extent[1])
            return 1;
    }
    for (i = 0; i < g_city.num_roads; i++) {
        const CityRoad *road = &g_city.roads[i];
        const CityIntersection *a = &g_city.intersections[road->ends[0]], *b = &g_city.intersections[road->ends[1]];
        const int along = road->kind == 0 ? x : z, across = road->kind == 0 ? z - a->z : x - a->x;

        if (along >= (road->kind == 0 ? a->x : a->z) && along < (road->kind == 0 ? b->x : b->z) && across >= -road->width[0] && across < road->width[1])
            return 1;
    }
    return 0;
}

/* What stands in the way of the building in "b", or NULL. "number" is its own place in the list. */
static const char *blocked_by(const PlannedBuilding *b, int number)
{
    int x, z, i;

    if (b->x < FIRST_CELL || b->z < FIRST_CELL || b->x + b->size_x - 1 > LAST_CELL || b->z + b->size_z - 1 > LAST_CELL || FIRST_FLOOR + b->floors > TOP_FLOOR)
        return "the edge of the map";
    for (i = 0; i < plan_count; i++) {
        const PlannedBuilding *o = &plan[i];

        if (i != number && !o->gone && b->x < o->x + o->size_x && o->x < b->x + b->size_x && b->z < o->z + o->size_z && o->z < b->z + b->size_z)
            return o->name;
    }
    for (z = b->z; z < b->z + b->size_z; z++) {
        for (x = b->x; x < b->x + b->size_x; x++) {
            /* The city file can have a building on these cells already. */
            if (b->city >= 0 && in_range(x, b->old_x, b->old_size_x) && in_range(z, b->old_z, b->old_size_z))
                continue;
            if (z >= CANAL_FIRST && z <= CANAL_LAST)
                return "the canal";
            if (in_range(x, START_X, START_SIZE) && in_range(z, START_Z, START_SIZE))
                return "the start of the world mode";
            if (is_street(x, z))
                return "a street";
        }
    }
    return NULL;
}

/* ---- the files ---- */

/* The size of a building file after the turns, and its role. Return 0 when no file has the name. */
static int read_size(PlannedBuilding *b)
{
    char path[80];
    const int side = b->turns % 2 != 0;
    FILE *file;

    snprintf(path, sizeof path, "data/building/%s.sbb", b->name);
    file = asset_open(path);
    if (file == NULL)
        return 0;
    os_fclose(file);
    building_load(b->name, 0);
    b->size_x = side ? g_building.size_z : g_building.size_x;
    b->size_z = side ? g_building.size_x : g_building.size_z;
    b->floors = g_building.floors;
    return 1;
}

static void read_city(void)
{
    int i;

    plan_count = g_level_editor.num_buildings < MAP_BUILDINGS_MAX ? g_level_editor.num_buildings : MAP_BUILDINGS_MAX;
    for (i = 0; i < plan_count; i++) {
        const LevelBuilding *from = &g_level_editor.buildings[i];
        PlannedBuilding *b = &plan[i];

        memset(b, 0, sizeof *b);
        memcpy(b->name, from->name, sizeof b->name);
        b->x = from->x;
        b->z = from->z;
        b->turns = from->turns;
        b->city = i;
        b->location = -1;
    }
}

/* The sizes, the roles and the names that a change needs. A map with no change does not read each file two times. */
static void read_details(void)
{
    int i, k;

    for (i = 0; i < plan_count; i++) {
        PlannedBuilding *b = &plan[i];

        for (k = 0; k < i && strcmp(plan[k].name, b->name) != 0; k++)
            ;
        if (k < i) {
            const int turned = (plan[k].turns + b->turns) % 2 != 0;

            b->size_x = turned ? plan[k].size_z : plan[k].size_x;
            b->size_z = turned ? plan[k].size_x : plan[k].size_z;
            b->floors = plan[k].floors;
            b->old_role = plan[k].old_role;
        } else if (read_size(b)) {
            b->old_role = building_loaded_chunks()->role;
        }
        memcpy(b->old_name, b->name, sizeof b->old_name);
        b->old_x = b->x;
        b->old_z = b->z;
        b->old_turns = b->turns;
        b->old_size_x = b->size_x;
        b->old_size_z = b->size_z;
    }
}

/* ---- the changes ---- */

static void warn(const char *mod, const LocationRecord *r, const char *key, const char *text)
{
    char line[MESSAGE_SIZE];

    if (!sr_server)
        return;
    snprintf(line, sizeof line, "%s: [%s] %s: %s", mod, r->name, key, text);
    actions_warn(line);
}

/* Say if a name leads to a building of the city file. A mod can only name the map here, so a location of the game counts as it is with no patch. */
static int is_named(const PlannedBuilding *b, const MapPlaceName *name)
{
    const char *location = mod_name_equal(name->mod, MOD_GAME) ? map_game_location(name->name) : NULL;
    BuildingChunks chunks;
    BuildingRole room;
    const BuildingRole *role;
    PlannedBuilding old = *b;
    MapPlaceName part;

    while (location != NULL && map_place_next(&location, &part) == 1)
        if (is_named(b, &part))
            return 1;
    /* The label and the kind are the ones of the city file, also when a change came before this one. */
    memcpy(old.name, b->old_name, sizeof old.name);
    old.location = -1;
    memset(&chunks, 0, sizeof chunks);
    chunks.role = b->old_role;
    role = map_buildings_role(&old, &chunks, &room);
    return map_building_is_named(b->old_name, role != NULL ? role->label : "", building_kind_word(map_buildings_kind(&old, role)), b->old_x, b->old_z, name);
}

static int quarters(float heading)
{
    return (((int)floorf(heading / 90.0f + 0.5f) % TURNS) + TURNS) % TURNS;
}

/* Put the building of a record in the plan, in the middle of x, z in meters. "number" is a building that it replaces, or the end of the list. */
static void put(const LocationRecord *r, const char *mod, int location, int number, float x, float z, int turns)
{
    char owner[MOD_NAME_SIZE], name[MOD_NAME_SIZE], text[MESSAGE_SIZE];
    PlannedBuilding b;
    const char *what;

    if (number == MAP_BUILDINGS_MAX) {
        snprintf(text, sizeof text, "too many buildings on the map (max %d)", MAP_BUILDINGS_MAX);
        warn(mod, r, "building", text);
        return;
    }
    if (!mod_ref_split(r->building, mod, owner, name, sizeof owner))
        return;
    if (number < plan_count) {
        b = plan[number];
        b.gone = 0;
    } else {
        memset(&b, 0, sizeof b);
        b.city = -1;
    }
    snprintf(b.name, sizeof b.name, "%s", name);
    b.location = location;
    b.turns = turns;
    if (!read_size(&b)) {
        snprintf(text, sizeof text, "building \"%s\" not found, expected data/building/%s.sbb", name, name);
        warn(mod, r, "building", text);
        return;
    }
    b.x = (int)floorf(x / CELL - (float)b.size_x * 0.5f + 0.5f);
    b.z = (int)floorf(z / CELL - (float)b.size_z * 0.5f + 0.5f);
    what = blocked_by(&b, number);
    if (what != NULL) {
        snprintf(text, sizeof text, "\"%s\" (%d x %d m) does not fit at %d, %d, %s is in the way", name, b.size_x * (int)CELL, b.size_z * (int)CELL, (int)x, (int)z, what);
        warn(mod, r, "building", text);
        return;
    }
    plan[number] = b;
    if (number == plan_count)
        plan_count++;
}

/* The place of a record with a position and a location: the position turns with the building. */
static void put_near(const LocationRecord *r, const char *mod, int location, const PlannedBuilding *b)
{
    float x = r->place.position.at[0], z = r->place.position.at[2];
    int i;

    for (i = 0; i < b->old_turns; i++) {
        const float old = x;

        x = -z;
        z = old;
    }
    x += ((float)b->old_x + (float)b->old_size_x * 0.5f) * CELL;
    z += ((float)b->old_z + (float)b->old_size_z * 0.5f) * CELL;
    put(r, mod, location, plan_count, x, z, (b->old_turns + quarters(r->place.heading)) % TURNS);
}

static void take_away(const LocationRecord *r, const char *mod, int location, PlannedBuilding *b)
{
    if (building_file_team(b->old_name) >= 0) {
        warn(mod, r, "building", "the base of a team cannot go away, only another building can take its place");
        return;
    }
    b->gone = 1;
    b->location = location;
}

static void tell_conflict(const LocationRecord *r, const char *mod, const PlannedBuilding *b)
{
    const char *other_mod;
    const LocationRecord *other = map_location(b->location, &other_mod);
    char text[MESSAGE_SIZE];

    if (other == NULL)
        return;
    snprintf(text, sizeof text, "location \"%s:%s\" changes the same building, only this one counts", other_mod, other->name);
    warn(mod, r, "building", text);
}

static void change(const LocationRecord *r, const char *mod, int location)
{
    const int count = g_level_editor.num_buildings < MAP_BUILDINGS_MAX ? g_level_editor.num_buildings : MAP_BUILDINGS_MAX;
    const char *at = r->place.location;
    const int none = mod_name_equal(r->building, MOD_NONE);
    MapPlaceName name;
    int i, found = 0;

    if (at[0] == 0) {
        put(r, mod, location, plan_count, r->place.position.at[0], r->place.position.at[2], quarters(r->place.heading));
        return;
    }
    while (map_place_next(&at, &name) == 1) {
        for (i = 0; i < count; i++) {
            PlannedBuilding *b = &plan[i];

            if (!is_named(b, &name))
                continue;
            found = 1;
            if (r->place.position.count > 0) {
                put_near(r, mod, location, b);
                continue;
            }
            if (b->location == location)
                continue;
            if (b->location >= 0)
                tell_conflict(r, mod, b);
            if (none)
                take_away(r, mod, location, b);
            else
                put(r, mod, location, i, ((float)b->old_x + (float)b->old_size_x * 0.5f) * CELL, ((float)b->old_z + (float)b->old_size_z * 0.5f) * CELL,
                    (b->old_turns + quarters(r->place.heading)) % TURNS);
        }
    }
    if (!found)
        warn(mod, r, "location", "no such building on this map, the building does not enter");
}

int map_buildings_plan(void)
{
    int number, ready = 0;

    read_city();
    for (number = 0; number < map_location_end(); number++) {
        const char *mod;
        const LocationRecord *r = map_location(number, &mod);

        if (r == NULL || r->building[0] == 0)
            continue;
        if (!ready)
            read_details();
        ready = 1;
        change(r, mod, number);
    }
    return plan_count;
}

void map_buildings_placed(const PlannedBuilding *b, const BuildingChunks *chunks, const BuildingRole *role, int kind)
{
    MapBuilding building = {0};

    building.file = b->gone ? "" : b->name;
    building.label = role != NULL ? role->label : "";
    building.kind = building_kind_word(kind);
    building.x = b->x;
    building.z = b->z;
    building.turns = b->turns;
    building.location = b->location;
    building.old_file = is_replaced(b) && !b->gone ? b->old_name : "";
    building.old_x = b->old_x;
    building.old_z = b->old_z;
    if (chunks != NULL) {
        building.size_x = g_building.build_size_x;
        building.size_z = g_building.build_size_z;
        building.floors = g_building.build_floors;
        building.anchors = chunks->anchors;
        building.anchor_count = chunks->anchor_count;
        building.areas = g_building.build_areas;
    } else {
        /* An empty place has the box of the building that was there. */
        building.x = b->old_x;
        building.z = b->old_z;
        building.turns = b->old_turns;
        building.size_x = b->old_size_x;
        building.size_z = b->old_size_z;
        building.floors = b->floors;
    }
    map_places_add(&building);
}
