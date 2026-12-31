/* The events and the points of a thing of a mod. See entity_look.h. */
#include "entity_look.h"

#include <stdio.h>
#include <string.h>

#include "mod_keys.h"

static const char *const event_names[ENTITY_EVENT_COUNT] = {
    "use", "use_release", "use2", "use2_release", "fire", "load", "unload", "pickup", "drop", "equip", "unequip", "land", "attach", "detach",
    "store", "retrieve", "open", "close", "locked", "ring", "dial", "damage", "destroy", "engine_start", "engine_stop",
    "hit", "hit_wall", "hit_body", "hit_metal", "hit_vehicle", "expire",
    "start", "tick", "end",
};

static const char *const state_names[ENTITY_STATE_COUNT] = {"always", "held", "open", "locked", "engine", "skid", "occupied", "brake", "broken", "inside", "main_menu", "lobby", "round", "round_end", "active"};

const char *entity_event_name(EntityEvent event)
{
    return event_names[event];
}

const char *entity_state_name(EntityState state)
{
    return state_names[state];
}

int entity_state_number(const char *name)
{
    uint32_t hash = 2166136261u; /* FNV-1a */
    int i;

    for (i = 0; i < ENTITY_STATE_COUNT; i++)
        if (mod_name_equal(state_names[i], name))
            return i;
    for (; *name != 0; name++)
        hash = (hash ^ (uint32_t)(*name >= 'A' && *name <= 'Z' ? *name + 32 : *name)) * 16777619u;
    return (int)(hash >> 2 | 0x40000000u);
}

int entity_event_find(const char *name)
{
    int i;

    for (i = 0; i < ENTITY_EVENT_COUNT; i++)
        if (mod_name_equal(event_names[i], name))
            return i;
    return -1;
}

int entity_event_known(const char *name, EntityEvents events)
{
    const int number = entity_event_find(name);

    return number >= 0 && (events & EVENT_BIT(number)) != 0;
}

void entity_event_unknown(const char *name, const char *key, EntityEvents events, char *why, size_t why_size)
{
    MessageMatch match;
    int k;

    message_match_start(&match, name);
    for (k = 0; k < ENTITY_EVENT_COUNT; k++)
        if ((events & EVENT_BIT(k)) != 0)
            message_match_add(&match, event_names[k]);
    snprintf(why, why_size, "%s: ", key);
    message_not_found(why + strlen(why), why_size - strlen(why), "event", name, &match, NULL);
}

int entity_look_check(const EntityLook *look, EntityEvents events, char *why, size_t why_size)
{
    int i;

    for (i = 0; i < look->event_count; i++) {
        const LookEvent *event = &look->events[i];
        char key[LOOK_NAME_SIZE + 8];

        if (entity_event_known(event->name, events))
            continue;
        snprintf(key, sizeof key, "%s_%s", event->name, event->effect[0] != 0 ? "effect" : "action");
        entity_event_unknown(event->name, key, events, why, why_size);
        return 0;
    }
    return 1;
}

/* The rules of a name of a family: its letters, no name twice, and room for it. Return 1 when the name is good. */
static int name_good(const char *name, const char *part, const char *form, int twice, int count, int most, const char *what, char *why, size_t why_size)
{
    char expected[96];

    if (!mod_word_ok(part, LOOK_NAME_SIZE)) {
        snprintf(expected, sizeof expected, "%s with letters, digits and _ (max %d)", form, LOOK_NAME_SIZE - 1);
        message_invalid(why, why_size, "key", name, expected);
    } else if (twice) {
        message_name(why, why_size, "duplicate key", name, NULL);
    } else if (count >= most) {
        snprintf(why, why_size, "too many %s (max %d)", what, most);
    } else {
        return 1;
    }
    return 0;
}

static LookEvent *find_event(EntityLook *look, const char *name)
{
    int i;

    for (i = 0; i < look->event_count; i++)
        if (mod_name_equal(look->events[i].name, name))
            return &look->events[i];
    return NULL;
}

/* The event of a key. An event can have an effect and an action, so the second key finds the event of the first one. */
static LookEvent *event_for(EntityLook *look, const char *name, const char *part, const char *form, int action, const char *value, char *why, size_t why_size)
{
    LookEvent *event = find_event(look, part);
    const int twice = event != NULL && (action ? event->action : event->effect)[0] != 0;

    if (!name_good(name, part, form, twice, event != NULL ? 0 : look->event_count, LOOK_EVENTS_MAX, "events", why, why_size) || !mod_ref_ok(value))
        return NULL;
    if (event == NULL) {
        event = &look->events[look->event_count++];
        strcpy(event->name, part);
    }
    return event;
}

int entity_look_read_event(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    LookEvent *event = event_for(field, name, part, "<event>_effect", 0, value, why, why_size);

    if (event == NULL)
        return 0;
    strcpy(event->effect, value);
    return 1;
}

int entity_look_read_action(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    LookEvent *event = event_for(field, name, part, "<event>_action", 1, value, why, why_size);

    if (event == NULL)
        return 0;
    strcpy(event->action, value);
    return 1;
}

static const float *place_of(const LookPoint *list, int count, const char *name)
{
    int i;

    for (i = 0; i < count; i++)
        if (mod_name_equal(list[i].name, name))
            return list[i].place;
    return NULL;
}

static int add_place(LookPoint *list, int *count, const char *part, const char *value)
{
    LookPoint *point = &list[*count];

    if (!mod_read_vec3(value, MOD_UNIT_LENGTH, -LOOK_POINT_LIMIT, LOOK_POINT_LIMIT, point->place))
        return 0;
    strcpy(point->name, part);
    ++*count;
    return 1;
}

int entity_look_read_point(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    EntityLook *look = field;

    return name_good(name, part, "point.<name>", place_of(look->points, look->point_count, part) != NULL, look->point_count, LOOK_POINTS_MAX,
                     "points", why, why_size) &&
           add_place(look->points, &look->point_count, part, value);
}

int look_place_read(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    LookPlace *place = field;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    memset(place, 0, sizeof *place);
    if (strchr(value, ',') != NULL) {
        place->has_place = 1;
        return mod_read_vec3(value, MOD_UNIT_LENGTH, -LOOK_PLACE_LIMIT, LOOK_PLACE_LIMIT, place->place);
    }
    if (!mod_word_ok(value, sizeof place->name))
        return 0;
    strcpy(place->name, value);
    return 1;
}

const char *entity_look_event(const EntityLook *look, const char *name)
{
    int i;

    for (i = 0; look != NULL && i < look->event_count; i++)
        if (mod_name_equal(look->events[i].name, name))
            return look->events[i].effect[0] != 0 ? look->events[i].effect : NULL;
    return NULL;
}

const char *entity_look_action(const EntityLook *look, const char *name)
{
    int i;

    for (i = 0; look != NULL && i < look->event_count; i++)
        if (mod_name_equal(look->events[i].name, name))
            return look->events[i].action[0] != 0 ? look->events[i].action : NULL;
    return NULL;
}

const char *entity_look_loop(const LookLoops *loops, int state)
{
    int i;

    for (i = 0; i < loops->count; i++)
        if (entity_state_number(loops->list[i].name) == state)
            return loops->list[i].sounds;
    return NULL;
}

int entity_loops_check(const LookLoops *loops, unsigned states, char *why, size_t why_size)
{
    const char *known[ENTITY_STATE_COUNT + 1] = {0};
    char expected[MESSAGE_SIZE];
    int i, k, count = 0;

    for (k = 0; k < ENTITY_STATE_COUNT; k++)
        if ((states & STATE_BIT(k)) != 0)
            known[count++] = state_names[k];
    for (i = 0; i < loops->count; i++) {
        for (k = 0; k < count && !mod_name_equal(loops->list[i].name, known[k]); k++)
            ;
        if (k < count)
            continue;
        snprintf(why, why_size, "loop.%s: ", loops->list[i].name);
        message_list(expected, sizeof expected, known, count);
        message_invalid(why + strlen(why), why_size - strlen(why), "state", loops->list[i].name, expected);
        return 0;
    }
    return 1;
}

const float *entity_look_point(const EntityLook *look, const char *name)
{
    return look != NULL ? place_of(look->points, look->point_count, name) : NULL;
}
