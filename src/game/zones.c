/* The zones of the map in the game. See zones.h. */
#include "zones.h"

#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "effect_mods.h"
#include "map_places.h"
#include "props.h"
#include "sr_runtime.h"
#include "sr_server.h"
#include "statuses.h"

#define ZONE_STEP 6 /* a zone looks this often, in ticks */
#define HOSPITAL "hospital"

typedef struct Zone {
    const char *mod;
    const ZoneRecord *record;
    Condition condition;
    int status, enter_action, leave_action, enter_effect, leave_effect;
    MapPlaceList places;
    unsigned char inside[SR_HUMAN_CAPACITY];
    unsigned char gave[SR_HUMAN_CAPACITY]; /* the zone gave the status, so it takes it away */
    /* The life of each thing that is inside, or 0. NULL when the zone does not look at them. */
    unsigned *items, *objects;
} Zone;

static Zone **zones; /* only the ones with a rule */
static int zone_count;
static MapPlaceList hospital;
static int hospital_number = -1;
static unsigned now;

/* ---- the records ---- */

static void clear(void)
{
    int i;

    for (i = 0; i < zone_count; i++) {
        map_places_free(&zones[i]->places);
        free(zones[i]->items);
        free(zones[i]->objects);
        free(zones[i]);
    }
    free(zones);
    zones = NULL;
    zone_count = 0;
}

static int looks_at(const ZoneRecord *r, ZoneTrigger trigger)
{
    return r->triggered_by == (int)trigger || r->triggered_by == ZONE_BY_ALL;
}

static int has_rules(const Zone *z)
{
    return z->status != STATUS_NONE || !z->record->allow_weapons || z->enter_action >= 0 || z->leave_action >= 0 || z->enter_effect >= 0 || z->leave_effect >= 0;
}

static Zone *read_zone(const ZoneRecord *r, const char *mod)
{
    Zone *z = calloc(1, sizeof *z);

    if (z == NULL)
        return NULL;
    z->record = r;
    z->mod = mod;
    condition_read(r->condition, &z->condition, NULL, 0);
    condition_find_names(&z->condition, mod, status_find);
    z->status = status_find(mod, r->status);
    z->enter_action = actions_find(mod, r->enter_action);
    z->leave_action = actions_find(mod, r->leave_action);
    z->enter_effect = effect_mods_find(mod, r->enter_effect);
    z->leave_effect = effect_mods_find(mod, r->leave_effect);
    if (!has_rules(z)) {
        free(z);
        return NULL;
    }
    if (looks_at(r, ZONE_BY_ITEM))
        z->items = calloc(SR_ITEM_CAPACITY, sizeof *z->items);
    if (looks_at(r, ZONE_BY_VEHICLE))
        z->objects = calloc(SR_OBJECT_CAPACITY, sizeof *z->objects);
    return z;
}

int zones_reload(void)
{
    int number, count = 0;

    clear();
    hospital_number = mod_game_find(MOD_TARGET_ZONE, HOSPITAL);
    zones = calloc((size_t)map_zone_end(), sizeof *zones);
    if (zones == NULL)
        return 0;
    for (number = 0; number < map_zone_end(); number++) {
        const char *mod;
        const ZoneRecord *r = map_zone(number, &mod);
        Zone *z;

        if (r == NULL)
            continue;
        count += number >= mod_type_zone.game_count;
        z = read_zone(r, mod);
        if (z != NULL)
            zones[zone_count++] = z;
    }
    zones_level_changed();
    return count;
}

void zones_level_changed(void)
{
    int i, number;

    map_places_free(&hospital);
    if (map_zone_is_changed(hospital_number))
        map_places_of_zone(&hospital, hospital_number);
    for (i = 0; i < zone_count; i++) {
        Zone *z = zones[i];

        map_places_free(&z->places);
        for (number = 0; number < map_zone_end() && map_zone(number, NULL) != z->record; number++)
            ;
        if (map_places_of_zone(&z->places, number) == 0 && map_places_ready() && sr_server)
            map_places_warn(z->mod, z->record->name, "location", "the zone does nothing");
    }
}

/* ---- who is inside ---- */

static int is_in(const MapPlaceList *places, const vec3 *pos)
{
    int i;

    for (i = 0; i < places->count; i++)
        if (map_place_has(&places->items[i], pos))
            return 1;
    return 0;
}

static int is_driver(const Human *hu)
{
    return hu->vehicle_id != -1 && hu->vehicle_seat == 0;
}

/* Say if another zone holds the same status for the human. That zone then takes it away. */
static int passes_status(const Zone *from, int human)
{
    int i;

    for (i = 0; i < zone_count; i++)
        if (zones[i] != from && zones[i]->status == from->status && zones[i]->inside[human]) {
            zones[i]->gave[human] = 1;
            return 1;
        }
    return 0;
}

static void leave_status(Zone *z, int human)
{
    const StatusCatalogEntry *entry = status_entry(z->status);

    if (!z->gave[human])
        return;
    z->gave[human] = 0;
    /* A status with a time runs out by itself. */
    if (!passes_status(z, human) && entry != NULL && entry->record.duration == 0)
        human_status_remove(human, z->status);
}

/* A zone for vehicles or items has no event of a human. Its status and its rule for the guns count for each human. */
static void human_event(const Zone *z, int human, int action, int effect)
{
    if (looks_at(z->record, ZONE_BY_HUMAN) || z->record->triggered_by == ZONE_BY_DRIVER)
        actions_thing_event(ACTION_AT_HUMAN, human, action, effect);
}

static void look_at_human(Zone *z, int human)
{
    const Human *hu = &sr_humans[human];
    int inside;

    if (hu->active == 0 || hu->health < 1) {
        z->inside[human] = 0;
        z->gave[human] = 0;
        return;
    }
    inside = is_in(&z->places, &hu->pos) && actions_condition_true(&z->condition, human, -1, -1) &&
             (z->record->triggered_by != ZONE_BY_DRIVER || is_driver(hu));
    if (inside && z->status != STATUS_NONE) {
        if (!human_has_status(human, z->status))
            z->gave[human] = 1;
        human_status_keep(human, z->status);
    }
    if (inside == z->inside[human])
        return;
    z->inside[human] = (unsigned char)inside;
    if (inside) {
        human_event(z, human, z->enter_action, z->enter_effect);
        return;
    }
    leave_status(z, human);
    human_event(z, human, z->leave_action, z->leave_effect);
}

static void look_at_thing(Zone *z, ActionFollow kind, int index, unsigned *held, unsigned life, const vec3 *pos, int human)
{
    const int inside = life != 0 && is_in(&z->places, pos) && actions_condition_true(&z->condition, human, -1, -1);

    if (*held != 0 && *held != life)
        *held = 0;
    if (inside == (*held != 0))
        return;
    *held = inside ? life : 0;
    actions_thing_event(kind, index, inside ? z->enter_action : z->leave_action, inside ? z->enter_effect : z->leave_effect);
}

static void look_at_items(Zone *z)
{
    int i;

    for (i = 0; i < SR_ITEM_CAPACITY; i++) {
        const Item *it = &sr_items[i];

        if (it->active == 0)
            z->items[i] = 0;
        else if (it->parent_human == -1 && it->parent_item == -1)
            look_at_thing(z, ACTION_AT_ITEM, i, &z->items[i], actions_item_life(i), &it->pos, -1);
        else if (z->items[i] != 0) {
            /* A player took it. */
            z->items[i] = 0;
            actions_thing_event(ACTION_AT_ITEM, i, z->leave_action, z->leave_effect);
        }
    }
}

static void look_at_objects(Zone *z)
{
    int i;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        const Object *o = &sr_objects[i];
        const int prop = o->active != 0 && prop_is(o->type);

        if (o->active == 0)
            z->objects[i] = 0;
        else if (!prop || (z->record->triggered_by == ZONE_BY_ALL && !prop_is_static(o->type)))
            look_at_thing(z, ACTION_AT_OBJECT, i, &z->objects[i], actions_object_life(i), &o->pos, actions_driver(i));
    }
}

void zones_tick(void)
{
    int i, k;

    now++;
    if (!sr_server)
        return;
    for (i = 0; i < zone_count; i++) {
        Zone *z = zones[i];

        if ((now + (unsigned)i) % ZONE_STEP != 0 || z->places.count == 0)
            continue;
        for (k = 0; k < SR_HUMAN_CAPACITY; k++)
            look_at_human(z, k);
        if (z->items != NULL)
            look_at_items(z);
        if (z->objects != NULL)
            look_at_objects(z);
    }
}

void zones_human_created(int human)
{
    int i;

    for (i = 0; i < zone_count; i++)
        zones[i]->inside[human] = zones[i]->gave[human] = 0;
}

int zones_allow_weapons(int human)
{
    int i;

    for (i = 0; i < zone_count; i++)
        if (!zones[i]->record->allow_weapons && zones[i]->inside[human])
            return 0;
    return 1;
}

int zones_in_hospital(const Human *human)
{
    return map_zone_is_changed(hospital_number) ? is_in(&hospital, &human->pos) : -1;
}
