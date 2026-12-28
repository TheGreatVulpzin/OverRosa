/* Where the shops of the mods are on the map. See shop_places.h. */
#include "shop_places.h"

#include <stdlib.h>
#include <string.h>

#include "prop_mods.h"
#include "props.h"
#include "sr_runtime.h"
#include "vectors.h"

#define CELL 4.0f
#define GROUND_Y 24.0f /* a building stands on the level 6 */
#define FILE_NAME_SIZE 64
#define TURNS 4

typedef struct Point {
    char name[CHUNK_NAME_MAX + 1];
    vec3 pos; /* in the world */
} Point;

typedef struct MapBuilding {
    char file[FILE_NAME_SIZE];
    char label[FILE_NAME_SIZE];
    int x, z;
    vec3 min, max;
    int point_count;
    Point *points;
} MapBuilding;

typedef enum PlaceKind { PLACE_PROP, PLACE_POINT, PLACE_BUILDING } PlaceKind;

typedef struct Place {
    PlaceKind kind;
    int shop;
    int prop;      /* the object type */
    vec3 min, max; /* of a building */
    vec3 point;
} Place;

static MapBuilding *buildings;
static int building_count, building_room;
static Place *places;
static int place_count, place_room;

void shop_places_clear(void)
{
    int i;

    for (i = 0; i < building_count; i++)
        free(buildings[i].points);
    building_count = 0;
    place_count = 0;
}

/* Make room for one more entry. Return NULL when the memory is full, and the list stays as it was. */
static void *room_for(void *list, int count, int *room, size_t size)
{
    void *more;

    if (count < *room)
        return list;
    more = realloc(list, (size_t)(*room > 0 ? *room * 2 : 64) * size);
    if (more != NULL)
        *room = *room > 0 ? *room * 2 : 64;
    return more;
}

static void copy_text(char *out, size_t size, const char *text)
{
    const size_t length = strlen(text) < size ? strlen(text) : size - 1;

    memcpy(out, text, length);
    out[length] = 0;
}

/* The place of a point after the turns of its building. The file has the point in cells. The game turns the cells in the same way (building_rotatefloorplan). */
static vec3 turned_point(const ShopBuilding *from, const BuildingAnchor *anchor)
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

void shop_places_add(const ShopBuilding *from)
{
    MapBuilding *list = room_for(buildings, building_count, &building_room, sizeof *buildings), *b;
    int i;

    if (list == NULL)
        return;
    buildings = list;
    b = &buildings[building_count++];
    memset(b, 0, sizeof *b);
    copy_text(b->file, sizeof b->file, from->file);
    copy_text(b->label, sizeof b->label, from->label);
    b->x = from->x;
    b->z = from->z;
    b->min = (vec3){(float)from->x * CELL, GROUND_Y, (float)from->z * CELL};
    b->max = (vec3){(float)(from->x + from->size_x) * CELL, GROUND_Y + (float)from->floors * CELL, (float)(from->z + from->size_z) * CELL};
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

/* ---- the places of the shops ---- */

static void add_place(const Place *place)
{
    Place *list = room_for(places, place_count, &place_room, sizeof *places);

    if (list == NULL)
        return;
    places = list;
    places[place_count++] = *place;
}

/* A label with a mod id must match whole. The file of a building has no mod: the files of all the active mods are in one list. */
static int is_named(const MapBuilding *b, const ShopPlace *name)
{
    const char *colon = strchr(b->label, ':');

    if (name->has_at && (name->x != b->x || name->z != b->z))
        return 0;
    if (mod_name_equal(b->file, name->name))
        return 1;
    if (colon == NULL)
        return b->label[0] != 0 && name->mod[0] == 0 && mod_name_equal(b->label, name->name);
    return name->mod[0] != 0 && strlen(name->mod) == (size_t)(colon - b->label) && _strnicmp(b->label, name->mod, strlen(name->mod)) == 0 &&
           mod_name_equal(colon + 1, name->name);
}

static void match_place(const Shop *shop, int number, const ShopPlace *name)
{
    Place place;
    int i, k;

    memset(&place, 0, sizeof place);
    place.shop = number;
    if (!name->has_at && name->point[0] == 0) {
        place.prop = prop_catalog_find(prop_mods_catalog(), name->mod[0] != 0 ? name->mod : shop->mod, name->name);
        if (place.prop >= 0) {
            place.kind = PLACE_PROP;
            add_place(&place);
        }
    }
    for (i = 0; i < building_count; i++) {
        const MapBuilding *b = &buildings[i];

        if (!is_named(b, name))
            continue;
        if (name->point[0] == 0) {
            place.kind = PLACE_BUILDING;
            place.min = b->min;
            place.max = b->max;
            add_place(&place);
            continue;
        }
        for (k = 0; k < b->point_count; k++)
            if (mod_name_equal(b->points[k].name, name->point)) {
                place.kind = PLACE_POINT;
                place.point = b->points[k].pos;
                add_place(&place);
            }
    }
}

int shop_places_match(const ShopCatalog *catalog)
{
    int number;

    place_count = 0;
    for (number = 1; number <= catalog->count; number++) {
        const Shop *shop = shop_catalog_entry(catalog, number);
        const char *at = shop != NULL ? shop->location : "";
        ShopPlace name;

        while (shop_place_next(&at, &name) == 1)
            match_place(shop, number, &name);
    }
    return building_count > 0;
}

int shop_places_count(int shop)
{
    int i, count = 0;

    for (i = 0; i < place_count; i++)
        count += places[i].shop == shop;
    return count;
}

static int is_near_prop(const vec3 *pos, int type)
{
    int i;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        if (sr_objects[i].active != 0 && sr_objects[i].type == type && prop_in_reach(i, pos))
            return 1;
    return 0;
}

static int is_in(const Place *place, const vec3 *pos)
{
    switch (place->kind) {
    case PLACE_PROP: return is_near_prop(pos, place->prop);
    case PLACE_POINT: return vectordistance(&place->point, pos) <= SHOP_POINT_REACH;
    default:
        return pos->x >= place->min.x && pos->x <= place->max.x && pos->y >= place->min.y && pos->y <= place->max.y && pos->z >= place->min.z &&
               pos->z <= place->max.z;
    }
}

int shop_places_find(const Human *human)
{
    int i;
    const Place *best = NULL;

    for (i = 0; i < place_count; i++)
        if ((best == NULL || places[i].kind < best->kind) && is_in(&places[i], &human->pos))
            best = &places[i];
    return best != NULL ? best->shop : 0;
}
