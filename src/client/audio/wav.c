/* The OpenAL buffer of a sound number: loaded from a WAV file, or made from waves. */
#include "audio/wav.h"

#include <math.h>
#include <stdint.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "media_check.h"
#include "content_limits.h"
#include "setup/registry_reload.h"
#include "system_libs.h"
#include "client.h"
#include "sr_math.h"
#include "sr_os.h"
#include "sr_runtime.h"

enum { AL_FORMAT_MONO8 = 0x1100, AL_FORMAT_MONO16 = 0x1101, AUDIO_U8 = 0x0008, AUDIO_S8 = 0x8008,
       AUDIO_S16LSB = 0x8010, TONE_SAMPLES = 0x4000, NOISE_SAMPLES = 0x10000, SAMPLE_RATE = 44100, SAMPLE_RATE_HZ = 0xac44,
       SOUND_BUFFERS = SR_SOUND_BUFFERS };

/* The reference distance of a new sound of a mod: the value of most base sounds. */
#define REGISTRY_SOUND_REFERENCE 10.0f

#define g_soundlist sr_data_soundlist

/* The audio spec of SDL: 32 bytes. The loader fills all of them. */
typedef struct WavSpec {
    int frequency;
    uint16_t format;
    uint8_t channels;
    uint8_t rest[25];
} WavSpec;

/* Say if a sound is safe to give to OpenAL. The sound must be mono, with 8 bit or 16 bit
 * integer samples, a rate from 4000 to 96000 Hz, and a length from one sample to 60 seconds.
 * The 16 bit samples must be little endian. */
int wav_accepts(int frequency, unsigned format, unsigned channels, unsigned length)
{
    unsigned bytes;

    if (format == AUDIO_U8 || format == AUDIO_S8)
        bytes = 1;
    else if (format == AUDIO_S16LSB)
        bytes = 2;
    else
        return 0;
    /* The limits are the ones that the host checks before it offers a sound (media_check.c). */
    return media_wav_rules_ok(frequency, bytes, channels, length);
}

/* The format of OpenAL for an accepted sound. */
int wav_format(unsigned format)
{
    return (format == AUDIO_U8 || format == AUDIO_S8) ? AL_FORMAT_MONO8 : AL_FORMAT_MONO16;
}

/* Give the path of a file of the sound folder, or of the mod that replaces it. Return 0 when the
 * name does not fit. */
int wav_file_path(const char *name, char *out, size_t size)
{
    char game_path[ASSET_PATH_SIZE];
    int length = snprintf(game_path, sizeof game_path, "sound/%s", name);

    return length > 0 && (size_t)length < sizeof game_path && asset_path(game_path, out, size) >= 0;
}

/* The sounds that came from a file of a slot. A sound loads again when its file changes. There is one entry for each sound, and the sounds of the
 * registry start at CONTENT_SOUND_FIRST with a list of their own, so this list is never full. */
enum { TRACKED_SOUNDS = CONTENT_SOUND_FIRST };

typedef struct TrackedSound {
    int sound;
    float reference;
    char name[64];
    char resolved[ASSET_PATH_SIZE];
} TrackedSound;

static TrackedSound tracked_sounds[TRACKED_SOUNDS];
static int tracked_sound_total;

static void track_sound(int sound, const char *name, float reference, const char *resolved)
{
    TrackedSound *entry = NULL;
    int i;

    if (strlen(name) >= sizeof entry->name)
        return;
    for (i = 0; i < tracked_sound_total; i++)
        if (tracked_sounds[i].sound == sound) {
            entry = &tracked_sounds[i];
            break;
        }
    if (entry == NULL) {
        if (tracked_sound_total >= TRACKED_SOUNDS)
            return;
        entry = &tracked_sounds[tracked_sound_total++];
    }
    entry->sound = sound;
    entry->reference = reference;
    strcpy(entry->name, name);
    snprintf(entry->resolved, sizeof entry->resolved, "%s", resolved);
}

static float seconds_of[SOUND_BUFFERS];

float wav_seconds(int sound)
{
    return seconds_of[sound];
}

/* Load a WAV file into the buffer of a sound number. The loader refuses a sound that wav_accepts
 * refuses. The record keeps the reference distance and the loaded flag becomes 1. Return 1 when the
 * sound loads. */
static int load_wav_file(int sound, const char *file_path, float reference)
{
    SoundBuffer *record = &cl_data_sound_buffers[sound];
    void *file = SDL_RWFromFile(file_path, "rb");
    WavSpec spec;
    unsigned char *data = NULL;
    unsigned length = 0;
    int loaded = 0;

    if (file != NULL && SDL_LoadWAV_RW(file, 1, &spec, &data, &length) != NULL) {
        if (wav_accepts(spec.frequency, spec.format, spec.channels, length)) {
            /* A 16 bit sound with an odd length loses its last byte. */
            int size = (int)(wav_format(spec.format) == AL_FORMAT_MONO16 ? (length & ~1u) : length);

            alBufferData(record->buffer, wav_format(spec.format), data, size, spec.frequency);
            record->reference = reference;
            record->loaded = 1;
            seconds_of[sound] = (float)size / (float)(spec.frequency * (wav_format(spec.format) == AL_FORMAT_MONO16 ? 2 : 1));
            loaded = 1;
        }
        SDL_FreeWAV(data);
    }
    return loaded;
}

/* Load the file of the sound folder. */
void __cdecl loadwav(int sound, const char *path, float reference)
{
    char file_path[ASSET_PATH_SIZE];

    if (cl_data_audio_enabled == 0)
        return;
    if (wav_file_path(path, file_path, sizeof file_path) && load_wav_file(sound, file_path, reference))
        track_sound(sound, path, reference, file_path);
}

/* Load the file of a mod into a number of the sound registry. A number below the free range or past
 * the buffers is refused, so a mod never takes a base sound. */
static int load_registry_sound(int sound, const char *file)
{
    if (cl_data_audio_enabled == 0 || sound < g_soundlist.num_sounds || sound < ASSET_SOUND_FIRST ||
        sound >= SOUND_BUFFERS)
        return 0;
    /* A sound of a server goes through the shared rules before SDL reads it. */
    if (!registry_file_passes(ASSET_KIND_SOUND, file))
        return 0;
    return load_wav_file(sound, file, REGISTRY_SOUND_REFERENCE);
}

/* A sample times the factor. A sum that is over the limit bends to it, so a loud part keeps its form. */
static int16_t louder_sample(float value, float loud)
{
    const float x = value * loud, bend = 1.0f + x * x * x * x;

    return (int16_t)(x / sqrtf(sqrtf(bend)) * 32767.0f);
}

const char *wav_path_of(int sound, char *out, size_t size)
{
    int i;

    out[0] = 0;
    if (sound >= ASSET_SOUND_FIRST) {
        if (asset_core_registry_file(ASSET_KIND_SOUND, sound, out, size) != 1)
            out[0] = 0;
        return out;
    }
    for (i = 0; i < tracked_sound_total; i++)
        if (tracked_sounds[i].sound == sound)
            snprintf(out, size, "%s", tracked_sounds[i].resolved);
    return out;
}

int wav_load_louder(int sound, float loud, unsigned buffer)
{
    char path[ASSET_PATH_SIZE];
    WavSpec spec;
    unsigned char *data = NULL;
    int16_t *out;
    unsigned length = 0, count, i;
    void *file;
    int good = 0, wide;

    if (sound < ASSET_SOUND_FIRST || wav_path_of(sound, path, sizeof path)[0] == 0 || !registry_file_passes(ASSET_KIND_SOUND, path))
        return 0;
    file = SDL_RWFromFile(path, "rb");
    if (file == NULL || SDL_LoadWAV_RW(file, 1, &spec, &data, &length) == NULL)
        return 0;
    if (wav_accepts(spec.frequency, spec.format, spec.channels, length)) {
        wide = wav_format(spec.format) == AL_FORMAT_MONO16;
        count = wide ? length / 2 : length;
        out = malloc((size_t)count * sizeof *out);
        for (i = 0; out != NULL && i < count; i++)
            out[i] = louder_sample(wide                         ? (float)((const int16_t *)data)[i] / 32768.0f
                                   : spec.format == AUDIO_S8    ? (float)(signed char)data[i] / 128.0f
                                                                : ((float)data[i] - 128.0f) / 128.0f, loud);
        if (out != NULL)
            alBufferData(buffer, AL_FORMAT_MONO16, out, (int)(count * sizeof *out), spec.frequency);
        good = out != NULL;
        free(out);
    }
    SDL_FreeWAV(data);
    return good;
}

/* A sound of a mod went away: the number plays nothing. */
static void clear_registry_sound(int sound)
{
    if (sound >= ASSET_SOUND_FIRST && sound < SOUND_BUFFERS)
        cl_data_sound_buffers[sound].loaded = 0;
}

/* Load again each sound whose file is not the file that it was loaded from, and the new sounds of the
 * mods (the sound registry). Call it when no sound plays on the buffers (a buffer in use cannot take new
 * data). Return the number of sounds that changed. */
int sounds_reload_changed(void)
{
    int count = tracked_sound_total, reloaded = 0, i;

    for (i = 0; i < count; i++) {
        TrackedSound copy = tracked_sounds[i];
        char now[ASSET_PATH_SIZE];

        if (!wav_file_path(copy.name, now, sizeof now) || strcmp(now, copy.resolved) == 0)
            continue;
        loadwav(copy.sound, copy.name, copy.reference);
        reloaded += strcmp(tracked_sounds[i].resolved, now) == 0;
    }
    return reloaded + registry_reload_changed(ASSET_KIND_SOUND, load_registry_sound, clear_registry_sound);
}

/* The two tones of the dial pad key: the column and the row, in Hz. Key 0 is the fourth row. */
static void key_tones(int key, float *column, float *row)
{
    *column = 0.0f;
    *row = 0.0f;
    if (key == 1 || key == 4 || key == 7)
        *column = 1209.0f;
    if (key == 2 || key == 5 || key == 8 || key == 0)
        *column = 1336.0f;
    if (key == 3 || key == 6 || key == 9)
        *column = 1477.0f;
    if (key == 1 || key == 2 || key == 3)
        *row = 697.0f;
    if (key == 4 || key == 5 || key == 6)
        *row = 770.0f;
    if (key == 7 || key == 8 || key == 9)
        *row = 852.0f;
    if (key == 0)
        *row = 941.0f;
}

/* One step of four chained one pole filters with a cubic limit on the last one. The input is a
 * sample of 16 bits. The state is four floats. The result is the last stage. */
static float noise_filter(float state[4], int sample)
{
    state[0] = (float)((((float)((float)((float)sample / 32768.0) - (float)(state[3] * 1.0 * 4.0))) - state[0]) *
                           0.02500000037252903 + state[0]);
    state[1] = (float)((state[0] - state[1]) * 0.02500000037252903 + state[1]);
    state[2] = (float)((state[1] - state[2]) * 0.02500000037252903 + state[2]);
    state[3] = (float)((state[2] - state[3]) * 0.02500000037252903 + state[3]);
    state[3] = (float)(state[3] - ((double)state[3] * state[3] * state[3]) / 6.0);
    return state[3];
}

/* Make the buffer of a sound number from waves. A dial pad key gets its two tones added: 0x4000
 * bytes at 44100 Hz. The sound of the engine_train number gets a filtered noise: a saw wave, four
 * low pass stages with a soft cubic limit, and a gain of 3, in 0x20000 bytes. The reference
 * distance is set for every number. The waves go through audio_play_buffer. */
void __cdecl createwav(int sound, float reference)
{
    int16_t *wave = cl_data_audio_play_buffer;
    int i;

    if (g_soundlist.digit[0] <= sound && sound <= g_soundlist.digit[9]) {
        float phase_column = 0.0f;
        float phase_row = 0.0f;
        float column;
        float row;

        key_tones(sound - g_soundlist.digit[0], &column, &row);
        for (i = 0; i < TONE_SAMPLES; i++) {
            wave[i] = (int16_t)cl_ftoi(x87_sin((double)phase_column) * 1.0 * 8192.0);
            wave[i] = (int16_t)cl_ftoi((double)(int)wave[i] + x87_sin((double)phase_row) * 1.0 * 8192.0);
            phase_column = (float)(phase_column + (float)(((column + column) * 3.14159265359) / SAMPLE_RATE));
            phase_row = (float)(phase_row + (float)(((row + row) * 3.14159265359) / SAMPLE_RATE));
        }
        alBufferData(cl_data_sound_buffers[sound].buffer, AL_FORMAT_MONO16, wave, TONE_SAMPLES,
                             SAMPLE_RATE_HZ);
        cl_data_sound_buffers[sound].loaded = 1;
    }
    cl_data_sound_buffers[sound].reference = reference;
    if (sound == g_soundlist.engine_train) {
        float phase = 0.0f;
        float state[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

        for (i = 0; i < NOISE_SAMPLES; i++) {
            double whole = floor((double)phase);

            wave[i] = (int16_t)cl_ftoi(fabs((double)phase - whole) * 16384.0 - 8192.0);
            phase = (float)(phase + 9.765625E-4);
        }
        for (i = 0; i < NOISE_SAMPLES; i++) {
            float last = noise_filter(state, wave[i]);

            if (i > TONE_SAMPLES - 1)
                wave[i] = (int16_t)cl_ftoi(last * 65536.0);
        }
        for (i = 0; i < TONE_SAMPLES; i++)
            wave[i] = (int16_t)cl_ftoi(noise_filter(state, wave[i]) * 65536.0);
        for (i = 0; i < NOISE_SAMPLES; i++)
            wave[i] = (int16_t)(wave[i] * 3);
        alBufferData(cl_data_sound_buffers[sound].buffer, AL_FORMAT_MONO16, wave, NOISE_SAMPLES * 2,
                             SAMPLE_RATE_HZ);
        cl_data_sound_buffers[sound].loaded = 1;
    }
}
