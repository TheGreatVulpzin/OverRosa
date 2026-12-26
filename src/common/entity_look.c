/* The events and the points of a thing of a mod. See entity_look.h. */
#include "entity_look.h"

#include <stdio.h>
#include <string.h>

#include "mod_keys.h"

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

int entity_look_read_event(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    EntityLook *look = field;
    LookEvent *event;

    if (!name_good(name, part, "<event>_effect", entity_look_event(look, part) != NULL, look->event_count, LOOK_EVENTS_MAX, "events", why, why_size) ||
        !mod_ref_ok(value))
        return 0;
    event = &look->events[look->event_count++];
    strcpy(event->name, part);
    strcpy(event->effect, value);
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
            return look->events[i].effect;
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
