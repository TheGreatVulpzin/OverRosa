/* The lights of the effects (the key "light") and of the things (light.<name>). See effect_light.c. Take WORLD_LOCK_FX before a call. */
#ifndef CL_RENDER_EFFECT_LIGHT_H
#define CL_RENDER_EFFECT_LIGHT_H

#include "sr_types.h"

#define EFFECT_LIGHTS_MAX 8     /* the lights of a frame that shine on the world */
#define EFFECT_LIGHTS_ON_PARTS 4 /* the ones that also shine on the smoke and the other parts */

/* A light of this frame. */
typedef struct EffectLight {
    float place[4]; /* in the axes of the view: right, up, back. Then 1 / range */
    float color[4]; /* times the strength */
    float way[4];   /* of a beam: its direction in the axes of the view, times a factor, and the least result of the dot product. See light_way */
    float weight;
} EffectLight;

extern EffectLight effect_lights[EFFECT_LIGHTS_MAX];
extern int effect_light_count;

/* Compile the program. Call it with the other programs. */
void effect_light_setup_program(void);

/* Find the lights of this frame, the strong and near ones first. */
void effect_light_collect(void);

/* Let the lights shine on the picture of the world. The caller has no program and sets the blend and the depth again. */
void effect_light_draw(void);

/* Draw the glow of the lamps (flare_size). The caller has no program and sets the blend and the depth again. */
void effect_light_draw_flares(void);

#endif /* CL_RENDER_EFFECT_LIGHT_H */
