/* The long sounds.
 *
 * A stream reads its file in parts of a quarter of a second, and OpenAL has up to two seconds waiting. Each frame gives a stream one part, so the start
 * of a song costs no more than its first parts. When a frame takes longer than two seconds, the source runs dry and stops, and the next frame
 * starts it again.
 */
#include "audio/sound_stream.h"

#include <stdint.h>
#include <string.h>

#include "assets.h"
#include "audio/sound_file.h"
#include "audio/wav.h"
#include "system_libs.h"

enum { STREAMS_MAX = 16, PARTS = 8, FIRST_PARTS = 2, PARTS_PER_SECOND = 4,
       AL_BUFFER = 0x1009, AL_STATE = 0x1010, AL_PLAYING = 0x1012, AL_PROCESSED = 0x1016, AL_SAMPLE_OFFSET = 0x1025 };

typedef struct Stream {
    unsigned source; /* 0: free */
    unsigned buffers[PARTS]; /* of OpenAL. They stay for the next stream */
    unsigned spare[PARTS];
    int spare_count;
    OggSource file;
    OggDecoder *decoder;
    int channels, rate, stereo, looping, ended;
    float loud;
    double played; /* the seconds of the parts that left the source */
    int queue[PARTS], first; /* the samples of each part in the source, in a ring that starts at "first" */
} Stream;

static Stream streams[STREAMS_MAX];

static Stream *stream_of(unsigned source)
{
    int i;

    for (i = 0; source != 0 && i < STREAMS_MAX; i++)
        if (streams[i].source == source)
            return &streams[i];
    return NULL;
}

/* Read one part and give it to the source. */
static void feed(Stream *s)
{
    static int16_t samples[MEDIA_SOUND_MAX_RATE / PARTS_PER_SECOND * MEDIA_SOUND_MAX_CHANNELS];
    const int wanted = s->rate / PARTS_PER_SECOND;
    int frames, channels = s->channels;

    if (s->ended || s->spare_count == 0)
        return;
    frames = ogg_decode_read(s->decoder, samples, wanted, s->looping);
    s->ended = frames < wanted;
    if (frames == 0)
        return;
    if (!s->stereo)
        channels = sound_mix_to_mono(samples, frames, channels);
    sound_make_louder(samples, frames * channels, s->loud);
    s->queue[(s->first + PARTS - s->spare_count) % PARTS] = frames;
    s->spare_count--;
    alBufferData(s->spare[s->spare_count], wav_format(channels), samples, frames * channels * (int)sizeof *samples, s->rate);
    alSourceQueueBuffers(s->source, 1, &s->spare[s->spare_count]);
}

int sound_stream_start(unsigned source, int sound, int stereo, float loud, int looping, float seconds)
{
    const SoundInfo *info = wav_info(sound);
    char path[ASSET_PATH_SIZE];
    Stream *s = streams;
    int i;

    sound_stream_stop(source);
    while (s < streams + STREAMS_MAX && s->source != 0)
        s++;
    if (s == streams + STREAMS_MAX || !sound_file_open(wav_path_of(sound, path, sizeof path), &s->file))
        return 0;
    s->decoder = ogg_decode_open(&s->file, &info->ogg);
    if (s->decoder == NULL) {
        sound_file_close(&s->file);
        return 0;
    }
    if (s->buffers[0] == 0)
        alGenBuffers(PARTS, s->buffers);
    memcpy(s->spare, s->buffers, sizeof s->spare);
    s->spare_count = PARTS;
    s->source = source;
    s->channels = info->channels;
    s->rate = info->rate;
    s->stereo = stereo && info->channels == 2;
    s->looping = looping;
    s->loud = loud;
    s->ended = 0;
    s->played = seconds > 0.0f ? seconds : 0.0;
    s->first = 0;
    if (seconds > 0.0f)
        ogg_decode_seek(s->decoder, (int64_t)((double)seconds * s->rate), looping);
    alSourcei(source, AL_BUFFER, 0);
    for (i = 0; i < FIRST_PARTS; i++)
        feed(s);
    alSourcePlay(source);
    return 1;
}

void sound_stream_stop(unsigned source)
{
    Stream *s = stream_of(source);

    if (s == NULL)
        return;
    alSourceStop(source);
    /* This takes the waiting parts from the source. */
    alSourcei(source, AL_BUFFER, 0);
    ogg_decode_close(s->decoder);
    sound_file_close(&s->file);
    s->decoder = NULL;
    s->source = 0;
}

int sound_stream_plays(unsigned source)
{
    const Stream *s = stream_of(source);

    return s != NULL && !(s->ended && s->spare_count == PARTS);
}

float sound_stream_seconds(unsigned source)
{
    const Stream *s = stream_of(source);
    int samples = 0;

    if (s == NULL)
        return -1.0f;
    alGetSourcei(source, AL_SAMPLE_OFFSET, &samples);
    return (float)(s->played + (double)samples / s->rate);
}

void sound_stream_frame(void)
{
    int i, done, state;

    for (i = 0; i < STREAMS_MAX; i++) {
        Stream *s = &streams[i];

        if (s->source == 0)
            continue;
        alGetSourcei(s->source, AL_PROCESSED, &done);
        for (; done > 0 && s->spare_count < PARTS; done--) {
            alSourceUnqueueBuffers(s->source, 1, &s->spare[s->spare_count++]);
            s->played += (double)s->queue[s->first] / s->rate;
            s->first = (s->first + 1) % PARTS;
        }
        feed(s);
        alGetSourcei(s->source, AL_STATE, &state);
        if (state != AL_PLAYING && s->spare_count < PARTS)
            alSourcePlay(s->source);
    }
}
