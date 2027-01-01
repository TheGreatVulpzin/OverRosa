/* The OpenAL buffers and the start of a sound. See sound_create.c. */
#ifndef CL_AUDIO_SOUND_CREATE_H
#define CL_AUDIO_SOUND_CREATE_H

#include "sr_types.h"

void __cdecl setupsounds(void);
int __cdecl createsoundobject(int buffer, const vec3 *position, const vec3 *velocity, float gain, float pitch,
                              int keep_alive, int object, int kind);

/* How a file of a mod starts. */
typedef struct SoundStart {
    int buffer;           /* the number of the sound */
    unsigned copy;        /* a buffer of OpenAL that plays in the place of the one of the sound, or 0 */
    int stereo;           /* 1: a file that plays in parts keeps its two channels */
    float loud;           /* such a file gets this much louder. The other files have a copy for it */
    const vec3 *position; /* NULL: in the head of the player */
    float gain, pitch;    /* the gain at the ear: OpenAL does not lower it with the distance */
    int looping;          /* it goes on until deletesound */
    float seconds;        /* it starts this far into the file */
} SoundStart;

/* Play a file of a mod on a free source. Return the index, or -1. The caller made the room (sound_mods.c). */
int createsound_mod(const SoundStart *start);

/* What each group of sounds has on top of its own volume. The music has a volume of its own in the options, and OpenAL has only one volume for all
 * sounds, so sound.c gives OpenAL the larger one, and the other group gets a part of it. */
typedef struct SoundShares {
    float rest;        /* the sounds that are no music */
    float ui;          /* the sounds of the interface. The end of a round does not make them silent */
    float music;       /* the music in the head of the player. The end of a round does not make it silent */
    float world_music; /* the music of a thing, such as a radio */
} SoundShares;
extern SoundShares sound_shares;

/* The volume of a sound of the game with no share in it, for each place of cl_data_audio_sounds. */
#define SOUND_GAINS_MAX 64
extern float sound_gains[SOUND_GAINS_MAX];

int __cdecl createsound(int buffer, const vec3 *position, const vec3 *velocity, float gain, float pitch);

#endif /* CL_AUDIO_SOUND_CREATE_H */
