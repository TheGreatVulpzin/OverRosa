/* The sounds of the mods: the records with type=sound, and the plain sound files of the effects. See sound_mods.c. */
#ifndef CL_AUDIO_SOUND_MODS_H
#define CL_AUDIO_SOUND_MODS_H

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
