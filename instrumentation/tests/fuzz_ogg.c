/* The fuzzer of the OGG decoder of the client (src/client/audio/ogg_decode.c, with libogg and libvorbis). The first four bytes of the input say where
 * to go in the file, and the rest is the file. libogg drops a page with a wrong checksum, so the fuzzer signs each page again: else no change would
 * reach the decoder. A file that the check takes is opened, read, and read again from another place. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "audio/ogg_decode.h"
#include "media_check.h"

enum { PART = 3000, MEMORY_MOST = 16 * 1024 * 1024 };

typedef struct Bytes {
    const uint8_t *data;
    size_t size, at;
} Bytes;

static size_t bytes_read(void *user, void *to, size_t size)
{
    Bytes *b = user;
    const size_t left = b->at < b->size ? b->size - b->at : 0, count = size < left ? size : left;

    memcpy(to, b->data + b->at, count);
    b->at += count;
    return count;
}

static void bytes_seek(void *user, size_t at)
{
    ((Bytes *)user)->at = at;
}

static void sign_pages(uint8_t *data, size_t size)
{
    size_t at = 0, i;

    while (at + 27 <= size && memcmp(data + at, "OggS", 4) == 0) {
        size_t length = 27u + data[at + 26];
        uint32_t sum = 0;
        int bit;

        if (at + length > size)
            return;
        for (i = 0; i < data[at + 26]; i++)
            length += data[at + 27 + i];
        if (at + length > size)
            return;
        memset(data + at + 22, 0, 4);
        for (i = 0; i < length; i++) {
            sum ^= (uint32_t)data[at + i] << 24;
            for (bit = 0; bit < 8; bit++)
                sum = (sum & 0x80000000u) != 0 ? sum << 1 ^ 0x04c11db7u : sum << 1;
        }
        for (i = 0; i < 4; i++)
            data[at + 22 + i] = (uint8_t)(sum >> i * 8);
        at += length;
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    MediaOgg ogg;
    uint8_t *file;
    int16_t *part;
    uint32_t place;

    if (size < 5)
        return 0;
    size -= 4;
    file = malloc(size);
    if (file == NULL)
        return 0;
    memcpy(file, data + 4, size);
    memcpy(&place, data, sizeof place);
    sign_pages(file, size);
    if (media_check_ogg(file, size, &ogg) == NULL) {
        Bytes bytes = {file, size, 0};
        const OggSource source = {&bytes, bytes_read, bytes_seek, size};
        OggDecoder *d = ogg_decode_open(&source, &ogg);
        const int looping = (int)(place & 1u);

        part = malloc((size_t)PART * (size_t)ogg.channels * sizeof *part);
        if (d != NULL && part != NULL) {
            if (ogg_decode_read(d, part, PART, looping) > PART)
                abort();
            ogg_decode_seek(d, (int64_t)(place % (uint32_t)(ogg.frames * 2 + 1)), looping);
            if (ogg_decode_read(d, part, PART, looping) > PART || ogg_decode_memory(d) > MEMORY_MOST)
                abort();
        }
        ogg_decode_close(d);
        free(part);
    }
    free(file);
    return 0;
}
