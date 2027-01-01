/* Load a sound file into an OpenAL buffer. See wav.c. */
#ifndef CL_AUDIO_WAV_H
#define CL_AUDIO_WAV_H

void __cdecl loadwav(int sound, const char *path, float reference);
void __cdecl createwav(int sound, float reference);
#include <stddef.h>

#include "audio/sound_file.h"

int sounds_reload_changed(void);
int wav_file_path(const char *name, char *out, size_t size);
int wav_accepts(int frequency, unsigned format, unsigned channels, unsigned length);
int wav_format(int channels);
/* What the file of a sound holds. Without a file it has 0 seconds. */
const SoundInfo *wav_info(int sound);
/* The buffer with two channels of a sound, or 0: the file has one channel, or it plays in parts. */
unsigned wav_stereo_buffer(int sound);

/* Read the file of a sound of a mod again into a buffer of OpenAL, "loud" times louder. Return 1 when it loads. */
int wav_load_louder(int sound, float loud, int stereo, unsigned buffer);

/* The path of the file that a sound number holds, or an empty text. */
const char *wav_path_of(int sound, char *out, size_t size);

#endif /* CL_AUDIO_WAV_H */
