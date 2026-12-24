/* The events and the points of a thing of a mod: a gun, a magazine, and later a car or a body.
 *
 * A record of any type can have two families of keys, and each family takes any name:
 *   on_<event>=<effect>     what shows and sounds when the event happens (effect_records.h)
 *   point.<name>=x, y, z    a place on the thing, in meters from its center: right, up, back
 * The game plays the events that it knows (fire, load, unload and the hits of a bullet). A name that the game does not know is not an
 * error, because a script can use its own names. The code has no dependency on the game.
 */
#ifndef SR_ENTITY_LOOK_H
#define SR_ENTITY_LOOK_H

#include <stddef.h>

#define LOOK_NAME_SIZE 24
/* "<name>", "<mod id>:<name>" or "base:<name>". */
#define LOOK_REF_SIZE 128
#define LOOK_EVENTS_MAX 16
#define LOOK_POINTS_MAX 16
#define LOOK_POINT_LIMIT 32.0

/* The words after "expected" for the name of an effect. */
#define LOOK_EXPECT_REF "none, an effect name or mod:name"

/* The effect of an event that shows nothing. An event with no key keeps the look of the base game. */
#define LOOK_REF_NONE "none"
/* The names of the base game come after this word. It wins over a mod with the same id. */
#define LOOK_BASE_MOD "base"

typedef struct LookEvent {
    char name[LOOK_NAME_SIZE];
    char effect[LOOK_REF_SIZE];
} LookEvent;

typedef struct LookPoint {
    char name[LOOK_NAME_SIZE];
    float place[3];
} LookPoint;

typedef struct EntityLook {
    int event_count;
    int point_count;
    LookEvent events[LOOK_EVENTS_MAX];
    LookPoint points[LOOK_POINTS_MAX];
} EntityLook;

typedef enum LookKey {
    LOOK_KEY_OTHER, /* the key is not of these two families */
    LOOK_KEY_TAKEN,
    LOOK_KEY_WRONG  /* a wrong name or value, a name that comes twice, or too many of them. "why" has the text of the issue */
} LookKey;

/* Read one key of a record. */
LookKey entity_look_read(EntityLook *look, const char *key, const char *value, char *why, size_t why_size);

/* The effect of an event, or NULL when the record does not name it. */
const char *entity_look_event(const EntityLook *look, const char *name);

/* The place of a point, or NULL when the record does not have it. */
const float *entity_look_point(const EntityLook *look, const char *name);

/* Say if a text can name an effect: LOOK_REF_NONE, "<name>" or "<mod id>:<name>". */
int look_ref_ok(const char *ref);

/* Three numbers with commas between them, each from -limit to limit. Return 1 when the text is good. */
int look_read_vec3(const char *text, double limit, float out[3]);

#endif /* SR_ENTITY_LOOK_H */
