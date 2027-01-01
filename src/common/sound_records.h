/* The records of sounds: the sections of content/<file>.ini with type=sound.
 *
 * A sound says how a file plays: how loud, how far, how many at one time, and which one stays when there are too many. Each place that takes the name
 * of an effect takes the name of a sound too (<event>_effect, sub_effects, the action of a server), and the key "sound" of an effect takes a sound or
 * a file. The rows of the keys are in sound_records.c. The code has no dependency on the game.
 */
#ifndef SR_SOUND_RECORDS_H
#define SR_SOUND_RECORDS_H

#include "mod_condition.h"
#include "mod_inputs.h"
#include "mod_records.h"

#define SOUND_CATALOG_MAX 1024
#define SOUND_FILES_MAX 16
#define SOUND_FILES_SIZE 1024
#define SOUND_VOLUME_MAX 4.0f
/* The number of the first sound of a mod in the packets and in the file of the records. A sound and an effect share the numbers. */
#define SOUND_WIRE_MODS 0x8000

/* What a sound has when no key says so. The file that an effect plays has the same values. */
#define SOUND_MIN_DISTANCE 10.0f
#define SOUND_MAX_DISTANCE 512.0f
#define SOUND_INSTANCES 8

/* A higher one stays. */
typedef enum SoundPriority { SOUND_LOW, SOUND_NORMAL, SOUND_HIGH } SoundPriority;
/* When a music makes place for another one. */
typedef enum SoundTransition { SOUND_NOW, SOUND_AT_BEAT, SOUND_AT_BAR, SOUND_AT_END } SoundTransition;
typedef enum SoundCategory { SOUND_WORLD, SOUND_AMBIENT, SOUND_UI, SOUND_MUSIC, SOUND_VOICE } SoundCategory;

typedef struct SoundRecord {
    char name[MOD_NAME_SIZE];
    char file[SOUND_FILES_SIZE];
    float volume;
    ModRange pitch;
    float min_distance, max_distance;
    int max_instances;
    int priority; /* SoundPriority */
    int category; /* SoundCategory */
    int positional;
    int shuffle;  /* 0: the files play in their order */
    float speed_of_sound; /* meters for each tick. 0: no delay */
    char condition[CONDITION_SIZE];
    ModInputs volume_by, pitch_by;
    /* For a sound of a state (loop.<state>). All in ticks. */
    int fade_in, fade_out;
    ModRange interval; /* 0: it goes on with no pause */
    int sync; /* 1: all the players hear the same file at the same moment */
    /* For a music. */
    float bpm; /* 0: no key */
    int bar_beats;
    int transition; /* SoundTransition */
    char outro[MOD_REF_SIZE];
} SoundRecord;

extern const ModType mod_type_sound;

/* The values of a sound with no keys. */
void sound_record_usual(SoundRecord *sound);

/* How loud a sound is at a distance, with no volume of the player in it. */
float sound_volume_at(const SoundRecord *sound, float distance);

#endif /* SR_SOUND_RECORDS_H */
