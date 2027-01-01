/* The locations of the map in the game. See locations.h. */
#include "locations.h"

#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "effect_mods.h"
#include "map_places.h"
#include "props.h"
#include "sr_runtime.h"
#include "sr_server.h"
#include "statuses.h"

#define LOCATION_STEP 6 /* a location looks this often, in ticks */
#define HOSPITAL "hospital"

typedef struct Location {
    const char *mod;
    const LocationRecord *record;
    Condition condition;
    int status, enter_action, leave_action, enter_effect, leave_effect;
    MapPlaceList places;
    unsigned char inside[SR_HUMAN_CAPACITY];
    unsigned char gave[SR_HUMAN_CAPACITY]; /* the location gave the status, so it takes it away */
    /* The life of each thing that is inside, or 0. NULL when the location does not look at them. */
    unsigned *items, *objects;
} Location;

static Location **locations; /* only the ones with a rule */
static int location_count;
static MapPlaceList hospital;
static int hospital_number = -1;
static unsigned now;

/* ---- the records ---- */

static void clear(void)
{
    int i;

    for (i = 0; i < location_count; i++) {
        map_places_free(&locations[i]->places);
        free(locations[i]->items);
        free(locations[i]->objects);
        free(locations[i]);
    }
    free(locations);
    locations = NULL;
    location_count = 0;
}

static int looks_at(const LocationRecord *r, LocationTrigger trigger)
{
    return r->triggered_by == (int)trigger || r->triggered_by == LOCATION_BY_ALL;
}

static int has_rules(const Location *place)
{
    return place->status != STATUS_NONE || !place->record->allow_weapons || place->enter_action >= 0 || place->leave_action >= 0 || place->enter_effect >= 0 || place->leave_effect >= 0;
}

static Location *read_location(const LocationRecord *r, const char *mod)
{
    Location *place = calloc(1, sizeof *place);

    if (place == NULL)
        return NULL;
    place->record = r;
    place->mod = mod;
    condition_read(r->condition, &place->condition, NULL, 0);
    condition_find_names(&place->condition, mod, actions_condition_name);
    place->status = status_find(mod, r->status);
    place->enter_action = actions_find(mod, r->enter_action);
    place->leave_action = actions_find(mod, r->leave_action);
    place->enter_effect = effect_mods_find(mod, r->enter_effect);
    place->leave_effect = effect_mods_find(mod, r->leave_effect);
    if (!has_rules(place)) {
        free(place);
        return NULL;
    }
    if (looks_at(r, LOCATION_BY_ITEM))
        place->items = calloc(SR_ITEM_CAPACITY, sizeof *place->items);
    if (looks_at(r, LOCATION_BY_VEHICLE))
        place->objects = calloc(SR_OBJECT_CAPACITY, sizeof *place->objects);
    return place;
}

int locations_reload(void)
{
    int number, count = 0;

    clear();
    hospital_number = mod_game_find(MOD_TARGET_LOCATION, HOSPITAL);
    locations = calloc((size_t)map_location_end(), sizeof *locations);
    if (locations == NULL)
        return 0;
    for (number = 0; number < map_location_end(); number++) {
        const char *mod;
        const LocationRecord *r = map_location(number, &mod);
        Location *place;

        if (r == NULL)
            continue;
        count += number >= mod_type_location.game_count;
        place = read_location(r, mod);
        if (place != NULL)
            locations[location_count++] = place;
    }
    locations_level_changed();
    return count;
}

void locations_level_changed(void)
{
    int i, number;

    map_places_free(&hospital);
    if (map_location_is_changed(hospital_number))
        map_places_of_location(&hospital, hospital_number);
    for (i = 0; i < location_count; i++) {
        Location *place = locations[i];

        map_places_free(&place->places);
        for (number = 0; number < map_location_end() && map_location(number, NULL) != place->record; number++)
            ;
        if (map_places_of_location(&place->places, number) == 0 && map_places_ready() && sr_server)
            map_places_warn(place->mod, place->record->name, "location", place->record->place.location, "the location does nothing");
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

/* Say if another location holds the same status for the human. That location then takes it away. */
static int passes_status(const Location *from, int human)
{
    int i;

    for (i = 0; i < location_count; i++)
        if (locations[i] != from && locations[i]->status == from->status && locations[i]->inside[human]) {
            locations[i]->gave[human] = 1;
            return 1;
        }
    return 0;
}

static void leave_status(Location *place, int human)
{
    const StatusCatalogEntry *entry = status_entry(place->status);

    if (!place->gave[human])
        return;
    place->gave[human] = 0;
    /* A status with a time runs out by itself. */
    if (!passes_status(place, human) && entry != NULL && entry->record.duration == 0)
        human_status_remove(human, place->status);
}

/* A location for vehicles or items has no event of a human. Its status and its rule for the guns count for each human. */
static void human_event(const Location *place, int human, int action, int effect)
{
    if (looks_at(place->record, LOCATION_BY_HUMAN) || place->record->triggered_by == LOCATION_BY_DRIVER)
        actions_thing_event(ACTION_AT_HUMAN, human, action, effect);
}

static void look_at_human(Location *place, int human)
{
    const Human *hu = &sr_humans[human];
    int inside;

    if (hu->active == 0 || hu->health < 1) {
        place->inside[human] = 0;
        place->gave[human] = 0;
        return;
    }
    inside = is_in(&place->places, &hu->pos) && actions_condition_true(&place->condition, human, -1, -1) &&
             (place->record->triggered_by != LOCATION_BY_DRIVER || is_driver(hu));
    if (inside && place->status != STATUS_NONE) {
        if (!human_has_status(human, place->status))
            place->gave[human] = 1;
        human_status_keep(human, place->status);
    }
    if (inside == place->inside[human])
        return;
    place->inside[human] = (unsigned char)inside;
    if (inside) {
        human_event(place, human, place->enter_action, place->enter_effect);
        return;
    }
    leave_status(place, human);
    human_event(place, human, place->leave_action, place->leave_effect);
}

static void look_at_thing(Location *place, ActionFollow kind, int index, unsigned *held, unsigned life, const vec3 *pos, int human)
{
    const int inside = life != 0 && is_in(&place->places, pos) && actions_condition_true(&place->condition, human, -1, -1);

    if (*held != 0 && *held != life)
        *held = 0;
    if (inside == (*held != 0))
        return;
    *held = inside ? life : 0;
    actions_thing_event(kind, index, inside ? place->enter_action : place->leave_action, inside ? place->enter_effect : place->leave_effect);
}

static void look_at_items(Location *place)
{
    int i;

    for (i = 0; i < SR_ITEM_CAPACITY; i++) {
        const Item *it = &sr_items[i];

        if (it->active == 0)
            place->items[i] = 0;
        else if (it->parent_human == -1 && it->parent_item == -1)
            look_at_thing(place, ACTION_AT_ITEM, i, &place->items[i], actions_item_life(i), &it->pos, -1);
        else if (place->items[i] != 0) {
            /* A player took it. */
            place->items[i] = 0;
            actions_thing_event(ACTION_AT_ITEM, i, place->leave_action, place->leave_effect);
        }
    }
}

static void look_at_objects(Location *place)
{
    int i;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        const Object *o = &sr_objects[i];
        const int prop = o->active != 0 && prop_is(o->type);

        if (o->active == 0)
            place->objects[i] = 0;
        else if (!prop || (place->record->triggered_by == LOCATION_BY_ALL && !prop_is_static(o->type)))
            look_at_thing(place, ACTION_AT_OBJECT, i, &place->objects[i], actions_object_life(i), &o->pos, actions_driver(i));
    }
}

void locations_tick(void)
{
    int i, k;

    now++;
    if (!sr_server)
        return;
    for (i = 0; i < location_count; i++) {
        Location *place = locations[i];

        if ((now + (unsigned)i) % LOCATION_STEP != 0 || place->places.count == 0)
            continue;
        for (k = 0; k < SR_HUMAN_CAPACITY; k++)
            look_at_human(place, k);
        if (place->items != NULL)
            look_at_items(place);
        if (place->objects != NULL)
            look_at_objects(place);
    }
}

void locations_human_created(int human)
{
    int i;

    for (i = 0; i < location_count; i++)
        locations[i]->inside[human] = locations[i]->gave[human] = 0;
}

int locations_allow_weapons(int human)
{
    int i;

    for (i = 0; i < location_count; i++)
        if (!locations[i]->record->allow_weapons && locations[i]->inside[human])
            return 0;
    return 1;
}

int locations_in_hospital(const Human *human)
{
    return map_location_is_changed(hospital_number) ? is_in(&hospital, &human->pos) : -1;
}
