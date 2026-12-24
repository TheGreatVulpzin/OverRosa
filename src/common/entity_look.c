/* The events and the points of a thing of a mod. See entity_look.h. */
#include "entity_look.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"
#include "mod_message.h"

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* Say if "text" starts with "prefix" (no case). */
static int starts_with(const char *text, const char *prefix)
{
    for (; *prefix != 0; text++, prefix++)
        if (lower((unsigned char)*text) != *prefix)
            return 0;
    return 1;
}

static int equal_no_case(const char *a, const char *b)
{
    for (; *a != 0 && lower((unsigned char)*a) == lower((unsigned char)*b); a++, b++)
        ;
    return lower((unsigned char)*a) == lower((unsigned char)*b);
}

/* The name of an event or a point: letters, digits and the underscore. */
static int plain_name_ok(const char *name)
{
    size_t i, n = strlen(name);

    if (n == 0 || n >= LOOK_NAME_SIZE)
        return 0;
    for (i = 0; i < n; i++) {
        const int c = lower((unsigned char)name[i]);

        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
            return 0;
    }
    return 1;
}

int look_ref_ok(const char *ref)
{
    const char *colon = strchr(ref, ':');
    char mod[LOOK_REF_SIZE];

    if (strlen(ref) >= LOOK_REF_SIZE || strchr(ref, ' ') != NULL)
        return 0;
    if (colon == NULL)
        return sr_name_ok(ref);
    memcpy(mod, ref, (size_t)(colon - ref));
    mod[colon - ref] = 0;
    return sr_name_ok(mod) && strchr(colon + 1, ':') == NULL && sr_name_ok(colon + 1);
}

int look_read_vec3(const char *text, double limit, float out[3])
{
    int axis;

    for (axis = 0; axis < 3; axis++) {
        char *end;
        const double v = strtod(text, &end);

        if (end == text || !isfinite(v) || v < -limit || v > limit)
            return 0;
        while (*end == ' ' || *end == '\t')
            end++;
        if (*end != (axis < 2 ? ',' : 0))
            return 0;
        out[axis] = (float)v;
        text = end + 1;
    }
    return 1;
}

LookKey entity_look_read(EntityLook *look, const char *key, const char *value, char *why, size_t why_size)
{
    char expected[96];

    why[0] = 0;
    if (starts_with(key, "on_")) {
        const char *name = key + 3;

        if (!plain_name_ok(name)) {
            snprintf(expected, sizeof expected, "on_<event> with letters, digits and _ (max %d)", LOOK_NAME_SIZE - 1);
            message_invalid(why, why_size, "key", key, expected);
        } else if (entity_look_event(look, name) != NULL) {
            message_name(why, why_size, "duplicate key", key, NULL);
        } else if (look->event_count >= LOOK_EVENTS_MAX) {
            snprintf(why, why_size, "too many events (max %d)", LOOK_EVENTS_MAX);
        } else if (!look_ref_ok(value)) {
            message_value(why, why_size, key, value, LOOK_EXPECT_REF);
        } else {
            LookEvent *event = &look->events[look->event_count++];

            strcpy(event->name, name);
            strcpy(event->effect, value);
        }
    } else if (starts_with(key, "point.")) {
        const char *name = key + 6;
        float place[3];

        if (!plain_name_ok(name)) {
            snprintf(expected, sizeof expected, "point.<name> with letters, digits and _ (max %d)", LOOK_NAME_SIZE - 1);
            message_invalid(why, why_size, "key", key, expected);
        } else if (entity_look_point(look, name) != NULL) {
            message_name(why, why_size, "duplicate key", key, NULL);
        } else if (look->point_count >= LOOK_POINTS_MAX) {
            snprintf(why, why_size, "too many points (max %d)", LOOK_POINTS_MAX);
        } else if (!look_read_vec3(value, LOOK_POINT_LIMIT, place)) {
            message_vec3(expected, sizeof expected, -LOOK_POINT_LIMIT, LOOK_POINT_LIMIT);
            message_value(why, why_size, key, value, expected);
        } else {
            LookPoint *point = &look->points[look->point_count++];

            strcpy(point->name, name);
            memcpy(point->place, place, sizeof place);
        }
    } else {
        return LOOK_KEY_OTHER;
    }
    return why[0] != 0 ? LOOK_KEY_WRONG : LOOK_KEY_TAKEN;
}

const char *entity_look_event(const EntityLook *look, const char *name)
{
    int i;

    for (i = 0; look != NULL && i < look->event_count; i++)
        if (equal_no_case(look->events[i].name, name))
            return look->events[i].effect;
    return NULL;
}

const float *entity_look_point(const EntityLook *look, const char *name)
{
    int i;

    for (i = 0; look != NULL && i < look->point_count; i++)
        if (equal_no_case(look->points[i].name, name))
            return look->points[i].place;
    return NULL;
}
