/* The events and the points of a thing of a mod: a gun, a magazine, and later a car or a body.
 *
 * A record of any type can have three families of keys, and each family takes any name:
 *   <event>_effect=<effect>   what shows and sounds when the event happens (effect_records.h)
 *   <event>_action=<action>   what happens in the game (action_records.h). Only the server has these keys
 *   point.<name>=x, y, z      a place on the thing, in meters from its center: right, up, back
 * A thing that holds other items has one more family, mount.<name>=x, y, z: the center of the item that it holds there.
 * The names of the events are the ones of EntityEvent, and a type of record takes the ones that the game has for it. The names of the points and
 * the mounts are free. The rows of the families are mod_part_look and mod_part_event (mod_parts.h). The code has no dependency on the game.
 */
#ifndef SR_ENTITY_LOOK_H
#define SR_ENTITY_LOOK_H

#include <stddef.h>

#include "mod_names.h"

#define LOOK_NAME_SIZE 24
#define LOOK_EVENTS_MAX 20
#define LOOK_POINTS_MAX 16
#define LOOK_MOUNTS_MAX 8
#define LOOK_POINT_LIMIT 32.0

/* The events of a thing. The words are in entity_look.c, in this order. The first ones happen to an item. */
typedef enum EntityEvent {
    EVENT_USE,
    EVENT_USE_RELEASE,
    EVENT_USE2,
    EVENT_USE2_RELEASE,
    EVENT_FIRE,
    EVENT_LOAD,
    EVENT_UNLOAD,
    EVENT_PICKUP,
    EVENT_DROP,
    EVENT_EQUIP,
    EVENT_UNEQUIP,
    EVENT_LAND,
    /* A bullet, or the gun that fired it. */
    EVENT_HIT,
    EVENT_HIT_WALL,
    EVENT_HIT_BODY,
    EVENT_HIT_METAL,
    EVENT_HIT_VEHICLE,
    EVENT_EXPIRE,
    ENTITY_EVENT_COUNT
} EntityEvent;

#define ITEM_EVENT_COUNT EVENT_HIT
#define EVENT_BIT(event) (1u << (event))
#define ITEM_EVENTS (EVENT_BIT(EVENT_EXPIRE) - 1u)
#define BULLET_EVENTS (EVENT_BIT(ENTITY_EVENT_COUNT) - EVENT_BIT(EVENT_HIT))

const char *entity_event_name(EntityEvent event);
int entity_event_find(const char *name); /* or -1 */

typedef struct LookEvent {
    char name[LOOK_NAME_SIZE];
    char effect[MOD_REF_SIZE]; /* MOD_NONE shows nothing. An event with no key keeps the look of the base game, and this is empty */
    char action[MOD_REF_SIZE]; /* or empty */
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
int entity_look_read_action(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);
int entity_look_read_point(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);
int entity_look_read_mount(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);

/* The effect and the action of an event, or NULL when the record does not name one. */
const char *entity_look_event(const EntityLook *look, const char *name);
const char *entity_look_action(const EntityLook *look, const char *name);

/* Say if each event of the record is one of "events" (EVENT_BIT). Return 1, or 0 with a text in "why". */
int entity_look_check(const EntityLook *look, unsigned events, char *why, size_t why_size);

/* The place of a point, or NULL when the record does not have it. A mount is a point too: an effect can start at it. */
const float *entity_look_point(const EntityLook *look, const char *name);
const float *entity_look_mount(const EntityLook *look, const char *name);

#endif /* SR_ENTITY_LOOK_H */
