/* The sounds of the mods: the records with type=sound, and the plain sound files of the effects. See sound_mods.c. */
#ifndef CL_AUDIO_SOUND_MODS_H
#define CL_AUDIO_SOUND_MODS_H

#include "sound_records.h"
#include "sr_audio_types.h"
#include "sr_types.h"

/* What sound_mods_find gives: a record, or SOUND_MODS_FILES + the number of a file (or of a sound of the game) that plays with the usual values. */
#define SOUND_MODS_FILES 0x10000

/* Read the sounds of the active mods. Call it after the registry of the sounds and the effect catalog. No sound of a mod plays after it. */
void sound_mods_reload(void);

/* The sound that the key "sound" of a record of "mod" names, or -1. */
int sound_mods_find(const char *mod, const char *ref);

/* Say that something plays a sound with this volume on top of its own. Above 1 the files get a louder copy. sound_mods_load_louder makes the copies. */
void sound_mods_expect(int sound, float volume);
void sound_mods_load_louder(void);

/* Play a sound at a place, or in the head of the player with a "place" of NULL. "volume" and "pitch" go on top of the ones of the sound. */
void sound_mods_play(int sound, const vec3 *place, float volume, float pitch);
/* The same for a sound of the interface. It plays in the head of the player, and the end of a round does not make it silent. With "is_music" it has
 * the slider of the music, and the other music waits for its end (sound_mods_has_tune). */
void sound_mods_play_ui(int sound, float volume, float pitch, int is_music);
/* What the next sounds belong to, such as an event, with the same number for all the players. 0: nothing. A sound with "sync" takes its file and its
 * pitch from it. */
void sound_mods_seed(unsigned seed);
/* A number from 0 to 1 that each player gets for the same sound, seed and turn. "what" tells two numbers of one turn apart. */
float sound_mods_shared_chance(int sound, unsigned seed, int turn, int what);

/* What a sound that goes on (loop.<state>) has in this frame. */
typedef struct SoundHold {
    int sound;
    int in_head;      /* 1: it has no place */
    vec3 place, vel;  /* vel: for each tick */
    float volume, pitch; /* on top of the ones of the sound */
    float inputs[MOD_INPUT_COUNT]; /* the one of the distance does not count, because the place says it */
    unsigned known;   /* a bit for each input that the thing has. A key with another input changes nothing */
    int file;         /* which file of the sound plays: sound_mods_next_file */
    int looping;      /* 1: the file goes on from its start again */
    int is_music;     /* 1: the slider of the music sets its volume, also when the sound has another category */
    int is_ui;        /* 1: the end of a round does not make it silent */
    float seconds;    /* where in the file a new source starts */
} SoundHold;

/* Keep a sound that goes on. "held" is the answer of the frame before, or 0 for a new one. Return 0 when it does not play now: nobody can hear it, louder
 * sounds have the sources, or its file came to its end. Call it before sound_mods_update. */
unsigned sound_mods_hold(unsigned held, const SoundHold *hold);
void sound_mods_drop(unsigned held);
int sound_mods_is_held(unsigned held);
/* Say if a sound that was held came to the end of its file in the last frame, and no other sound took its source. */
int sound_mods_is_over(unsigned held);
/* sound.c calls it when a source came to its end. */
void sound_mods_over(const AudioSound *sound);

/* The files of a sound: how many, which one comes after "last" (-1: the first time), and the length of one in seconds. */
int sound_mods_files(int sound);
int sound_mods_next_file(int sound, int last);
/* The same with a number from 0 to 1 in the place of the chance. */
int sound_mods_pick(int sound, int last, float chance);
/* Where in its file a held sound is now, in seconds, or -1. A stream that repeats does not start again from 0. */
float sound_mods_position(unsigned held);
/* The part of a file that repeats, in seconds. */
void sound_mods_loop(int sound, int file, float *start, float *end);
/* The sound of the key "outro", or -1. */
int sound_mods_outro(int sound);
float sound_mods_seconds(int sound, int file);
/* Say if some music plays now. */
int sound_mods_has_music(void);
/* Say if a sound of the interface plays that takes the place of the music. */
int sound_mods_has_tune(void);
int sound_mods_has_ui(void);
const SoundRecord *sound_mods_record(int sound);
/* Say if the key "condition" of a sound is true now. */
int sound_mods_condition(int sound);

/* Drop the sounds that wait for the time of their way. */
void sound_mods_clear(void);

/* One tick of the sounds that wait. */
void sound_mods_tick(void);

/* The volume of each sound that plays, for the place of the player now. Call it for each frame, before the end of a sound goes away. */
void sound_mods_update(void);

/* Make place for a sound of the game when every source plays: a sound of a mod with a low priority stops. Return 1 when there is a free source. */
int sound_mods_make_room(void);

/* How many sounds of mods started, and how many had no place, for the smoke tests. */
typedef struct SoundModsStats {
    unsigned started, dropped, waiting;
} SoundModsStats;
SoundModsStats sound_mods_stats(void);

#endif /* CL_AUDIO_SOUND_MODS_H */
