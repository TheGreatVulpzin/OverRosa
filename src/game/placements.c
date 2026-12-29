/* The things that stand on the map. See placements.h. */
#include "placements.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "block_mesh.h"
#include "city_chunks.h"
#include "events.h"
#include "item_containers.h"
#include "item_mods.h"
#include "items.h"
#include "map_places.h"
#include "mod_files.h"
#include "object_types.h"
#include "objects.h"
#include "prop_mods.h"
#include "props.h"
#include "sr_runtime.h"
#include "sr_server.h"
#include "vectors.h"

#define STEP 8            /* the places look at their things this often, in ticks */
#define ITEM_OVER 0.25f   /* an item falls this far to the floor */
#define AWAY 2.0f         /* a thing this far from its place left it */

typedef struct Placement {
    char mod[MOD_NAME_SIZE];
    PlacementRecord record;
} Placement;

/* A thing that a place made. A life of 0 is no thing. */
typedef struct Copy {
    int index;
    unsigned life;
} Copy;

typedef struct Spot {
    const Placement *from;
    MapPlace place;
    int item, object; /* the type of the thing: one of them is -1 */
    unsigned next_at; /* the tick of the next thing, or 0 */
    Copy *copies;     /* record.max_count of them */
} Spot;

static ModTable table = {&mod_type_placement};
static Spot *spots;
static int spot_count;
static unsigned waits[SR_ITEM_CAPACITY]; /* the life of an item that nobody took from its place, or 0 */
static unsigned now = 1;

/* ---- the records ---- */

static void clear(void)
{
    int i;

    for (i = 0; i < spot_count; i++)
        free(spots[i].copies);
    free(spots);
    spots = NULL;
    spot_count = 0;
}

int placements_reload(void)
{
    static char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    size_t length;
    const char *text = mod_files_records(&length);
    int i, count = 0;

    clear();
    table.entry_size = sizeof(Placement);
    table.record_at = offsetof(Placement, record);
    table.issues = issues;
    if (table.entries == NULL)
        table.entries = calloc((size_t)mod_type_places(table.type), sizeof(Placement));
    if (table.entries == NULL)
        return 0;
    mod_table_read(&table, text, length);
    for (i = 0; i < table.count; i++)
        count += ((const Placement *)table.entries)[i].mod[0] != 0;
    placements_level_changed();
    return count;
}

static void warn(const Placement *p, const char *key, const char *problem)
{
    char text[MESSAGE_SIZE];

    snprintf(text, sizeof text, "%s: [%s] %s: %s", p->mod, p->record.name, key, problem);
    actions_warn(text);
}

static void add_spots(const Placement *p, int item, int object)
{
    MapPlaceList list = {0};
    Spot *more;
    int i, count = 0;

    map_places_of(&list, p->mod, &p->record.place);
    more = list.count > 0 ? realloc(spots, (size_t)(spot_count + list.count) * sizeof *spots) : NULL;
    if (more != NULL)
        spots = more;
    for (i = 0; more != NULL && i < list.count; i++) {
        Spot *s = &spots[spot_count];

        /* A prop can move, so nothing stands in front of it. */
        if (list.items[i].kind == MAP_PLACE_PROP)
            continue;
        memset(s, 0, sizeof *s);
        s->copies = calloc((size_t)p->record.max_count, sizeof *s->copies);
        if (s->copies == NULL)
            break;
        s->from = p;
        s->place = list.items[i];
        s->item = item;
        s->object = object;
        spot_count++;
        count++;
    }
    map_places_free(&list);
    if (count == 0 && map_places_ready() && sr_server)
        map_places_warn(p->mod, p->record.name, "location", "nothing appears");
}

void placements_level_changed(void)
{
    int i;

    clear();
    for (i = 0; i < table.count; i++) {
        const Placement *p = (const Placement *)table.entries + i;
        int item, object;

        if (p->mod[0] == 0)
            continue;
        item = item_catalog_resolve(item_mods_catalog(), p->mod, p->record.entity);
        object = item < 0 ? object_mods_resolve(p->mod, p->record.entity) : -1;
        /* The host tells about a name that leads to nothing (host_refs.c). */
        if (item >= 0 || object >= 0)
            add_spots(p, item, object);
    }
}

/* ---- the things ---- */

/* Make a thing. "pos" is the center. Return its index, or -1. */
static int make(int item, int object, const vec3 *pos, float heading, int color)
{
    const vec3 up = {0.0f, 1.0f, 0.0f};
    vec3 rot[3];

    resetorientation(rot);
    rotateorientation(rot, &up, heading);
    return item >= 0 ? (int)createitem(item, pos, NULL, rot) : createobject(object, pos, NULL, rot, color);
}

static int lock(const Spot *s, int index)
{
    return s->item >= 0 ? item_container_lock(index, 1) : prop_is(s->object) && prop_lock(index, 1);
}

static void make_copy(Spot *s, int first)
{
    const PlacementRecord *r = &s->from->record;
    vec3 pos = s->place.pos;
    int k, made;

    for (k = 0; k < r->max_count && s->copies[k].life != 0; k++)
        ;
    if (k == r->max_count)
        return;
    pos.y += s->item >= 0 ? ITEM_OVER : actions_object_height(s->object);
    made = make(s->item, s->object, &pos, s->place.heading, r->color);
    if (made == -1)
        return;
    s->copies[k].index = made;
    s->copies[k].life = s->item >= 0 ? actions_item_life(made) : actions_object_life(made);
    if (s->item >= 0)
        waits[made] = s->copies[k].life;
    if (r->locked && !lock(s, made) && first)
        warn(s->from, "locked", "the entity has no lock");
}

/* The objects of the map file. A key with no mod id is a thing of the game. */
static void make_city_objects(void)
{
    const CityChunks *city = city_loaded_chunks();
    int i;

    for (i = 0; i < city->place_count; i++) {
        const CityPlace *place = &city->places[i];
        const vec3 pos = {place->pos[0], place->pos[1], place->pos[2]};
        const int item = item_catalog_resolve(item_mods_catalog(), MOD_GAME, place->key);
        const int object = item < 0 ? object_mods_resolve(MOD_GAME, place->key) : -1;

        if (item >= 0 || object >= 0)
            make(item, object, &pos, place->heading, 0);
    }
}

void placements_start(void)
{
    int i;

    if (!sr_server)
        return;
    memset(waits, 0, sizeof waits);
    make_city_objects();
    for (i = 0; i < spot_count; i++) {
        memset(spots[i].copies, 0, (size_t)spots[i].from->record.max_count * sizeof *spots[i].copies);
        spots[i].next_at = 0;
        make_copy(&spots[i], 1);
    }
}

/* Drop the things that are gone. Return how many are left, and "at_home" gets 1 when one of them stands at the place. */
static int count_copies(Spot *s, int *at_home)
{
    int k, count = 0;

    *at_home = 0;
    for (k = 0; k < s->from->record.max_count; k++) {
        Copy *c = &s->copies[k];
        const vec3 *pos;

        if (c->life == 0)
            continue;
        if (s->item >= 0 ? sr_items[c->index].active == 0 || actions_item_life(c->index) != c->life
                         : sr_objects[c->index].active == 0 || actions_object_life(c->index) != c->life) {
            c->life = 0;
            continue;
        }
        if (s->item >= 0 && waits[c->index] == c->life && (sr_items[c->index].parent_human != -1 || sr_items[c->index].parent_item != -1))
            waits[c->index] = 0;
        pos = s->item >= 0 ? &sr_items[c->index].pos : &sr_objects[c->index].pos;
        *at_home |= vectordistance(pos, &s->place.pos) < AWAY + (s->object >= 0 ? sr_objecttypes[s->object].radius : 0.0f) &&
                    (s->item < 0 || waits[c->index] == c->life);
        count++;
    }
    return count;
}

/* Say if a new thing fits. Two items can lie at one place. */
static int has_room(const Spot *s)
{
    vec3 center = s->place.pos;
    float radius;
    int i;

    if (s->item >= 0 || prop_is_static(s->object))
        return 1;
    radius = sr_objecttypes[s->object].radius;
    center.y += actions_object_height(s->object);
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        if (sr_objects[i].active != 0 && !prop_is_static(sr_objects[i].type) &&
            vectordistance(&center, &sr_objects[i].pos) < radius + sr_objecttypes[sr_objects[i].type].radius)
            return 0;
    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        if (sr_humans[i].active != 0 && vectordistance(&center, &sr_humans[i].pos) < radius)
            return 0;
    return 1;
}

void placements_tick(void)
{
    int i, at_home;

    now++;
    if (!sr_server || now % STEP != 0)
        return;
    for (i = 0; i < spot_count; i++) {
        Spot *s = &spots[i];
        const PlacementRecord *r = &s->from->record;
        const int count = count_copies(s, &at_home);

        if (r->respawn_time == 0 || at_home || count >= r->max_count) {
            s->next_at = 0;
        } else if (s->next_at == 0) {
            s->next_at = now + (unsigned)r->respawn_time;
        } else if (now >= s->next_at && has_room(s)) {
            make_copy(s, 0);
            s->next_at = 0;
        }
    }
}

int placements_holds(int item)
{
    return waits[item] != 0 && waits[item] == actions_item_life(item);
}
