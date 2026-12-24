/* The events and the points of a thing of a mod. See entity_look.h. */
#include "entity_look.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"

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

LookKey entity_look_read(EntityLook *look, const char *key, const char *value, const char **why)
{
    if (starts_with(key, "on_")) {
        LookEvent *event = &look->events[look->event_count];

        key += 3;
        *why = !plain_name_ok(key)                        ? "invalid event name"
               : entity_look_event(look, key) != NULL     ? "duplicate event"
               : look->event_count >= LOOK_EVENTS_MAX     ? "too many events"
               : !look_ref_ok(value)                      ? "invalid effect name"
                                                          : NULL;
        if (*why != NULL)
            return LOOK_KEY_WRONG;
        strcpy(event->name, key);
        strcpy(event->effect, value);
        look->event_count++;
        return LOOK_KEY_TAKEN;
    }
    if (starts_with(key, "point.")) {
        LookPoint *point = &look->points[look->point_count];
        float place[3];

        key += 6;
        *why = !plain_name_ok(key)                                 ? "invalid point name"
               : entity_look_point(look, key) != NULL              ? "duplicate point"
               : look->point_count >= LOOK_POINTS_MAX              ? "too many points"
               : !look_read_vec3(value, LOOK_POINT_LIMIT, place)   ? "invalid point, expected x, y, z"
                                                                   : NULL;
        if (*why != NULL)
            return LOOK_KEY_WRONG;
        strcpy(point->name, key);
        memcpy(point->place, place, sizeof place);
        look->point_count++;
        return LOOK_KEY_TAKEN;
    }
    return LOOK_KEY_OTHER;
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
