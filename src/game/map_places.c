/* The places of the map that is loaded. See map_places.h. */
#include "map_places.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "block_mesh.h"
#include "building_chunks.h"
#include "collide.h"
#include "map_blocks.h"
#include "mission_mods.h"
#include "placements.h"
#include "prop_mods.h"
#include "props.h"
#include "record_table.h"
#include "shops.h"
#include "spawn_points.h"
#include "sr_runtime.h"
#include "teams.h"
#include "vectors.h"
#include "locations.h"

#define CELL 4.0f
#define GROUND_Y 24.0f /* a building stands on the level 6 */
#define FILE_NAME_SIZE 64
#define TURNS 4
#define QUARTER 1.57079632679f
#define AREA_NAME "area"
#define DEPTH_MAX 4       /* a location at a location at a location */
#define FLOOR_GAP 0.5f    /* the ground is not flat, and a thing can sink a little */
#define SKY 600.0f
#define UNDER_ROOF 3.5f   /* over the ground of the city, and under the first ceiling */

typedef struct Point {
    char name[CHUNK_NAME_MAX + 1];
    vec3 pos; /* in the world */
} Point;

typedef struct PlacedBuilding {
    char file[FILE_NAME_SIZE];
    char label[FILE_NAME_SIZE], kind[FILE_NAME_SIZE];
    int x, z;
    int location;
    char old_file[FILE_NAME_SIZE];
    int old_x, old_z;
    MapPlace box;
    MapPlace areas[MAP_AREAS]; /* a width of 0: the file has no such area */
    int point_count;
    Point *points;
} PlacedBuilding;

typedef struct LocationEntry {
    char mod[MOD_NAME_SIZE];
    LocationRecord record;
} LocationEntry;

typedef struct SpawnEntry {
    char mod[MOD_NAME_SIZE];
    SpawnPointRecord record;
} SpawnEntry;

/* The names that led here, so a record never leads to itself. The label of a map can then have the name of the record. */
typedef struct Trail {
    int depth;
    const void *records[DEPTH_MAX];
} Trail;

static PlacedBuilding *buildings;
static int building_count, building_room;
static ModTable locations = {&mod_type_location}, spawn_points = {&mod_type_spawn_point};
static unsigned version;
static LocationRecord *game_locations; /* with no patch */
static unsigned char location_changed[64], spawn_changed[64];

/* ---- the lists ---- */

/* Make room for one more entry. Return NULL when the memory is full, and the list stays as it was. */
static void *room_for(void *list, int count, int *room, size_t size)
{
    void *more;

    if (count < *room)
        return list;
    more = realloc(list, (size_t)(*room > 0 ? *room * 2 : 16) * size);
    if (more != NULL)
        *room = *room > 0 ? *room * 2 : 16;
    return more;
}

static int add_place(MapPlaceList *list, const MapPlace *place)
{
    MapPlace *more = room_for(list->items, list->count, &list->room, sizeof *more);

    if (more == NULL)
        return 0;
    list->items = more;
    more[list->count++] = *place;
    return 1;
}

void map_places_free(MapPlaceList *list)
{
    free(list->items);
    memset(list, 0, sizeof *list);
}

/* ---- the buildings ---- */

void map_places_clear(void)
{
    int i;

    for (i = 0; i < building_count; i++)
        free(buildings[i].points);
    building_count = 0;
    map_blocks_clear();
}

int map_places_ready(void)
{
    return building_count > 0;
}

static void copy_text(char *out, size_t size, const char *text)
{
    const size_t length = strlen(text) < size ? strlen(text) : size - 1;

    memcpy(out, text, length);
    out[length] = 0;
}

/* The place of a point after the turns of its building. The file has the point in cells. The game turns the cells in the same way
 * (building_rotatefloorplan). */
static vec3 turned_point(const MapBuilding *from, const BuildingAnchor *anchor)
{
    const int turns = ((from->turns % TURNS) + TURNS) % TURNS;
    float x = anchor->pos[0] * CELL, z = anchor->pos[2] * CELL, size_x, size_z;
    vec3 out;
    int i;

    size_x = (float)(turns % 2 != 0 ? from->size_z : from->size_x) * CELL;
    size_z = (float)(turns % 2 != 0 ? from->size_x : from->size_z) * CELL;
    for (i = 0; i < turns; i++) {
        const float old_x = x, old_size = size_x;

        x = size_z - z;
        z = old_x;
        size_x = size_z;
        size_z = old_size;
    }
    out.x = (float)from->x * CELL + x;
    out.y = GROUND_Y + anchor->pos[1] * CELL;
    out.z = (float)from->z * CELL + z;
    return out;
}

/* A box of cells. The width and the depth of a place are the ones before the turn of its heading. */
static MapPlace cell_box(const MapBuilding *from, int x, int y, int z, int size_x, int floors, int size_z)
{
    const int side = from->turns % 2 != 0;
    MapPlace box = {0};

    box.kind = MAP_PLACE_BOX;
    box.pos.x = ((float)(from->x + x) + (float)size_x * 0.5f) * CELL;
    box.pos.y = GROUND_Y + (float)y * CELL;
    box.pos.z = ((float)(from->z + z) + (float)size_z * 0.5f) * CELL;
    box.heading = (float)(((from->turns % TURNS) + TURNS) % TURNS) * QUARTER;
    box.width = (float)(side ? size_z : size_x) * CELL;
    box.depth = (float)(side ? size_x : size_z) * CELL;
    box.height = (float)floors * CELL;
    box.weight = 1;
    return box;
}

void map_places_add(const MapBuilding *from)
{
    PlacedBuilding *list = room_for(buildings, building_count, &building_room, sizeof *buildings), *b;
    int i;

    if (list == NULL)
        return;
    buildings = list;
    b = &buildings[building_count++];
    memset(b, 0, sizeof *b);
    copy_text(b->file, sizeof b->file, from->file);
    copy_text(b->label, sizeof b->label, from->label);
    copy_text(b->kind, sizeof b->kind, from->kind);
    b->x = from->x;
    b->z = from->z;
    b->location = from->location;
    copy_text(b->old_file, sizeof b->old_file, from->old_file != NULL ? from->old_file : "");
    b->old_x = from->old_x;
    b->old_z = from->old_z;
    b->box = cell_box(from, 0, 0, 0, from->size_x, from->floors, from->size_z);
    for (i = 0; from->areas != NULL && i < MAP_AREAS; i++) {
        const BuildingArea *a = &from->areas[i];

        /* The height of an area counts the floors over the first one. */
        if (a->size_x > 0 && a->size_z > 0 && a->size_x <= 1024 && a->size_z <= 1024 && a->size_y >= 0 && a->size_y <= 1024)
            b->areas[i] = cell_box(from, a->x, a->y, a->z, a->size_x, a->size_y + 1, a->size_z);
    }
    if (from->anchor_count > 0)
        b->points = calloc((size_t)from->anchor_count, sizeof *b->points);
    if (b->points == NULL)
        return;
    b->point_count = from->anchor_count;
    for (i = 0; i < from->anchor_count; i++) {
        copy_text(b->points[i].name, sizeof b->points[i].name, from->anchors[i].name);
        b->points[i].pos = turned_point(from, &from->anchors[i]);
    }
}

unsigned map_places_version(void)
{
    return version;
}

void map_places_level_changed(void)
{
    version++;
    map_blocks_clear();
    teams_level_changed();
    actions_level_changed();
    locations_level_changed();
    spawn_points_level_changed();
    placements_level_changed();
    shops_level_changed();
    mission_mods_level_changed();
}

/* ---- the records ---- */

void map_places_reload(void)
{
    free(game_locations);
    game_locations = (LocationRecord *)(void *)record_table_read(&locations, sizeof(LocationEntry), location_changed);
    free(record_table_read(&spawn_points, sizeof(SpawnEntry), spawn_changed));
    spawn_points_level_changed();
    version++;
}

int map_location_end(void)
{
    return mod_type_location.first_number + locations.count;
}

int map_spawn_point_end(void)
{
    return mod_type_spawn_point.first_number + spawn_points.count;
}

const LocationRecord *map_location(int number, const char **mod)
{
    return (const LocationRecord *)(const void *)record_table_at(&locations, number, mod);
}

const SpawnPointRecord *map_spawn_point(int number, const char **mod)
{
    return (const SpawnPointRecord *)(const void *)record_table_at(&spawn_points, number, mod);
}

int map_location_find(const char *mod, const char *name)
{
    return locations.entries != NULL ? mod_table_number(&locations, mod, name) : -1;
}

int map_location_is_changed(int number)
{
    return number >= 0 && number < mod_type_location.game_count && location_changed[number];
}

int map_spawn_point_is_changed(int number)
{
    return number >= 0 && number < mod_type_spawn_point.game_count && spawn_changed[number];
}

/* ---- the names ---- */

static int find_names(MapPlaceList *list, const char *mod, const char *location, Trail *trail);

/* A place in a frame that turns as rotateorientation does. */
static vec3 turned(const vec3 *from, float heading, float x, float y, float z)
{
    const float s = sinf(heading), c = cosf(heading);
    vec3 out = {from->x + x * c - z * s, from->y + y, from->z + x * s + z * c};

    return out;
}

float map_ground(float x, float z, float floor)
{
    vec3 from = {x, (floor == MAP_NO_FLOOR ? GROUND_Y : floor) + UNDER_ROOF, z}, to = from;

    to.y -= UNDER_ROOF * 2.0f;
    if (lineintersectlevel(&from.x, &to.x, 1))
        return ((const vec3 *)sr_data_intersect.pos)->y;
    if (floor != MAP_NO_FLOOR)
        return floor;
    /* The land outside the city goes up and down. */
    from.y = SKY;
    to.y = -SKY;
    return lineintersectlevel(&from.x, &to.x, 1) ? ((const vec3 *)sr_data_intersect.pos)->y : GROUND_Y;
}

static int find_place(MapPlaceList *list, const char *mod, const ModPlace *place, Trail *trail)
{
    const ModPosition *position = &place->position;
    const float heading = place->heading * QUARTER / 90.0f;
    const int first = list->count;
    int i;

    if (place->location[0] == 0) {
        MapPlace point = {0};

        point.kind = MAP_PLACE_POINT;
        point.pos = (vec3){position->at[0], position->at[1], position->at[2]};
        if (position->count == 2)
            point.pos.y = map_ground(point.pos.x, point.pos.z, MAP_NO_FLOOR);
        point.heading = heading;
        point.weight = 1;
        return add_place(list, &point);
    }
    find_names(list, mod, place->location, trail);
    for (i = first; i < list->count; i++) {
        MapPlace *p = &list->items[i];

        if (position->count > 0 && p->kind != MAP_PLACE_PROP) {
            p->pos = turned(&p->pos, p->heading, position->at[0], position->at[1], position->at[2]);
            p->kind = MAP_PLACE_POINT;
            p->radius = p->width = p->depth = p->height = 0.0f;
        }
        p->heading += heading;
    }
    return list->count - first;
}

const char *map_game_location(const char *name)
{
    const int number = mod_game_find(MOD_TARGET_LOCATION, name);

    /* The text of the game has them in the order of their numbers. */
    return game_locations != NULL && number >= 0 ? game_locations[number].place.location : NULL;
}

/* The buildings that a location put on the map, or the places that it made empty. */
static int find_own_buildings(MapPlaceList *list, int number)
{
    int i, count = 0;

    for (i = 0; i < building_count; i++)
        if (buildings[i].location == number)
            count += add_place(list, &buildings[i].box);
    return count;
}

static int find_location(MapPlaceList *list, int number, Trail *trail)
{
    const char *mod;
    const LocationRecord *r = map_location(number, &mod);
    const int first = list->count;
    int i;

    if (r == NULL)
        return 0;
    if (r->building[0] == 0 || find_own_buildings(list, number) == 0)
        find_place(list, mod, &r->place, trail);
    for (i = first; i < list->count; i++) {
        MapPlace *p = &list->items[i];

        if (p->kind == MAP_PLACE_PROP)
            continue;
        if (r->radius > 0.0f) {
            p->kind = MAP_PLACE_CIRCLE;
            p->radius = r->radius;
            p->height = 0.0f;
        } else if (r->size[0] > 0.0f) {
            p->kind = MAP_PLACE_BOX;
            p->width = r->size[0];
            p->height = r->size[1];
            p->depth = r->size[2];
        }
    }
    return list->count - first;
}

static int find_spawn_point(MapPlaceList *list, int number, Trail *trail)
{
    const char *mod;
    const SpawnPointRecord *r = map_spawn_point(number, &mod);
    const int first = list->count;
    int i;

    if (r == NULL)
        return 0;
    find_place(list, mod, &r->place, trail);
    for (i = first; i < list->count; i++) {
        MapPlace *p = &list->items[i];

        p->weight = r->weight;
        if (p->kind == MAP_PLACE_PROP)
            continue;
        /* The place of a spawn point is its center, so a spawn at a building does not fill the building. A radius says more. */
        p->kind = MAP_PLACE_POINT;
        p->radius = r->radius;
        p->width = p->depth = p->height = 0.0f;
    }
    return list->count - first;
}

int map_building_is_named(const char *file, const char *label, const char *kind, int x, int z, const MapPlaceName *name)
{
    if (name->file == MAP_FILE_BLOCK || (name->has_at && (name->x != x || name->z != z)))
        return 0;
    /* The files of all the active mods are in one list, so the file of a building has no mod. A label has no mod either. */
    if (file[0] != 0 && mod_name_equal(file, name->name))
        return 1;
    if (name->file != MAP_FILE_ANY)
        return 0;
    return name->mod[0] == 0 && ((label[0] != 0 && mod_name_equal(label, name->name)) || (kind[0] != 0 && mod_name_equal(kind, name->name)));
}

static int is_named(const PlacedBuilding *b, const MapPlaceName *name)
{
    return map_building_is_named(b->file, b->label, b->kind, b->x, b->z, name) ||
           (name->file == MAP_FILE_ANY && b->old_file[0] != 0 && map_building_is_named(b->old_file, b->label, b->kind, b->old_x, b->old_z, name));
}

static int area_number(const char *point)
{
    const size_t n = strlen(AREA_NAME);
    int number;

    if (_strnicmp(point, AREA_NAME, n) != 0 || point[n] < '1' || point[n] > '9' || strlen(point) > n + 2)
        return -1;
    number = atoi(point + n);
    return number <= MAP_AREAS ? number - 1 : -1;
}

static void find_in_buildings(MapPlaceList *list, const MapPlaceName *name)
{
    int i, k;

    for (i = 0; i < building_count; i++) {
        const PlacedBuilding *b = &buildings[i];
        const int area = area_number(name->point);
        int found = 0;

        if (!is_named(b, name))
            continue;
        if (name->point[0] == 0) {
            add_place(list, &b->box);
            continue;
        }
        for (k = 0; k < b->point_count; k++)
            if (mod_name_equal(b->points[k].name, name->point)) {
                MapPlace point = {0};

                point.kind = MAP_PLACE_POINT;
                point.pos = b->points[k].pos;
                point.heading = b->box.heading;
                point.weight = 1;
                found += add_place(list, &point);
            }
        if (found == 0 && area >= 0 && b->areas[area].width > 0.0f)
            add_place(list, &b->areas[area]);
    }
}

/* A place for each copy of a block. */
static void find_blocks(MapPlaceList *list, const char *file)
{
    int count, i;
    const MapBlock *blocks = map_blocks_of(file, &count);

    for (i = 0; i < count; i++) {
        const MapBlock *b = &blocks[i];
        const int side = b->turns % 2 != 0;
        MapPlace box = {0};

        box.kind = MAP_PLACE_BOX;
        box.pos.x = ((float)b->x + (float)b->size_x * 0.5f) * CELL;
        box.pos.y = (float)b->y * CELL;
        box.pos.z = ((float)b->z + (float)b->size_z * 0.5f) * CELL;
        box.heading = (float)b->turns * QUARTER;
        box.width = (float)(side ? b->size_z : b->size_x) * CELL;
        box.depth = (float)(side ? b->size_x : b->size_z) * CELL;
        box.height = (float)b->size_y * CELL;
        box.weight = 1;
        if (!add_place(list, &box))
            return;
    }
}

/* The number of a record that a name of "mod" leads to and that is not on the trail, or -1. */
static int record_of(const ModTable *table, const char *mod, const char *name, const Trail *trail)
{
    const int number = table->entries != NULL ? mod_table_number(table, mod, name) : -1;
    const char *record = record_table_at(table, number, NULL);
    int i;

    if (record == NULL)
        return -1;
    for (i = 0; i < trail->depth; i++)
        if (trail->records[i] == record)
            return -1;
    return number;
}

static int push(Trail *trail, const char *record)
{
    if (trail->depth == DEPTH_MAX)
        return 0;
    trail->records[trail->depth++] = record;
    return 1;
}

static void find_name(MapPlaceList *list, const char *from, const MapPlaceName *name, Trail *trail)
{
    const char *mod = name->mod[0] != 0 ? name->mod : from;
    char full[MOD_NAME_SIZE * 2];
    int number;

    if (name->file == MAP_FILE_BLOCK) {
        find_blocks(list, name->name);
        return;
    }
    /* A name with a dot is a section in the file of a building or a block, or a point of a building. */
    snprintf(full, sizeof full, "%s%s%s", name->name, name->point[0] != 0 ? "." : "", name->point);
    if (!name->has_at && name->file == MAP_FILE_ANY) {
        number = record_of(&locations, mod, full, trail);
        if (number >= 0 && push(trail, record_table_at(&locations, number, NULL))) {
            find_location(list, number, trail);
            trail->depth--;
            return;
        }
        number = record_of(&spawn_points, mod, full, trail);
        if (number >= 0 && push(trail, record_table_at(&spawn_points, number, NULL))) {
            find_spawn_point(list, number, trail);
            trail->depth--;
            return;
        }
        number = prop_catalog_find(prop_mods_catalog(), mod, full);
        if (number >= 0) {
            MapPlace prop = {0};

            prop.kind = MAP_PLACE_PROP;
            prop.prop = number;
            prop.weight = 1;
            add_place(list, &prop);
            return;
        }
    }
    find_in_buildings(list, name);
}

static int find_names(MapPlaceList *list, const char *mod, const char *location, Trail *trail)
{
    const int first = list->count;
    MapPlaceName name;

    while (map_place_next(&location, &name) == 1)
        find_name(list, mod, &name, trail);
    return list->count - first;
}

int map_places_find(MapPlaceList *list, const char *mod, const char *location)
{
    Trail trail = {0};

    return find_names(list, mod, location, &trail);
}

int map_places_of(MapPlaceList *list, const char *mod, const ModPlace *place)
{
    Trail trail = {0};

    return find_place(list, mod, place, &trail);
}

int map_places_of_location(MapPlaceList *list, int number)
{
    Trail trail = {0};

    push(&trail, record_table_at(&locations, number, NULL));
    return find_location(list, number, &trail);
}

int map_places_of_spawn_point(MapPlaceList *list, int number)
{
    Trail trail = {0};

    push(&trail, record_table_at(&spawn_points, number, NULL));
    return find_spawn_point(list, number, &trail);
}

/* ---- the shapes ---- */

static int is_near_prop(const vec3 *pos, int type)
{
    int i;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        if (sr_objects[i].active != 0 && sr_objects[i].type == type && prop_in_reach(i, pos))
            return 1;
    return 0;
}

int map_place_has(const MapPlace *place, const vec3 *pos)
{
    const float x = pos->x - place->pos.x, y = pos->y - place->pos.y, z = pos->z - place->pos.z;
    float s, c;

    if (place->kind == MAP_PLACE_PROP)
        return is_near_prop(pos, place->prop);
    if (place->kind == MAP_PLACE_POINT) {
        const float reach = place->radius > MAP_POINT_REACH ? place->radius : MAP_POINT_REACH;

        return x * x + y * y + z * z <= reach * reach;
    }
    if (y < -FLOOR_GAP || (place->height > 0.0f && y > place->height))
        return 0;
    if (place->kind == MAP_PLACE_CIRCLE)
        return x * x + z * z <= place->radius * place->radius;
    s = sinf(place->heading);
    c = cosf(place->heading);
    return fabsf(x * c + z * s) <= place->width * 0.5f && fabsf(z * c - x * s) <= place->depth * 0.5f;
}

/* Say if each place of a list is a part of a building file or a block file. */
static int is_of_files(const char *from, const char *location, Trail *trail)
{
    MapPlaceName name;
    int count = 0;

    while (map_place_next(&location, &name) == 1) {
        char full[MOD_NAME_SIZE * 2];
        const char *mod = name.mod[0] != 0 ? name.mod : from;
        const ModTable *table = &locations;
        const char *record;
        int number, good;

        count++;
        if (name.file != MAP_FILE_ANY)
            continue;
        snprintf(full, sizeof full, "%s%s%s", name.name, name.point[0] != 0 ? "." : "", name.point);
        number = record_of(table, mod, full, trail);
        if (number < 0) {
            table = &spawn_points;
            number = record_of(table, mod, full, trail);
        }
        record = record_table_at(table, number, &mod);
        if (record == NULL || !push(trail, record))
            return 0;
        good = is_of_files(mod, table == &locations ? ((const LocationRecord *)(const void *)record)->place.location
                                                    : ((const SpawnPointRecord *)(const void *)record)->place.location, trail);
        trail->depth--;
        if (!good)
            return 0;
    }
    return count > 0;
}

void map_places_warn(const char *mod, const char *name, const char *key, const char *value, const char *result)
{
    char text[MESSAGE_SIZE];

    Trail trail = {0};

    /* A map does not need to have each building and each block of a mod. */
    if (is_of_files(mod, value, &trail))
        return;
    snprintf(text, sizeof text, "%s: [%s] %s: no such place on this map, %s", mod, name, key, result);
    actions_warn(text);
}
