/* A free place for a player or a thing that appears on the map. See spawn_points.h. */
#include "spawn_points.h"

#include <math.h>
#include <string.h>

#include "actions.h"
#include "collide.h"
#include "object_types.h"
#include "props.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "sr_server.h"
#include "vectors.h"

#define TRIES 24
#define CITY_HUMAN 0      /* CitySpawn.kind */
#define TWO_PI 6.28318530718f
#define PERSON_ROOM 1.0f  /* between two humans */
#define EYES 1.0f         /* a line at this height shows if a wall is between two places */
#define PROP_FRONT 0.75f

static MapPlaceList starts;
static int is_changed;

/* A number from 0 to 1, without the 1. */
static float share(void)
{
    return (float)(os_rand() & 0x7fff) / 32768.0f;
}

static const MapPlace *choose(const MapPlaceList *list)
{
    int i, sum = 0, at;

    for (i = 0; i < list->count; i++)
        sum += list->items[i].weight;
    at = (int)(share() * (float)sum);
    for (i = 0; i < list->count - 1 && at >= list->items[i].weight; i++)
        at -= list->items[i].weight;
    return &list->items[i];
}

/* The front of one prop of the type. "skip" goes to another one in each try. */
static int front_of_prop(int type, int skip, vec3 *pos, float *heading)
{
    int i, count = 0, wanted;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        count += sr_objects[i].active != 0 && sr_objects[i].type == type;
    if (count == 0)
        return 0;
    wanted = skip % count;
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        if (sr_objects[i].active != 0 && sr_objects[i].type == type && wanted-- == 0)
            break;
    scaleaddvectors(pos, &sr_objects[i].pos, &sr_objects[i].rot[2], -(sr_objects[i].box_max.z - sr_objects[i].box_min.z) * 0.5f - PROP_FRONT);
    pos->y = map_ground(pos->x, pos->z, sr_objects[i].box_min.y);
    *heading = atan2f(-sr_objects[i].rot[2].x, sr_objects[i].rot[2].z);
    return 1;
}

/* Any point of a place. */
static vec3 any_point(const MapPlace *place)
{
    vec3 pos = place->pos;
    float x, z;

    if (place->kind == MAP_PLACE_BOX) {
        const float s = sinf(place->heading), c = cosf(place->heading);

        x = (share() - 0.5f) * place->width;
        z = (share() - 0.5f) * place->depth;
        pos.x += x * c - z * s;
        pos.z += x * s + z * c;
    } else if (place->radius > 0.0f) {
        const float angle = share() * TWO_PI, far = sqrtf(share()) * place->radius;

        pos.x += cosf(angle) * far;
        pos.z += sinf(angle) * far;
    } else {
        return pos;
    }
    pos.y = map_ground(pos.x, pos.z, place->pos.y);
    return pos;
}

static int sees(vec3 from, vec3 to)
{
    from.y += EYES;
    to.y += EYES;
    return !lineintersectlevel(&from.x, &to.x, 1);
}

static int is_free_for_human(const vec3 *pos)
{
    int i;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++) {
        const Human *hu = &sr_humans[i];

        if (hu->active != 0 && fabsf(hu->pos.y - pos->y) < 2.0f && hypotf(hu->pos.x - pos->x, hu->pos.z - pos->z) < PERSON_ROOM)
            return 0;
    }
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        if (sr_objects[i].active != 0 && !prop_is_static(sr_objects[i].type) &&
            vectordistance(pos, &sr_objects[i].pos) < sr_objecttypes[sr_objects[i].type].radius + PERSON_ROOM * 0.5f)
            return 0;
    return 1;
}

static int is_free(int what, vec3 *pos)
{
    vec3 over = *pos;

    if (what == SPAWN_ITEM)
        return 1;
    if (what == SPAWN_HUMAN)
        return is_free_for_human(pos);
    over.y += EYES * 2.0f;
    return actions_object_place(what, &over, pos);
}

int spawn_place(const MapPlaceList *list, int what, vec3 *pos, float *heading)
{
    int i;

    for (i = 0; i < TRIES + list->count && list->count > 0; i++) {
        /* After the tries, the middle of each place gets its turn. */
        const MapPlace *place = i < TRIES ? choose(list) : &list->items[i - TRIES];

        *heading = place->heading;
        if (place->kind == MAP_PLACE_PROP) {
            if (!front_of_prop(place->prop, i, pos, heading))
                continue;
        } else {
            *pos = i < TRIES ? any_point(place) : place->pos;
            if (i < TRIES && !sees(place->pos, *pos))
                continue;
        }
        if (is_free(what, pos))
            return 1;
    }
    return 0;
}

int spawn_place_of(const char *mod, const char *location, int what, vec3 *pos, float *heading)
{
    MapPlaceList list = {0};
    int found;

    map_places_find(&list, mod, location);
    found = spawn_place(&list, what, pos, heading);
    map_places_free(&list);
    return found;
}

void spawn_points_level_changed(void)
{
    int number;

    map_places_free(&starts);
    is_changed = map_places_of_city(&starts, CITY_HUMAN) > 0;
    for (number = 0; number < map_spawn_point_end(); number++) {
        const char *mod;
        const SpawnPointRecord *r = map_spawn_point(number, &mod);
        const int of_game = number < mod_type_spawn_point.game_count, changed = map_spawn_point_is_changed(number);
        MapPlaceList places = {0};
        int count;

        if (r == NULL)
            continue;
        count = map_places_of_spawn_point(&places, number);
        map_places_free(&places);
        if (count == 0 && (!of_game || changed) && map_places_ready() && sr_server)
            map_places_warn(mod, r->name, "location", "the spawn point does nothing");
        is_changed |= changed || (!of_game && r->player_start && count > 0);
        /* The points of the map take the place of the start of the game. */
        if (r->player_start && !(of_game && !changed && starts.count > 0))
            map_places_of_spawn_point(&starts, number);
    }
}

int spawn_start(vec3 *pos, float *heading)
{
    if (!is_changed || starts.count == 0)
        return 0;
    if (!spawn_place(&starts, SPAWN_HUMAN, pos, heading)) {
        /* A player that joins must come in, also when others stand on each place. */
        *pos = starts.items[0].pos;
        *heading = starts.items[0].heading;
    }
    pos->y += SPAWN_HIP;
    return 1;
}
