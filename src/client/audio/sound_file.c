/* The samples of a sound file.
 *
 * A WAV file and a short OGG file come whole into the memory. A long OGG file does not: one minute of stereo takes 10 MB, so sound_stream.c reads it
 * in parts while it plays. An OGG file that names a loop inside itself plays in parts too, because a buffer of OpenAL can repeat only as a whole.
 */
#include "audio/sound_file.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "audio/wav.h"
#include "media_check.h"
#include "sr_os.h"
#include "system_libs.h"

enum { AUDIO_U8 = 0x0008, AUDIO_S16LSB = 0x8010, FROM_START = 0, FROM_END = 2, WHOLE_SECONDS = 10 };

/* The audio spec of SDL: 32 bytes. The loader fills all of them. */
typedef struct WavSpec {
    int frequency;
    uint16_t format;
    uint8_t channels;
    uint8_t rest[25];
} WavSpec;

int sound_mix_to_mono(int16_t *samples, int frames, int channels)
{
    int i;

    for (i = 0; channels == 2 && i < frames; i++)
        samples[i] = (int16_t)((samples[i * 2] + samples[i * 2 + 1]) / 2);
    return 1;
}

void sound_make_louder(int16_t *samples, int count, float loud)
{
    int i;

    for (i = 0; loud > 1.0f && i < count; i++) {
        const float x = (float)samples[i] / 32768.0f * loud, bend = 1.0f + x * x * x * x;

        samples[i] = (int16_t)(x / sqrtf(sqrtf(bend)) * 32767.0f);
    }
}

static int read_wav(const char *path, SoundInfo *info, SoundSamples *samples)
{
    void *file = SDL_RWFromFile(path, "rb");
    WavSpec spec;
    unsigned char *data = NULL;
    unsigned length = 0, count, i;

    if (file == NULL || SDL_LoadWAV_RW(file, 1, &spec, &data, &length) == NULL)
        return 0;
    if (wav_accepts(spec.frequency, spec.format, spec.channels, length)) {
        count = (spec.format == AUDIO_S16LSB ? length / 2 : length) / spec.channels * spec.channels;
        samples->data = malloc((size_t)count * sizeof *samples->data);
        for (i = 0; samples->data != NULL && i < count; i++)
            samples->data[i] = spec.format == AUDIO_S16LSB ? ((const int16_t *)data)[i]
                               : (int16_t)((spec.format == AUDIO_U8 ? data[i] - 128 : (signed char)data[i]) * 256);
        samples->frames = (int)(count / spec.channels);
        info->channels = spec.channels;
        info->rate = spec.frequency;
    }
    SDL_FreeWAV(data);
    return samples->data != NULL;
}

/* ---- OGG ---- */

static size_t disk_read(void *user, void *to, size_t size)
{
    return os_fread(to, 1, size, user);
}

static void disk_seek(void *user, size_t at)
{
    os_fseek(user, (long)at, FROM_START);
}

int sound_file_open(const char *path, OggSource *source)
{
    long size;

    memset(source, 0, sizeof *source);
    source->user = os_fopen(path, "rb");
    if (source->user == NULL)
        return 0;
    os_fseek(source->user, 0, FROM_END);
    size = os_ftell(source->user);
    os_fseek(source->user, 0, FROM_START);
    source->read = disk_read;
    source->seek = disk_seek;
    source->size = size > 0 ? (size_t)size : 0;
    if (source->size > 0 && source->size <= MEDIA_SOUND_MAX_FILE)
        return 1;
    sound_file_close(source);
    return 0;
}

void sound_file_close(OggSource *source)
{
    if (source->user != NULL)
        os_fclose(source->user);
    source->user = NULL;
}

static int check_ogg(const OggSource *source, MediaOgg *ogg)
{
    uint8_t *bytes = malloc(source->size);
    int good = 0;

    if (bytes != NULL && source->read(source->user, bytes, source->size) == source->size)
        good = media_check_ogg(bytes, source->size, ogg) == NULL;
    free(bytes);
    return good;
}

static int read_ogg(const char *path, SoundInfo *info, SoundSamples *samples)
{
    OggSource source;
    OggDecoder *decoder = NULL;
    int good = 0;

    if (!sound_file_open(path, &source))
        return 0;
    if (check_ogg(&source, &info->ogg))
        decoder = ogg_decode_open(&source, &info->ogg);
    if (decoder != NULL) {
        const int64_t frames = info->ogg.frames;
        int64_t from, to;

        info->channels = info->ogg.channels;
        info->rate = info->ogg.rate;
        ogg_decode_loop(decoder, &from, &to);
        info->loop_start = (float)((double)from / info->rate);
        info->loop_end = (float)((double)to / info->rate);
        info->streams = frames > (int64_t)info->rate * WHOLE_SECONDS || ogg_decode_has_loop(decoder);
        if (info->streams) {
            samples->frames = (int)frames;
            good = 1;
        } else {
            samples->data = malloc((size_t)frames * (size_t)info->channels * sizeof *samples->data);
            samples->frames = samples->data != NULL ? ogg_decode_read(decoder, samples->data, (int)frames, 0) : 0;
            good = samples->frames > 0;
        }
        ogg_decode_close(decoder);
    }
    sound_file_close(&source);
    return good;
}

int sound_file_read(const char *path, SoundInfo *info, SoundSamples *samples)
{
    const size_t length = strlen(path);
    int good;

    memset(info, 0, sizeof *info);
    memset(samples, 0, sizeof *samples);
    good = length > 4 && _stricmp(path + length - 4, ".ogg") == 0 ? read_ogg(path, info, samples) : read_wav(path, info, samples);
    if (good) {
        info->seconds = (float)samples->frames / (float)info->rate;
        if (!(info->loop_end > 0.0f))
            info->loop_end = info->seconds;
        return 1;
    }
    free(samples->data);
    samples->data = NULL;
    return 0;
}
