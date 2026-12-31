/* The decoder of the OGG files, on top of libogg and libvorbis (third_party/vorbis).
 *
 * The file comes from a server. media_check_ogg looked at its pages, and here each call of the library has a memory with a limit (ogg_memory.c).
 * When the library asks for too much, the decoder is broken: it gives silence and nothing else. The layer "vorbisfile" is not here, because it has
 * open faults. This file does its part: the pages, the way to a place in the file, and the turn from the end back to the start.
 *
 * The tags LOOPSTART, LOOPEND and LOOPLENGTH say which part repeats, in samples. RPG Maker and other engines have the same tags.
 */
#include "audio/ogg_decode.h"

#include <stdlib.h>
#include <string.h>

#include <vorbis/codec.h>

#include "audio/ogg_memory.h"

enum { FEED_BYTES = 4096, HEADERS = 3, NEAR_BYTES = 16384 };

struct OggDecoder {
    OggMemory memory;
    const OggSource *source;
    MediaOgg ogg;
    ogg_sync_state sync;
    ogg_stream_state stream;
    vorbis_info info;
    vorbis_comment comment;
    vorbis_dsp_state dsp;
    vorbis_block block;
    size_t read_at;   /* the next byte of the file */
    size_t page_at;   /* where the last page starts */
    size_t audio_at;  /* the first page after the headers */
    int64_t at;       /* the next sample */
    int64_t loop_start, loop_end;
    int broken;
};

/* ---- the pages and the packets ---- */

static void go_to_byte(OggDecoder *d, size_t at)
{
    d->source->seek(d->source->user, at);
    d->read_at = at;
    ogg_sync_reset(&d->sync);
}

/* The next page. Return 0 at the end of the file. */
static int next_page(OggDecoder *d, ogg_page *page)
{
    for (;;) {
        const int found = ogg_sync_pageout(&d->sync, page);
        size_t got;

        if (found > 0) {
            d->page_at = d->read_at - (size_t)(d->sync.fill - d->sync.returned) - (size_t)(page->header_len + page->body_len);
            return 1;
        }
        if (found < 0)
            continue; /* it skipped bytes */
        got = d->source->read(d->source->user, ogg_sync_buffer(&d->sync, FEED_BYTES), FEED_BYTES);
        if (got == 0)
            return 0;
        d->read_at += got;
        ogg_sync_wrote(&d->sync, (long)got);
    }
}

static int next_packet(OggDecoder *d, ogg_packet *packet)
{
    ogg_page page;
    int found;

    while ((found = ogg_stream_packetout(&d->stream, packet)) != 1)
        if (found == 0) {
            if (!next_page(d, &page))
                return 0;
            ogg_stream_pagein(&d->stream, &page);
        }
    return 1;
}

/* Decode the next packet. Return 0 at the end of the file. */
static int decode_packet(OggDecoder *d)
{
    ogg_packet packet;

    if (!next_packet(d, &packet))
        return 0;
    if (vorbis_synthesis(&d->block, &packet) == 0)
        vorbis_synthesis_blockin(&d->dsp, &d->block);
    return 1;
}

/* ---- a place in the file ---- */

static void start_at_byte(OggDecoder *d, size_t at)
{
    go_to_byte(d, at);
    ogg_stream_reset(&d->stream);
    vorbis_synthesis_restart(&d->dsp);
}

/* A page near the place and before it. The pages say at which sample they end. */
static size_t page_before(OggDecoder *d, int64_t target)
{
    size_t low = d->audio_at, high = d->source->size;
    ogg_page page;

    while (high > low && high - low > NEAR_BYTES) {
        const size_t middle = low + (high - low) / 2;
        int found;

        go_to_byte(d, middle);
        do
            found = next_page(d, &page) && d->page_at < high;
        while (found && ogg_page_granulepos(&page) < 0);
        if (found && ogg_page_granulepos(&page) <= target && d->page_at > low)
            low = d->page_at;
        else
            high = middle;
    }
    return low;
}

static void go_to(OggDecoder *d, int64_t target)
{
    const size_t from = target > 0 ? page_before(d, target) : d->audio_at;
    int known = from == d->audio_at, ready;

    start_at_byte(d, from);
    d->at = 0;
    if (target <= 0)
        return;
    for (;;) {
        ready = vorbis_synthesis_pcmout(&d->dsp, NULL);
        if (!known && d->dsp.granulepos >= 0) {
            known = 1;
            d->at = d->dsp.granulepos - ready;
        }
        if (known && d->at + ready >= target)
            break;
        vorbis_synthesis_read(&d->dsp, ready);
        d->at += ready;
        if (!decode_packet(d))
            return;
    }
    if (target > d->at) {
        vorbis_synthesis_read(&d->dsp, (int)(target - d->at));
        d->at = target;
    }
}

/* ---- the calls, with a way out of the library ---- */

typedef struct Request {
    int16_t *out;
    int frames, done, looping;
    int64_t at;
} Request;

static int run(OggDecoder *d, void (*work)(OggDecoder *d, Request *r), Request *r)
{
    if (d->broken)
        return 0;
    ogg_memory_use(&d->memory);
    if (setjmp(d->memory.out) == 0)
        work(d, r);
    else
        d->broken = 1;
    ogg_memory_use(NULL);
    return !d->broken;
}

static int64_t tag(OggDecoder *d, const char *name)
{
    const char *text = vorbis_comment_query(&d->comment, name, 0);
    int64_t value = 0;

    if (text == NULL)
        return -1;
    for (; *text >= '0' && *text <= '9'; text++)
        if (value < INT64_MAX / 100)
            value = value * 10 + (*text - '0');
    return value;
}

static void read_loop(OggDecoder *d)
{
    const int64_t start = tag(d, "LOOPSTART"), end = tag(d, "LOOPEND"), length = tag(d, "LOOPLENGTH");

    d->loop_start = 0;
    d->loop_end = d->ogg.frames;
    if (start < 0 || start >= d->ogg.frames)
        return;
    d->loop_start = start;
    if (end > start && end < d->ogg.frames)
        d->loop_end = end;
    else if (end < 0 && length > 0 && length < d->ogg.frames - start)
        d->loop_end = start + length;
}

static void open_file(OggDecoder *d, Request *r)
{
    ogg_packet packet;
    ogg_page page;
    int i;

    (void)r;
    d->broken = 1;
    ogg_sync_init(&d->sync);
    vorbis_info_init(&d->info);
    vorbis_comment_init(&d->comment);
    go_to_byte(d, 0);
    if (!next_page(d, &page) || ogg_stream_init(&d->stream, ogg_page_serialno(&page)) != 0 || ogg_stream_pagein(&d->stream, &page) != 0)
        return;
    for (i = 0; i < HEADERS; i++)
        if (!next_packet(d, &packet) || vorbis_synthesis_headerin(&d->info, &d->comment, &packet) != 0)
            return;
    if (d->info.channels != d->ogg.channels || d->info.rate != d->ogg.rate)
        return;
    d->audio_at = d->read_at - (size_t)(d->sync.fill - d->sync.returned);
    if (vorbis_synthesis_init(&d->dsp, &d->info) != 0 || vorbis_block_init(&d->dsp, &d->block) != 0)
        return;
    read_loop(d);
    d->broken = 0;
}

static int16_t to_sample(float x)
{
    /* A value that is not a number fails the first test too. */
    if (!(x > -1.0f))
        x = -1.0f;
    if (x > 1.0f)
        x = 1.0f;
    return (int16_t)(x * 32767.0f);
}

static void read_samples(OggDecoder *d, Request *r)
{
    const int channels = d->ogg.channels;
    int turns = 0; /* the ends of the file since the last sample */

    while (r->done < r->frames) {
        const int64_t end = r->looping ? d->loop_end : d->ogg.frames;
        float **pcm;
        int ready = vorbis_synthesis_pcmout(&d->dsp, &pcm), i, c;

        if (ready > r->frames - r->done)
            ready = r->frames - r->done;
        if (ready > end - d->at)
            ready = (int)(end > d->at ? end - d->at : 0);
        if (ready > 0) {
            for (i = 0; i < ready; i++)
                for (c = 0; c < channels; c++)
                    *r->out++ = to_sample(pcm[c][i]);
            vorbis_synthesis_read(&d->dsp, ready);
            d->at += ready;
            r->done += ready;
            turns = 0;
        } else if (d->at >= end || !decode_packet(d)) {
            /* A file with no sound in its loop would turn forever. */
            if (!r->looping || turns++ > 0)
                return;
            go_to(d, d->loop_start);
        }
    }
}

static void seek_to(OggDecoder *d, Request *r)
{
    int64_t at = r->at > 0 ? r->at : 0;

    if (r->looping && at >= d->loop_end)
        at = d->loop_start + (at - d->loop_start) % (d->loop_end - d->loop_start);
    go_to(d, at < d->ogg.frames ? at : d->ogg.frames);
}

OggDecoder *ogg_decode_open(const OggSource *source, const MediaOgg *ogg)
{
    OggDecoder *d = calloc(1, sizeof *d);

    if (d == NULL)
        return NULL;
    d->source = source;
    d->ogg = *ogg;
    if (!run(d, open_file, NULL)) {
        ogg_decode_close(d);
        return NULL;
    }
    return d;
}

void ogg_decode_close(OggDecoder *d)
{
    if (d == NULL)
        return;
    ogg_memory_free(&d->memory);
    free(d);
}

void ogg_decode_seek(OggDecoder *d, int64_t at, int looping)
{
    Request r = {.at = at, .looping = looping};

    run(d, seek_to, &r);
}

int ogg_decode_read(OggDecoder *d, int16_t *out, int frames, int looping)
{
    Request r = {.out = out, .frames = frames, .looping = looping};

    run(d, read_samples, &r);
    return r.done;
}

int ogg_decode_has_loop(const OggDecoder *d)
{
    return d->loop_start > 0 || d->loop_end < d->ogg.frames;
}

void ogg_decode_loop(const OggDecoder *d, int64_t *start, int64_t *end)
{
    *start = d->loop_start;
    *end = d->loop_end;
}

size_t ogg_decode_memory(const OggDecoder *d)
{
    return d->memory.most;
}
