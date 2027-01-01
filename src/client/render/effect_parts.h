/* The parts of the effects: the flat pictures and the pieces with a model. effect_play.c starts them, effect_parts.c moves them, and
 * effect_draw.c draws them. Take WORLD_LOCK_FX before a call. */
#ifndef CL_RENDER_EFFECT_PARTS_H
#define CL_RENDER_EFFECT_PARTS_H

#include "effect_catalog.h"
#include "render/effect_play.h"

#define EFFECT_PARTS_MAX 8192

/* A model of an effect. */
typedef struct EffectPiece {
    int model;
    float side;  /* its largest side */
    vec3 middle; /* its middle */
} EffectPiece;

/* The files and the other effects of an effect, by number. */
typedef struct EffectLoaded {
    EffectPiece pieces[EFFECT_MODEL_MAX]; /* the models that loaded. A picture has none */
    int piece_count;
    int texture, sound;
    int sub[EFFECT_SUB_MAX], sub_count;
    int random[EFFECT_SUB_MAX], weight[EFFECT_SUB_MAX], random_count, weight_sum;
    int trail, land, end, stop;
    int has_inputs; /* 1: a key <key>_by_<input> */
    Condition condition;
    int see_through; /* 1: the world behind a part can show, or a part has a line around it, so effect_draw.c draws it after the world */
} EffectLoaded;

typedef struct EffectPart {
    int effect;
    int entity, index; /* the thing that it follows, or 0. "pos", "vel" and "rot" are then in the axes of that thing */
    int age, life;     /* a life of 0 has no end */
    int rest;          /* 1: it lies still */
    int depth;
    int piece; /* the place of its model in the list of the effect */
    unsigned order;
    float scale;
    float size_by, alpha_by; /* of the inputs at the start, on top of the curves */
    float time_scale; /* the part of a tick of the effect that passes in a tick of the game */
    float chance; /* the place in the ranges of the curves */
    float turn, turn_speed; /* a picture that looks at the camera or along its way: radians */
    float trail;            /* the part of the next trail effect */
    vec3 pos, vel, spin;
    vec3 rot[3];
    vec3 phase; /* of the turbulence */
    vec3 out;   /* for a flat shading: away from the middle of the shape, with some chance. With a vortex it has only the chance */
    /* An effect with a vortex: the part rolls around a point of a ring, and the speed of the part moves that point. */
    vec3 ring_pos;           /* the point */
    vec3 ring_out, ring_up;  /* from the middle of the ring to the point, and the axis of the ring */
    float ring, ring_start;  /* how wide the ring is now, and at the start: the distance from its middle */
    float roll_out, roll_up; /* from the point to the part, for the ring at the start. The roll grows with the ring */
    vec3 last_pos, last_rot[3]; /* where the thing was at the last tick */
} EffectPart;

extern EffectLoaded effect_loaded[EFFECT_CATALOG_MAX];
extern EffectPart effect_parts[EFFECT_PARTS_MAX];
extern int effect_part_count;

const EffectRecord *effect_record(int effect);

/* A random number from 0 up to 1. The effects have their own numbers, so they do not change the ones of the simulation. */
float effect_chance(void);

/* A place or a direction in the axes of a thing, in the axes of the world. */
vec3 effect_turned(const vec3 rot[3], const vec3 *v);

/* The place and the axes of a thing in one copy of the world. Return 0 when it is gone. */
int effect_axes_of(const Human *humans, const Item *items, const Object *objects, int entity, int index, vec3 *pos, vec3 rot[3]);

/* Start one part. "point" is in the axes of the source. */
void effect_part_start(int effect, const EffectSource *source, const vec3 *point);

/* Move the parts for one tick. "play" starts the next effect of a chain. */
void effect_parts_tick(void (*play)(int effect, const EffectSource *source));

#endif /* CL_RENDER_EFFECT_PARTS_H */
