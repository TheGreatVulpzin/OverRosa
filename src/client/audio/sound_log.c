/* The log of the sounds. SR_SOUND_LOG is the path of the file. With no such variable nothing happens.
 *
 * Each line starts with a letter and the number of the frame:
 *   L frame gain x y z rx ry rz                              the listener, and its axis to the right
 *   S frame source loop gain pitch reference x y z path      a sound starts. A reference of 0 is a sound in the head
 *   U frame source gain pitch                                it changes
 *   P frame source x y z                                     it moves
 *   O frame source seconds                                   it starts this far into its file
 *   E frame source                                           it stops before its end
 * tools/mix_sounds.py makes a WAV file from it, with the same rules as OpenAL.
 */
#include "audio/sound_log.h"

#include <stdio.h>
#include <stdlib.h>

#include "assets.h"
#include "audio/wav.h"
#include "system_libs.h"

enum { AL_STATE = 0x1010, AL_PLAYING = 0x1012 };

static FILE *file;
static int state; /* 0: not asked yet, 1: on, 2: off */
static unsigned frame;

static int is_on(void)
{
    if (state == 0) {
        const char *path = getenv("SR_SOUND_LOG");

        file = path != NULL && path[0] != 0 ? fopen(path, "w") : NULL;
        state = file != NULL ? 1 : 2;
    }
    return state == 1;
}

void sound_log_start(const AudioSound *sound, const vec3 *position, float gain, float pitch, int looping, float reference)
{
    char path[ASSET_PATH_SIZE];
    const vec3 head = {0.0f, 0.0f, 0.0f}, *at = position != NULL ? position : &head;

    if (is_on())
        fprintf(file, "S %u %u %d %.4f %.4f %.1f %.2f %.2f %.2f %s\n", frame, sound->source, looping, gain, pitch, position != NULL ? reference : 0.0f, at->x, at->y, at->z,
                wav_path_of(sound->buffer, path, sizeof path));
}

void sound_log_change(unsigned source, float gain, float pitch)
{
    if (is_on())
        fprintf(file, "U %u %u %.4f %.4f\n", frame, source, gain, pitch);
}

void sound_log_place(unsigned source, const vec3 *position)
{
    if (is_on())
        fprintf(file, "P %u %u %.2f %.2f %.2f\n", frame, source, position->x, position->y, position->z);
}

void sound_log_seconds(unsigned source, float seconds)
{
    if (is_on())
        fprintf(file, "O %u %u %.3f\n", frame, source, seconds);
}

void sound_log_frame(const vec3 *position, const vec3 rotation[3], float gain)
{
    if (!is_on())
        return;
    fprintf(file, "L %u %.4f %.2f %.2f %.2f %.3f %.3f %.3f\n", frame, gain, position->x, position->y, position->z, rotation[0].x, rotation[0].y, rotation[0].z);
    fflush(file);
    frame++;
}

void sound_log_stop(unsigned source)
{
    int playing = 0;

    if (!is_on())
        return;
    /* A sound that came to its end has no line: the mix plays each file whole, also when the game ran slower than the clock. */
    alGetSourcei(source, AL_STATE, &playing);
    if (playing == AL_PLAYING)
        fprintf(file, "E %u %u\n", frame, source);
}
