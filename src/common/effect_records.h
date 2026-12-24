/* The records of effects: the sections of content/<file>.ini with type=effect.
 *
 * An effect is something that shows, sounds or flies. It has a name, and anything can play it: an event of a gun (entity_look.h), another
 * effect, and later a car, a body, a server or a script. An effect never changes the game: it has no damage and no push.
 *
 * What an effect does comes from its keys, and one effect can do more than one thing:
 *   sound              a sound of the mod plays at the place
 *   texture, no model  a flat picture that looks at the camera
 *   model              a piece that flies, bounces and comes to rest
 *   sub_effects        other effects start at the same time
 * The rows of the keys are in effect_records.c. The code has no dependency on the game.
 */
#ifndef SR_EFFECT_RECORDS_H
#define SR_EFFECT_RECORDS_H

#include "entity_look.h"
#include "mod_records.h"

#define EFFECT_CATALOG_MAX 1024
#define EFFECT_SUB_MAX 8
#define EFFECT_SUB_SIZE 512
#define EFFECT_COUNT_MAX 32
#define EFFECT_LIFETIME_MAX 3600

/* The models of the base game that a record can name. */
#define EFFECT_MODEL_CASING "overrosa:casing"
#define EFFECT_MODEL_DEBRIS "overrosa:debris"

typedef struct EffectRecord {
    char name[MOD_NAME_SIZE];
    char sound[MOD_NAME_SIZE];
    char texture[MOD_NAME_SIZE];
    /* A model of the mod, or a piece of the base game: overrosa:casing or overrosa:debris. */
    char model[MOD_NAME_SIZE];
    float sound_volume, sound_pitch;
    float sound_pitch_spread; /* the pitch goes up by a random part of this number */
    int count;                /* how many pictures or pieces */
    int lifetime;             /* ticks. 0: a picture has 4 ticks, and a piece stays until the table needs its place */
    float size;               /* the side of a picture in meters */
    float end_size;           /* the side at the end of its life */
    int fade;                 /* 1: a picture goes away slowly */
    int glow;                 /* 1: the light of a picture adds to the scene, so black shows nothing */
    int follow;               /* 1: a picture moves with the thing that played it */
    float color[3];
    float velocity[3]; /* meters a tick, in the axes of the thing: right, up, back */
    float spread;      /* a random speed on top, in every direction */
    float gravity;     /* 1 is the gravity of the game. A picture has 0 with no key, and a piece has 1 */
    char attach_point[LOOK_NAME_SIZE]; /* the point of the thing where the effect starts. Empty: the point of the event */
    char sub_effects[EFFECT_SUB_SIZE]; /* a list of names */
    char land_effect[MOD_REF_SIZE];    /* a piece hits the ground */
    char end_effect[MOD_REF_SIZE];     /* the life of a picture or a piece ends */
} EffectRecord;

extern const ModType mod_type_effect;

#endif /* SR_EFFECT_RECORDS_H */
