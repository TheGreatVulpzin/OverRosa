/* The events and the points of a thing of a mod. See entity_look.h. */
#include "entity_look.h"

#include <stdio.h>
#include <string.h>

#include "mod_keys.h"

static const char *const event_names[ENTITY_EVENT_COUNT] = {
    "use", "use_release", "use2", "use2_release", "fire", "load", "unload", "pickup", "drop", "equip", "unequip", "land",
    "hit", "hit_wall", "hit_body", "hit_metal", "hit_vehicle", "expire",
};

const char *entity_event_name(EntityEvent event)
{
    return event_names[event];
}

int entity_event_find(const char *name)
{
    int i;

    for (i = 0; i < ENTITY_EVENT_COUNT; i++)
        if (mod_name_equal(event_names[i], name))
            return i;
    return -1;
}

int entity_look_check(const EntityLook *look, unsigned events, char *why, size_t why_size)
{
    MessageMatch match;
    int i, k;

    for (i = 0; i < look->event_count; i++) {
        const LookEvent *event = &look->events[i];
        const int number = entity_event_find(event->name);

        if (number >= 0 && (events & EVENT_BIT(number)) != 0)
            continue;
        message_match_start(&match, event->name);
        for (k = 0; k < ENTITY_EVENT_COUNT; k++)
            if ((events & EVENT_BIT(k)) != 0)
                message_match_add(&match, event_names[k]);
        snprintf(why, why_size, "%s_%s: ", event->name, event->effect[0] != 0 ? "effect" : "action");
        message_not_found(why + strlen(why), why_size - strlen(why), "event", event->name, &match, NULL);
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

int entity_look_read_mount(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    EntityLook *look = field;

    return name_good(name, part, "mount.<name>", entity_look_mount(look, part) != NULL, look->mount_count, LOOK_MOUNTS_MAX, "mounts", why, why_size) &&
           add_place(look->mounts, &look->mount_count, part, value);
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

const float *entity_look_point(const EntityLook *look, const char *name)
{
    const float *place = look != NULL ? place_of(look->points, look->point_count, name) : NULL;

    return place != NULL ? place : entity_look_mount(look, name);
}

const float *entity_look_mount(const EntityLook *look, const char *name)
{
    return look != NULL ? place_of(look->mounts, look->mount_count, name) : NULL;
}
