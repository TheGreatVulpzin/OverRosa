/* Test of the decoder of the OGG files (src/client/audio/ogg_decode.c) with a real file: the samples, the way to a place, the part that repeats, and
 * files that are broken. It needs no game file. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/ogg_decode.h"
#include "ogg_tone.h"

enum { RATE = 22050, FRAMES = RATE * 3 / 2, LOOP_AT = 11025, LOOP_TO = 22050 };

static int failures, checks;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

/* ---- a file in the memory ---- */

typedef struct Bytes {
    uint8_t *data;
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

static void put_le(uint8_t *at, uint32_t value)
{
    int i;

    for (i = 0; i < 4; i++)
        at[i] = (uint8_t)(value >> i * 8);
}

static uint32_t get_le(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

static size_t page_size(const uint8_t *page)
{
    size_t size = 27u + page[26];
    int i;

    for (i = 0; i < page[26]; i++)
        size += page[27 + i];
    return size;
}

/* The checksum of a page, after a change in it. */
static void sign(uint8_t *page)
{
    const size_t size = page_size(page);
    uint32_t sum = 0;
    size_t i;
    int bit;

    put_le(page + 22, 0);
    for (i = 0; i < size; i++) {
        sum ^= (uint32_t)page[i] << 24;
        for (bit = 0; bit < 8; bit++)
            sum = (sum & 0x80000000u) != 0 ? sum << 1 ^ 0x04c11db7u : sum << 1;
    }
    put_le(page + 22, sum);
}

static OggDecoder *open_bytes(Bytes *b, OggSource *source, MediaOgg *ogg)
{
    b->at = 0;
    *source = (OggSource){b, bytes_read, bytes_seek, b->size};
    return media_check_ogg(b->data, b->size, ogg) == NULL ? ogg_decode_open(source, ogg) : NULL;
}

/* A file of many turns of the tone: the pages with sound again and again, and not the last one, which is cut. Each turn after the first one adds
 * "length" samples. With a length of 0 the pages do not say where they are, and the file has room for 9 seconds. */
static Bytes long_file(int turns, int length)
{
    Bytes b = {0};
    const uint8_t *page = tone_ogg;
    uint32_t number = 0;
    int turn, i;

    b.data = malloc(sizeof tone_ogg * (size_t)turns);
    for (turn = 0; turn < turns; turn++)
        for (page = tone_ogg, i = 0; page[5] != 4; page += page_size(page), i++) {
            const int is_last = turn == turns - 1 && page[page_size(page) + 5] == 4;
            uint8_t *out = b.data + b.size;

            if (turn > 0 && i < 2)
                continue;
            memcpy(out, page, page_size(page));
            if (turn > 0 && length > 0)
                put_le(out + 6, get_le(page + 6) + (uint32_t)(turn * length));
            else if (turn > 0 && !is_last)
                memset(out + 6, 0xff, 8);
            else if (turn > 0)
                put_le(out + 6, RATE * 9);
            put_le(out + 18, number++);
            out[5] = (uint8_t)(number == 1 ? 2 : is_last ? 4 : 0);
            sign(out);
            b.size += page_size(page);
        }
    return b;
}

/* ---- the tests ---- */

/* How much of a tone the samples of a channel have, from 0 to 1. */
static double tone_of(const int16_t *samples, int frames, int channel, double hertz)
{
    double a = 0, b = 0;
    int i;

    for (i = 0; i < frames; i++) {
        a += samples[i * 2 + channel] / 32768.0 * sin(i * hertz * 6.283185307 / RATE);
        b += samples[i * 2 + channel] / 32768.0 * cos(i * hertz * 6.283185307 / RATE);
    }
    return sqrt(a * a + b * b) * 2 / frames;
}

static void test_whole(int16_t *all)
{
    Bytes b = {(uint8_t *)tone_ogg, sizeof tone_ogg, 0};
    OggSource source;
    MediaOgg ogg;
    OggDecoder *d = open_bytes(&b, &source, &ogg);
    static int16_t part[2 * 1000];
    int got = 0, i, same = 1;

    check("the header", d != NULL && ogg.channels == 2 && ogg.rate == RATE && ogg.frames == FRAMES && ogg_decode_has_loop(d));
    if (d == NULL)
        return;
    check("all the samples come, and then no more", ogg_decode_read(d, all, FRAMES + 10, 0) == FRAMES && ogg_decode_read(d, all, 10, 0) == 0);
    ogg_decode_seek(d, 0, 0);
    ogg_decode_read(d, all, FRAMES, 0);
    check("each side has its tone", tone_of(all + 2000, RATE, 0, 440) > 0.1 && tone_of(all + 2000, RATE, 1, 660) > 0.1 && tone_of(all + 2000, RATE, 0, 660) < 0.01);
    ogg_decode_seek(d, 0, 0);
    while ((i = ogg_decode_read(d, part, 777, 0)) > 0 && got + i <= FRAMES) {
        same = same && memcmp(part, all + got * 2, (size_t)i * 4) == 0;
        got += i;
    }
    check("the same in small parts", same && got == FRAMES);
    for (i = 0, same = 1; i < FRAMES; i += 1009) {
        const int wanted = FRAMES - i < 500 ? FRAMES - i : 500;

        ogg_decode_seek(d, i, 0);
        same = same && ogg_decode_read(d, part, 500, 0) == wanted && memcmp(part, all + i * 2, (size_t)wanted * 4) == 0;
    }
    check("the same from each place", same);
    ogg_decode_seek(d, 9999999, 0);
    check("a place after the end", ogg_decode_read(d, part, 500, 0) == 0);
    printf("the memory of the decoder: %u KB\n", (unsigned)(ogg_decode_memory(d) / 1024));
    ogg_decode_close(d);
}

static void test_loop(const int16_t *all)
{
    static int16_t turns[2 * FRAMES * 3];
    Bytes b = {(uint8_t *)tone_ogg, sizeof tone_ogg, 0};
    OggSource source;
    MediaOgg ogg;
    OggDecoder *d = open_bytes(&b, &source, &ogg);
    uint8_t *text;
    int i, same = 1;

    if (d == NULL)
        return;
    check("a file that repeats has no end", ogg_decode_read(d, turns, FRAMES * 3, 1) == FRAMES * 3);
    for (i = 0; i < FRAMES * 3; i++) {
        const int at = i < LOOP_TO ? i : LOOP_AT + (i - LOOP_AT) % (LOOP_TO - LOOP_AT);

        same = same && memcmp(turns + i * 2, all + at * 2, 4) == 0;
    }
    check("the tags say which part repeats, with no sample lost", same);
    ogg_decode_seek(d, LOOP_TO + 100, 1);
    check("a place in the second turn", ogg_decode_read(d, turns, 50, 1) == 50 && memcmp(turns, all + (LOOP_AT + 100) * 2, 200) == 0);
    ogg_decode_close(d);

    /* With no tags the whole file repeats. */
    b.data = malloc(sizeof tone_ogg);
    memcpy(b.data, tone_ogg, sizeof tone_ogg);
    for (text = b.data; memcmp(text, "LOOP", 4) != 0; text++)
        ;
    *text++ = 'X';
    for (; memcmp(text, "LOOP", 4) != 0; text++)
        ;
    *text = 'X';
    sign(b.data + page_size(b.data));
    d = open_bytes(&b, &source, &ogg);
    check("no tags", d != NULL && !ogg_decode_has_loop(d) && ogg_decode_read(d, turns, FRAMES + 200, 1) == FRAMES + 200 && memcmp(turns + FRAMES * 2, all, 800) == 0);
    ogg_decode_close(d);
    free(b.data);
}

static void test_long(void)
{
    enum { TURNS = 60, PART = 400 };
    static int16_t part[2 * PART];
    int16_t *all = malloc((size_t)TURNS * FRAMES * 4);
    OggSource source;
    MediaOgg ogg;
    Bytes b = long_file(1, 0), more = long_file(2, 0);
    OggDecoder *d = open_bytes(&b, &source, &ogg);
    const int first = ogg_decode_read(d, all, TURNS * FRAMES, 0);
    int length, frames, i, bad = 0;

    ogg_decode_close(d);
    d = open_bytes(&more, &source, &ogg);
    length = ogg_decode_read(d, all, TURNS * FRAMES, 0) - first;
    check("a file that ends before its last page says", length > 0 && ogg_decode_read(d, all, 1, 0) == 0);
    ogg_decode_close(d);
    free(b.data);
    free(more.data);
    b = long_file(TURNS, length);
    frames = first + (TURNS - 1) * length;
    d = open_bytes(&b, &source, &ogg);
    check("a long file", d != NULL && ogg.frames == frames && ogg_decode_read(d, all, frames, 0) == frames);
    for (i = 0; d != NULL && i < 200; i++) {
        const int at = (int)((long long)i * 7919 * 1009 % (frames - PART));

        ogg_decode_seek(d, at, 0);
        bad += ogg_decode_read(d, part, PART, 0) != PART || memcmp(part, all + at * 2, sizeof part) != 0;
    }
    check("the way to a place in a long file", bad == 0);
    ogg_decode_close(d);
    free(all);
    free(b.data);
}

static unsigned random_state = 1;

static unsigned next_random(unsigned below)
{
    random_state = random_state * 1664525u + 1013904223u;
    return (random_state >> 8) % below;
}

/* Changed bytes with good checksums, so the library reads them. It must not crash, and it must keep its limit of memory. */
static void test_broken(void)
{
    static int16_t part[2 * 4000];
    Bytes b = {0};
    int i, k, opened = 0;
    size_t most = 0;

    b.data = malloc(sizeof tone_ogg);
    b.size = sizeof tone_ogg;
    for (i = 0; i < 6000; i++) {
        uint8_t *page;
        OggSource source;
        MediaOgg ogg;
        OggDecoder *d;

        memcpy(b.data, tone_ogg, sizeof tone_ogg);
        for (k = next_random(4); k >= 0; k--) {
            const size_t at = 58 + next_random(i % 2 == 0 ? 3600 : (unsigned)sizeof tone_ogg - 58);

            b.data[at] = (uint8_t)next_random(256);
        }
        if (media_check_ogg(b.data, b.size, &ogg) != NULL)
            continue;
        for (page = b.data; page < b.data + b.size; page += page_size(page))
            sign(page);
        d = open_bytes(&b, &source, &ogg);
        if (d == NULL)
            continue;
        opened++;
        ogg_decode_read(d, part, 4000, 1);
        ogg_decode_seek(d, (int64_t)next_random(FRAMES), 1);
        ogg_decode_read(d, part, 4000, 1);
        most = ogg_decode_memory(d) > most ? ogg_decode_memory(d) : most;
        ogg_decode_close(d);
    }
    printf("broken files: %d of 6000 opened, up to %u KB\n", opened, (unsigned)(most / 1024));
    check("broken files stay in the limit of memory", opened > 100 && most <= 16u * 1024u * 1024u);
    free(b.data);
}

int main(void)
{
    static int16_t all[2 * (FRAMES + 10)];

    test_whole(all);
    test_loop(all);
    test_long();
    test_broken();
    printf("ogg: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
