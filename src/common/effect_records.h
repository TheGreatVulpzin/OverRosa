/* The records of effects: the sections of content/<file>.ini with type=effect.
 *
 * An effect is something that shows, sounds or flies. It has a name, and anything can play it: an event of a gun (entity_look.h), another
 * effect, and later a car, a body, a server or a script. An effect never changes the game: it has no damage and no push.
 *
 * What an effect does comes from its keys, and one effect can do more than one thing:
 *   sound              a sound of the mod plays at the place
 *   texture, no model  a flat picture that looks at the camera
 *   model              a piece that flies, bounces and comes to rest
 *   with               other effects start at the same time
 * The code has no dependency on the game.
 */
#ifndef SR_EFFECT_RECORDS_H
#define SR_EFFECT_RECORDS_H

#include <stddef.h>

#include "entity_look.h"
#include "item_records.h"

#define EFFECT_RECORD_NAME_SIZE ITEM_RECORD_NAME_SIZE
#define EFFECT_WITH_MAX 8
#define EFFECT_COUNT_MAX 32
#define EFFECT_LIFE_MAX 3600
#define EFFECT_FILE_MAX_SECTIONS 256

/* The models of the base game that a record can name: base:casing and base:debris. */
#define EFFECT_MODEL_CASING "base:casing"
#define EFFECT_MODEL_DEBRIS "base:debris"

typedef struct EffectRecord {
    char name[EFFECT_RECORD_NAME_SIZE];
    char sound[EFFECT_RECORD_NAME_SIZE];
    char texture[EFFECT_RECORD_NAME_SIZE];
    /* A model of the mod, or a piece of the base game: base:casing or base:debris. */
    char model[EFFECT_RECORD_NAME_SIZE];
    float volume, pitch;
    float pitch_spread; /* the pitch goes up by a random part of this number */
    int count;          /* how many pictures or pieces */
    int life;           /* ticks. 0: a picture has 4 ticks, and a piece stays until the table needs its place */
    float size;         /* the side of a picture in meters */
    float end_size;     /* the side at the end of its life */
    int fade;           /* 1: a picture goes away slowly */
    int glow;           /* 1: the light of a picture adds to the scene, so black shows nothing */
    int follow;         /* 1: a picture moves with the thing that played it */
    float color[3];
    float velocity[3]; /* meters a tick, in the axes of the thing: right, up, back */
    float spread;      /* a random speed on top, in every direction */
    float gravity;     /* 1 is the gravity of the game. A picture has 0 with no key, and a piece has 1 */
    char at[LOOK_NAME_SIZE]; /* the point of the thing where the effect starts. Empty: the point of the event */
    int with_count;
    char with[EFFECT_WITH_MAX][LOOK_REF_SIZE];
    char on_land[LOOK_REF_SIZE]; /* a piece hits the ground */
    char on_end[LOOK_REF_SIZE];  /* the life of a picture or a piece ends */
} EffectRecord;

typedef struct EffectParse {
    EffectRecord *records; /* room for "max" records */
    int max;
    int count;
    ItemIssue *issues; /* room for "max_issues" issues */
    int max_issues;
    int issue_count;
} EffectParse;

/* Read the text of one file (the text that content_filter makes for the type "effect"). Each good section adds a record. A bad section adds
 * an issue and no record. Return the number of records that the call added, or -1 when the text is over the limit of a file. */
int effect_records_parse(EffectParse *parse, const char *text, size_t length);

/* Say if a text is a good file: at least one section and no issue. Return NULL when it is good, or the text of the first issue, with the
 * line, in "why". */
const char *effect_records_check(const char *text, size_t length, char *why, size_t why_size);

/* Say if the model of a record is one of the base game. Every other model is a file of the mod. */
int effect_model_is_base(const char *model);

#endif /* SR_EFFECT_RECORDS_H */
