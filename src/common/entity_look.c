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

int entity_look_read_point(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    EntityLook *look = field;
    LookPoint *point;
    float place[3];

    if (!name_good(name, part, "point.<name>", entity_look_point(look, part) != NULL, look->point_count, LOOK_POINTS_MAX, "points", why, why_size) ||
        !mod_read_vec3(value, MOD_UNIT_LENGTH, -LOOK_POINT_LIMIT, LOOK_POINT_LIMIT, place))
        return 0;
    point = &look->points[look->point_count++];
    strcpy(point->name, part);
    memcpy(point->place, place, sizeof place);
    return 1;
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
    int i;

    for (i = 0; look != NULL && i < look->point_count; i++)
        if (mod_name_equal(look->points[i].name, name))
            return look->points[i].place;
    return NULL;
}
