/* The events, the states and the points of a thing of a mod: a gun, a magazine, a prop, a car, a status, a location, and later a body.
 *
 * A record of any type can have four families of keys:
 *   <event>_effect=<effect>   what shows and sounds when the event happens (effect_records.h)
 *   <event>_action=<action>   what happens in the game (action_records.h). Only the server has these keys
 *   loop.<state>=<sounds>     what sounds all the time that the thing is in the state (sound_records.h). Only the client uses it
 *   point.<name>=x, y, z      a place on the thing, in meters from its center: right, up, back
 * The names of the events are the ones of EntityEvent, and a type of record takes the ones that the game has for it. The names of the
 * states are the ones of EntityState, in the same way. The names of the points are free. The rows of the families are mod_part_look, mod_part_event and
 * mod_part_loop (mod_parts.h). The code has no dependency on the game.
 */
#ifndef SR_ENTITY_LOOK_H
#define SR_ENTITY_LOOK_H

#include <stddef.h>
#include <stdint.h>

#include "mod_keys.h"

#define LOOK_NAME_SIZE MOD_WORD_SIZE
#define LOOK_EVENTS_MAX 32
#define LOOK_LOOPS_MAX 8
#define LOOK_LOOP_SOUNDS 8
#define LOOK_LOOP_SIZE 256
#define LOOK_POINTS_MAX 16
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
    EVENT_ATTACH, /* the item goes on a mount, or an item goes on a mount of it */
    EVENT_DETACH,
    EVENT_STORE, /* the item goes into a container, or an item goes into it */
    EVENT_RETRIEVE,
    EVENT_OPEN,
    EVENT_CLOSE,
    EVENT_LOCKED, /* a player tries to open a locked door or container, or to put a thing in it */
    EVENT_RING, /* a phone that someone calls, again for each ring */
    EVENT_DIAL, /* a player types a digit on a phone */
    /* A prop. It also has use, open, close, locked, store and retrieve. */
    EVENT_DAMAGE,
    EVENT_DESTROY,
    /* A vehicle. */
    EVENT_ENGINE_START,
    EVENT_ENGINE_STOP,
    /* A bullet, or the gun that fired it. */
    EVENT_HIT,
    EVENT_HIT_WALL,
    EVENT_HIT_BODY,
    EVENT_HIT_METAL,
    EVENT_HIT_VEHICLE,
    EVENT_EXPIRE,
    /* A status of a player. */
    EVENT_START,
    EVENT_TICK,
    EVENT_END,
    ENTITY_EVENT_COUNT /* at most 64, because EntityEvents has 64 bits */
} EntityEvent;

typedef uint64_t EntityEvents; /* a set of events */

#define ITEM_EVENT_COUNT EVENT_DAMAGE
#define OBJECT_EVENT_COUNT EVENT_HIT /* the events that a thing has itself, and not a bullet */
#define EVENT_BIT(event) ((EntityEvents)1 << (event))
#define ITEM_OWN_EVENTS (EVENT_BIT(ITEM_EVENT_COUNT) - 1u)
#define ITEM_EVENTS (ITEM_OWN_EVENTS | (EVENT_BIT(EVENT_EXPIRE) - EVENT_BIT(EVENT_HIT)))
#define VEHICLE_EVENTS (EVENT_BIT(EVENT_ENGINE_START) | EVENT_BIT(EVENT_ENGINE_STOP))
#define PROP_EVENTS (EVENT_BIT(EVENT_USE) | EVENT_BIT(EVENT_STORE) | EVENT_BIT(EVENT_RETRIEVE) | EVENT_BIT(EVENT_OPEN) | EVENT_BIT(EVENT_CLOSE) | \
                     EVENT_BIT(EVENT_LOCKED) | EVENT_BIT(EVENT_DAMAGE) | EVENT_BIT(EVENT_DESTROY))
#define BULLET_EVENTS (EVENT_BIT(EVENT_START) - EVENT_BIT(EVENT_HIT))
#define STATUS_EVENTS (EVENT_BIT(EVENT_START) | EVENT_BIT(EVENT_TICK) | EVENT_BIT(EVENT_END))

/* What a thing can be for a time. The words are in entity_look.c, in this order. */
typedef enum EntityState {
    ENTITY_ALWAYS, /* the thing exists, a status is on the player, or a location is on the map */
    ENTITY_HELD,   /* an item in a hand */
    ENTITY_OPEN,   /* a door, a chest or a container */
    ENTITY_LOCKED,
    ENTITY_ENGINE, /* a vehicle with the engine on */
    ENTITY_SKID,   /* a vehicle with a tire that slides */
    ENTITY_INSIDE, /* the player who hears it is in the location */
    /* The game itself (type=ui). */
    ENTITY_MAIN_MENU,
    ENTITY_LOBBY,     /* the wait before a round */
    ENTITY_ROUND,
    ENTITY_ROUND_END, /* the screen after a round */
    ENTITY_ACTIVE,    /* a mission of the player who hears it */
    ENTITY_STATE_COUNT
} EntityState;

#define STATE_BIT(state) (1u << (state))
#define ITEM_STATES (STATE_BIT(ENTITY_ALWAYS) | STATE_BIT(ENTITY_HELD) | STATE_BIT(ENTITY_OPEN) | STATE_BIT(ENTITY_LOCKED))
#define PROP_STATES (STATE_BIT(ENTITY_ALWAYS) | STATE_BIT(ENTITY_OPEN) | STATE_BIT(ENTITY_LOCKED))
#define VEHICLE_STATES (STATE_BIT(ENTITY_ALWAYS) | STATE_BIT(ENTITY_ENGINE) | STATE_BIT(ENTITY_SKID))
#define STATUS_STATES STATE_BIT(ENTITY_ALWAYS)
#define LOCATION_STATES (STATE_BIT(ENTITY_ALWAYS) | STATE_BIT(ENTITY_INSIDE))
#define MISSION_STATES STATE_BIT(ENTITY_ACTIVE)
#define UI_STATES (STATE_BIT(ENTITY_MAIN_MENU) | STATE_BIT(ENTITY_LOBBY) | STATE_BIT(ENTITY_ROUND) | STATE_BIT(ENTITY_ROUND_END))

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

/* The sounds of a state. The name comes first, as in each list of keys (ModList). */
typedef struct LookLoop {
    char name[LOOK_NAME_SIZE];
    char sounds[LOOK_LOOP_SIZE]; /* names with commas between them. Empty: the key has the value none */
} LookLoop;

typedef struct LookLoops {
    int count;
    LookLoop list[LOOK_LOOPS_MAX];
} LookLoops;

typedef struct EntityLook {
    int event_count;
    int point_count;
    LookEvent events[LOOK_EVENTS_MAX];
    LookPoint points[LOOK_POINTS_MAX];
} EntityLook;

/* The readers of the families (ModKeyRead). "field" is the EntityLook. */
int entity_look_read_event(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);
int entity_look_read_action(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);
int entity_look_read_point(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);

/* The effect and the action of an event, or NULL when the record does not name one. */
const char *entity_look_event(const EntityLook *look, const char *name);
const char *entity_look_action(const EntityLook *look, const char *name);

/* Say if a name is one of "events" (EVENT_BIT), and the text for a name that is not. */
int entity_event_known(const char *name, EntityEvents events);
void entity_event_unknown(const char *name, const char *key, EntityEvents events, char *why, size_t why_size);

/* Say if each event of the record is one of "events" (EVENT_BIT). Return 1, or 0 with a text in "why". */
int entity_look_check(const EntityLook *look, EntityEvents events, char *why, size_t why_size);

/* The sounds of a state: NULL with no key, and an empty text for none. */
const char *entity_look_loop(const LookLoops *loops, EntityState state);
/* Say if each state of the record is one of "states" (STATE_BIT). Return 1, or 0 with a text in "why". */
int entity_loops_check(const LookLoops *loops, unsigned states, char *why, size_t why_size);

/* The place of a point, or NULL when the record does not have it. */
const float *entity_look_point(const EntityLook *look, const char *name);

#endif /* SR_ENTITY_LOOK_H */
