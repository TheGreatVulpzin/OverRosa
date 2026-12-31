/* Read an OGG Vorbis file in parts. See ogg_decode.c. */
#ifndef CL_AUDIO_OGG_DECODE_H
#define CL_AUDIO_OGG_DECODE_H

#include <stddef.h>
#include <stdint.h>

#include "media_check.h"

typedef struct OggDecoder OggDecoder;

/* Where the bytes come from. "read" gives up to "size" bytes and returns how many, with 0 at the end. "seek" goes to a byte of the file. */
typedef struct OggSource {
    void *user;
    size_t (*read)(void *user, void *to, size_t size);
    void (*seek)(void *user, size_t at);
    size_t size;
} OggSource;

/* Open a file that media_check_ogg took, with what it found. The source must live as long as the decoder. Return NULL when the decoder refuses it. */
OggDecoder *ogg_decode_open(const OggSource *source, const MediaOgg *ogg);
void ogg_decode_close(OggDecoder *d);

/* Go to a place, in samples from the start of the file. With "looping" a place after the end is one of a later turn. */
void ogg_decode_seek(OggDecoder *d, int64_t at, int looping);

/* Read up to "frames" samples of each channel, one channel after the other. With "looping" the file goes on from its start, or from the tag
 * LOOPSTART. Return how many came: fewer than "frames" only at the end of the file, or when the file is broken. */
int ogg_decode_read(OggDecoder *d, int16_t *out, int frames, int looping);

/* Say if the file names a part that repeats, with the tags LOOPSTART, LOOPEND and LOOPLENGTH. */
int ogg_decode_has_loop(const OggDecoder *d);
/* That part, in samples. With no tag it is the whole file. */
void ogg_decode_loop(const OggDecoder *d, int64_t *start, int64_t *end);

/* The most memory that the decoder had at one time, for the tests. */
size_t ogg_decode_memory(const OggDecoder *d);

#endif /* CL_AUDIO_OGG_DECODE_H */
