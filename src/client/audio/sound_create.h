/* The OpenAL buffers and the start of a sound. See sound_create.c. */
#ifndef CL_AUDIO_SOUND_CREATE_H
#define CL_AUDIO_SOUND_CREATE_H

#include "sr_types.h"

void __cdecl setupsounds(void);
int __cdecl createsoundobject(int buffer, const vec3 *position, const vec3 *velocity, float gain, float pitch,
                              int keep_alive, int object, int kind);
/* Play a file of a mod on a free source. "copy" is a buffer of OpenAL that plays in its place, or 0. A "position" of NULL is the head of the player. The
 * gain is the one at the ear: OpenAL does not lower it with the distance. With "looping" it goes on until deletesound, and it starts "seconds" after the start
 * of the file. Return the index, or -1. The caller made the room (sound_mods.c). */
int createsound_mod(int buffer, unsigned copy, const vec3 *position, float gain, float pitch, int looping, float seconds);
int __cdecl createsound(int buffer, const vec3 *position, const vec3 *velocity, float gain, float pitch);

#endif /* CL_AUDIO_SOUND_CREATE_H */
