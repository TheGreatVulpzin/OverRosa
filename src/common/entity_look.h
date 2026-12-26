/* The events and the points of a thing of a mod: a gun, a magazine, and later a car or a body.
 *
 * A record of any type can have two families of keys, and each family takes any name:
 *   <event>_effect=<effect>   what shows and sounds when the event happens (effect_records.h)
 *   point.<name>=x, y, z      a place on the thing, in meters from its center: right, up, back
 * A thing that holds other items has a third family, mount.<name>=x, y, z: the center of the item that it holds there.
 * The game plays the events that it knows (fire, load, unload and the hits of a bullet). A name that the game does not know is not an
 * error, because a script can use its own names. The rows of the two families are mod_part_look (mod_parts.h). The code has no dependency on
 * the game.
 */
#ifndef SR_ENTITY_LOOK_H
#define SR_ENTITY_LOOK_H

#include <stddef.h>

#include "mod_names.h"

#define LOOK_NAME_SIZE 24
#define LOOK_EVENTS_MAX 16
#define LOOK_POINTS_MAX 16
#define LOOK_MOUNTS_MAX 8
#define LOOK_POINT_LIMIT 32.0

typedef struct LookEvent {
    char name[LOOK_NAME_SIZE];
    char effect[MOD_REF_SIZE]; /* MOD_NONE shows nothing. An event with no key keeps the look of the base game */
} LookEvent;

typedef struct LookPoint {
    char name[LOOK_NAME_SIZE];
    float place[3];
} LookPoint;

typedef struct EntityLook {
    int event_count;
    int point_count;
    int mount_count;
    LookEvent events[LOOK_EVENTS_MAX];
    LookPoint points[LOOK_POINTS_MAX];
    LookPoint mounts[LOOK_MOUNTS_MAX];
} EntityLook;

/* The readers of the families (ModKeyRead). "field" is the EntityLook. */
int entity_look_read_event(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);
int entity_look_read_point(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);
int entity_look_read_mount(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);

/* The effect of an event, or NULL when the record does not name it. */
const char *entity_look_event(const EntityLook *look, const char *name);

/* The place of a point, or NULL when the record does not have it. A mount is a point too: an effect can start at it. */
const float *entity_look_point(const EntityLook *look, const char *name);
const float *entity_look_mount(const EntityLook *look, const char *name);

#endif /* SR_ENTITY_LOOK_H */
