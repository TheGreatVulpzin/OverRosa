/* The own states of a thing of a mod, and the lights and the parts that show them. An item, a vehicle and a prop can have these families of keys:
 *
 *   state.<name>=on, off     a state that the mod makes, and its value on a new thing. action=set_state changes it (action_records.h)
 *   light.<name>.<key>       a light on the thing: a lamp, a siren, the beam of a flashlight
 *   part.<name>.<key>        one more model on the thing, such as a light bar, a sign or a propeller
 *
 * A light and a part have a condition, so they show only in a state: condition=state.siren. The states of the game (EntityState) are good there too:
 * state.open, state.engine, state.occupied. A sound and an effect that go on in a state are loop.<state> (entity_look.h). The rows are
 * mod_part_states. The code has no dependency on the game.
 */
#ifndef SR_MOD_STATES_H
#define SR_MOD_STATES_H

#include "entity_look.h"
#include "mod_condition.h"
#include "mod_keys.h"

#define STATES_MAX 32 /* the values are the bits of one number */
#define LIGHTS_MAX 16
#define PARTS_MAX 16
#define LIGHT_PATTERN_MAX 32

typedef struct ModState {
    char name[MOD_WORD_SIZE];
    int on; /* on a new thing */
} ModState;

typedef struct ModLight {
    char name[MOD_WORD_SIZE];
    LookPlace attach_point; /* not set: the center of the thing */
    char condition[CONDITION_SIZE];
    float color[3];
    float range; /* where the light ends */
    float brightness;
    float cone_angle; /* the whole width of the beam in degrees. 0: to all sides */
    float direction[3]; /* right, up, back */
    int pattern_count;  /* 0: it does not blink */
    float pattern[LIGHT_PATTERN_MAX]; /* a part of the brightness for each step */
    int pattern_step; /* ticks */
    float flare_size;
} ModLight;

typedef struct ModPart {
    char name[MOD_WORD_SIZE];
    char model[MOD_REF_SIZE];
    char texture[MOD_REF_SIZE]; /* empty: the picture of the thing */
    LookPlace attach_point;
    char condition[CONDITION_SIZE];
    float rotation[3]; /* degrees around the right, up and back axes, in this order */
    float spin;        /* turns in each second */
    float spin_axis[3];
} ModPart;

typedef struct ModStates {
    int state_count, light_count, part_count;
    ModState states[STATES_MAX];
    ModLight lights[LIGHTS_MAX];
    ModPart parts[PARTS_MAX];
} ModStates;

extern const ModKey mod_part_states[18];
/* The keys of a light that stands alone (type=light in map_records.h). They fill a ModLight, with no name and no attach point. */
extern const ModKey mod_part_light[9];
int mod_light_check(const ModLight *light, char *why, size_t why_size);

/* The rules of the three families and of the names of the states in loop.<state>. "states" are the states of the game that the thing has (STATE_BIT).
 * Return 1, or 0 with a text in "why". */
int mod_states_check(const ModStates *states, const EntityLook *look, const LookLoops *loops, unsigned game_states, char *why, size_t why_size);

/* The values of the own states of a new thing, one bit for each in the order of the record. */
uint32_t mod_states_start(const ModStates *states);

/* The place of an own state by its number (entity_state_number), or -1. */
int mod_states_find(const ModStates *states, int number);

/* The part of the brightness of a light now. "seconds" is a clock that goes on. */
float mod_light_pattern(const ModLight *light, double seconds);

/* How many times in a second a light gets much brighter. More than 3 can hurt a person with photosensitive epilepsy (WCAG 2.3.1). */
#define LIGHT_FLASHES_SAFE 3.0f
float mod_light_flashes(const ModLight *light);

#endif /* SR_MOD_STATES_H */
