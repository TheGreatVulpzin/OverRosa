/* Read a sound file (WAV or OGG) into samples of 16 bits. See sound_file.c. */
#ifndef CL_AUDIO_SOUND_FILE_H
#define CL_AUDIO_SOUND_FILE_H

#include <stdint.h>

#include "audio/ogg_decode.h"

/* What a file holds. "ogg" is set only for an OGG file. */
typedef struct SoundInfo {
    int channels, rate;
    float seconds;
    float loop_start, loop_end; /* the part that repeats, in seconds */
    int streams; /* 1: the file plays in parts (sound_stream.c) and has no buffer: it is long, or it has a loop inside */
    MediaOgg ogg;
} SoundInfo;

typedef struct SoundSamples {
    int16_t *data; /* from malloc, one channel after the other, or NULL for a file that streams */
    int frames;
} SoundSamples;

/* Read a file. Return 0 when it is not good. */
int sound_file_read(const char *path, SoundInfo *info, SoundSamples *samples);

/* Make one channel of two, in place. Return the new number of channels. */
int sound_mix_to_mono(int16_t *samples, int frames, int channels);
/* Make samples "loud" times louder, in place. The loudest parts bend and do not break. */
void sound_make_louder(int16_t *samples, int count, float loud);

/* An OGG file on the disk, for a decoder. "source" starts at 0. */
int sound_file_open(const char *path, OggSource *source);
void sound_file_close(OggSource *source);

#endif /* CL_AUDIO_SOUND_FILE_H */
