/* The records of effects: the sections of content/<file>.ini with type=effect.
 *
 * An effect is something that shows, sounds or flies. It has a name, and anything can play it: an event of a gun (entity_look.h), another
 * effect, and later a car, a body, a server or a script. An effect never changes the game: it has no damage and no push.
 *
 * What an effect does comes from its keys, and one effect can do more than one thing:
 *   sound              a sound (sound_records.h) or a sound file plays at the place
 *   texture, no model  flat pictures
 *   model              pieces that fly, bounce and come to rest
 *   light              a light on the things around
 *   sub_effects        other effects start at the same time
 *   random_effects     one of these effects starts, by chance
 * A picture, a piece and a light are all a "part": they take the same keys for the start, the movement and the look, with other values when the author
 * wrote none (finish in effect_records.c).
 * The rows of the keys are in effect_records.c. The code has no dependency on the game.
 */
#ifndef SR_EFFECT_RECORDS_H
#define SR_EFFECT_RECORDS_H

#include "entity_look.h"
#include "mod_inputs.h"
#include "mod_condition.h"
#include "mod_records.h"

#define EFFECT_CATALOG_MAX 1024
#define EFFECT_SUB_MAX 16
#define EFFECT_SUB_SIZE 1024
#define EFFECT_MODEL_MAX 8 /* the most models of one effect */
#define EFFECT_MODEL_SIZE 512
#define EFFECT_COUNT_MAX 64
#define EFFECT_LIFETIME_MAX (60 * 60 * 60)
#define EFFECT_RATE_MAX 1000
#define EFFECT_LIGHT_RANGE 8.0f

/* The order of the names of MOD_TARGET_EFFECT (mod_names.c). */
typedef enum BaseEffect {
    BASE_FLASH,       /* the muzzle flash */
    BASE_CASING,      /* a casing flies out of the gun */
    BASE_SHOT_RIFLE,  /* the three sounds of a shot */
    BASE_SHOT_SMG,
    BASE_SHOT_MAGNUM,
    BASE_MAGAZINE,    /* the sound of a magazine */
    BASE_CASING_LAND, /* the sound of a casing on the ground */
    BASE_HIT_WALL,    /* all that a bullet does on a wall: a mark, a sound and debris */
    BASE_HIT_BODY,    /* a sound and blood */
    BASE_HIT_METAL,   /* a sound and sparks */
    BASE_FIRE_RIFLE,  /* all of a shot: the flash, the casing and one of the three sounds */
    BASE_FIRE_SMG,
    BASE_FIRE_MAGNUM,
    BASE_SMOKE, /* the particles of the game */
    BASE_SPARKS,
    BASE_BLOOD,
    BASE_DUST,
    BASE_EFFECT_COUNT
} BaseEffect;

/* The number of the first effect of a mod in the packets and in the file of the records. */
#define EFFECT_WIRE_MODS 256

typedef enum EffectShape { EFFECT_POINT, EFFECT_BOX, EFFECT_SPHERE, EFFECT_DISC } EffectShape;
/* EFFECT_FACE_NONE: a piece keeps the axes that it starts with, and no key says so. */
typedef enum EffectFacing { EFFECT_FACE_CAMERA, EFFECT_FACE_VELOCITY, EFFECT_FACE_SURFACE, EFFECT_FACE_UP, EFFECT_FACE_NONE } EffectFacing;
typedef enum EffectCollision { EFFECT_HIT_NONE, EFFECT_HIT_EXPIRE, EFFECT_HIT_BOUNCE, EFFECT_HIT_STICK } EffectCollision;
typedef enum EffectShading { EFFECT_SHADE_NONE, EFFECT_SHADE_SMOOTH, EFFECT_SHADE_CARTOON, EFFECT_SHADE_FLAT } EffectShading;

/* The models of the base game that a record can name. */
#define EFFECT_MODEL_CASING "overrosa:casing"
#define EFFECT_MODEL_DEBRIS "overrosa:debris"

typedef struct EffectRecord {
    char name[MOD_NAME_SIZE];
    char sound[MOD_REF_SIZE];
    char texture[MOD_REF_SIZE];
    /* A list of models of mods, or of pieces of the base game: overrosa:casing or overrosa:debris. Each part takes one by chance. */
    char model[EFFECT_MODEL_SIZE];
    ModRange sound_volume, sound_pitch;
    /* The time. */
    ModRange delay;    /* ticks before the start */
    int count;         /* how many parts start at the same time. 0 with "rate" and no "count" */
    float rate;        /* how many parts start in each second, for "duration" ticks. In loop.<state> it goes on until the state ends */
    int duration;
    ModRange lifetime; /* ticks. 0: a picture has 4 ticks, and a piece or a mark stays until the table needs its place */
    float scale;       /* the size of the whole effect, with its sub_effects */
    float time_scale;  /* how fast the whole effect runs, with its sub_effects. 0.5 is slow motion */
    char condition[CONDITION_SIZE]; /* the effect plays only when this is true. The only name is "height" */
    /* The place, in the axes of the thing: right, up, back. */
    LookPlace attach_point; /* where the effect starts. Not set: the point of the event */
    int shape;                         /* EffectShape: where around the point the parts start */
    float shape_size[3];               /* width, height, length */
    int follow;                        /* 1: a part moves with the thing that played it */
    /* The movement. A speed is in meters a tick. */
    float velocity[3];
    ModRange speed; /* away from the middle of the shape */
    float spread;   /* a random speed on top, in every direction */
    float gravity;  /* 1 is the gravity of the game */
    float drag;     /* the part of the speed that goes away in each second */
    float turbulence;
    float vortex; /* the parts roll around a ring, up in the middle and down outside. The ring is half as wide as the shape */
    ModRange angle, spin; /* degrees, and turns in each second */
    int tumble;           /* 1: no key "spin", so a piece turns like a casing */
    int collision;        /* EffectCollision */
    float bounce, friction;
    /* The look. */
    ModCurve size;  /* the side of a picture, or the largest side of a piece. A count of 0: a piece has the size of its model */
    ModCurve alpha;
    ModColors color;
    int glow;    /* 1: the light of the part adds to the scene, so black shows nothing */
    int facing;  /* EffectFacing */
    float stretch;
    int frames[2]; /* columns and rows of the texture. 0: the texture is one picture */
    float frame_rate; /* 0: all the frames show in one life */
    int frame_blend;
    int shading; /* EffectShading */
    float outline, outline_color[3];
    float soft_edge;
    int cast_shadow; /* 1: a part has a shadow in the sun. The one of a picture is the shadow of a ball */
    ModCurve light;  /* 1 makes a white wall next to it two times as bright in full day. A count of 0 gives no light */
    ModColors light_color;
    float light_range; /* where the light ends */
    /* The camera. */
    float shake, shake_range;
    int shake_duration;    /* ticks */
    float shake_frequency; /* changes of the direction in a second */
    float shake_wave_speed; /* meters a tick. 0: at once */
    /* Other effects. */
    char sub_effects[EFFECT_SUB_SIZE];    /* a list of names */
    char random_effects[EFFECT_SUB_SIZE]; /* a list of names with their weights */
    char trail_effect[MOD_REF_SIZE];      /* plays along the way of each part */
    char land_effect[MOD_REF_SIZE];       /* a part hits the world */
    char end_effect[MOD_REF_SIZE];        /* the life of a part ends */
    char stop_effect[MOD_REF_SIZE];       /* the state of loop.<state> ends */
    /* A factor for each value of an input of the thing. */
    ModInputs rate_by, size_by, alpha_by;
} EffectRecord;

extern const ModType mod_type_effect;

#endif /* SR_EFFECT_RECORDS_H */
