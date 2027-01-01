/* The sounds that go on while a thing is in a state (the keys loop.<state>). See sound_loops.c. */
#ifndef CL_AUDIO_SOUND_LOOPS_H
#define CL_AUDIO_SOUND_LOOPS_H

#include "entity_look.h"
#include "sr_types.h"

/* Read the keys loop.<state> of the active mods. Call it after the sounds, the types, the statuses and the locations. No such sound plays after it. */
void sound_loops_reload(void);
/* Forget them all, because the sounds change. */
void sound_loops_clear(void);

/* One frame: find what sounds now, and give each sound its place and its volume. Call it before sound_mods_update, and with no tick running. */
void sound_loops_frame(void);

/* Say if a type of vehicle has its own sound for a state, so the one of the game does not play. With "none" it is silent. */
int sound_loops_replace(int object_type, EntityState state);

/* How many sounds go on, and how many of them have a source, for the smoke tests. */
int sound_loops_count(int *playing);

#endif /* CL_AUDIO_SOUND_LOOPS_H */
