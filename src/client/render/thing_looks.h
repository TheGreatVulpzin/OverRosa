/* What the items, the vehicles, the props and the locations show for their states: the lights, the parts and the effects that go on
 * (mod_states.h, loop.<state> in entity_look.h). A tick finds what shows now, and the draw reads the two lists. Take WORLD_LOCK_FX before a read. */
#ifndef CL_RENDER_THING_LOOKS_H
#define CL_RENDER_THING_LOOKS_H

#include "mod_states.h"
#include "sr_types.h"

#define THING_LIGHTS_MAX 1024
#define THING_PARTS_MAX 1024
#define BLINK_APART 0.37 /* seconds between the blinks of two things */

typedef struct ThingLight {
    int entity, index; /* WireLookEntity */
    const ModLight *light;
    vec3 point; /* in the axes of the thing */
} ThingLight;

typedef struct ThingPart {
    int entity, index;
    const ModPart *part;
    int model;
    int texture; /* -1: the one of the thing */
    vec3 point;
    vec3 turn[3]; /* the axes of the part in the axes of the thing, with no spin */
} ThingPart;

extern ThingLight thing_lights[THING_LIGHTS_MAX];
extern ThingPart thing_parts[THING_PARTS_MAX];
extern int thing_light_count, thing_part_count;

/* Read the records again. Call it after the other records and the files. */
void thing_looks_reload(void);

/* Take the lights and the parts away and forget the effects that go on. */
void thing_looks_clear(void);

/* Find what shows now, and start and stop the effects. */
void thing_looks_tick(void);

/* The brightness of a light at a time. Two things of the same type do not blink together. */
float thing_light_strength(const ThingLight *light, double seconds);

/* The place and the axes of a part in the world, for the place and the axes of its thing. */
void thing_part_place(const ThingPart *part, double seconds, const vec3 *thing, const vec3 thing_rot[3], vec3 *pos, vec3 rot[3]);

/* What a test can ask: how many effects go on. */
int thing_looks_effects(void);

#endif /* CL_RENDER_THING_LOOKS_H */
