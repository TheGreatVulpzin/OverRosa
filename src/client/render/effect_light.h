/* The lights of the effects (the key "light"), of the things (light.<name>) and of the map (type=light). See effect_light.c. */
#ifndef CL_RENDER_EFFECT_LIGHT_H
#define CL_RENDER_EFFECT_LIGHT_H

#include "sr_types.h"

#define EFFECT_LIGHTS_MAX 4096   /* the lights in the view of one frame. The strongest and nearest ones win */
#define EFFECT_LIGHTS_ON_PARTS 4 /* the ones that also shine on the smoke and the other parts */

/* A light of this frame. */
typedef struct EffectLight {
    float place[4]; /* in the axes of the view: right, up, back. Then 1 / range */
    float color[4]; /* times the strength */
    float way[4];   /* of a beam: its direction in the axes of the view, times a factor, and the least result of the dot product. See light_way */
    float box[3][4]; /* of a light that ends at a box: each axis of the box in the axes of the view over its half side, and the middle on that axis.
                      * Zeros are no box */
    float weight;
    vec3 pos;       /* in the world */
    float range, far; /* far: from the eye */
    int is_open;    /* 1: a lamp of the map with no room. Only these have shadows */
    float shadow;   /* the part of the light that things stop, 0..1 */
    int is_apart;   /* 1: the light shines only in the square on the screen. 0: the eye is in the range of the light */
    vec3 square[4]; /* in the world */
} EffectLight;

extern EffectLight effect_lights[EFFECT_LIGHTS_ON_PARTS]; /* the strongest lights of this frame. One with no weight is empty */

/* Put the lines for the lamps in the text of a shader of the world. "source" comes from os_malloc, and the result is this text or a new one in its place. */
char *effect_light_source(int program, char *source);

/* Compile the program. Call it after the programs of the world. */
void effect_light_setup_program(void);

/* Find the lights of this frame and draw their picture. Call it after the depth pass and before the color pass, with the view of the frame and, with
 * has_framebuffer, with the frame buffer. has_depth = 0 is a frame with no depth picture, and it has no light. */
void effect_light_prepare(int has_framebuffer, int has_depth);

/* Draw the glow of the lamps (flare_size). The caller has no program and sets the blend and the depth again. */
void effect_light_draw_flares(void);

#endif /* CL_RENDER_EFFECT_LIGHT_H */
