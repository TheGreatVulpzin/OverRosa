/* An optional log of the sounds, to test them and to make a video with sound. See sound_log.c. */
#ifndef CL_AUDIO_SOUND_LOG_H
#define CL_AUDIO_SOUND_LOG_H

#include "sr_types.h"
#include "sr_audio_types.h"

/* A sound starts. A "position" of NULL is the head of the listener. */
void sound_log_start(const AudioSound *sound, const vec3 *position, float gain, float pitch, int looping, float reference);

/* A new volume and pitch of a source. */
void sound_log_change(unsigned source, float gain, float pitch);
/* A source that moves, and one that starts in the middle of its file. */
void sound_log_place(unsigned source, const vec3 *position);
void sound_log_seconds(unsigned source, float seconds);

/* A frame ends: the place of the listener, and the sources that still play. */
void sound_log_frame(const vec3 *position, const vec3 rotation[3], float gain);

/* Call it before a source stops. A sound that came to its end by itself gets no line. */
void sound_log_stop(unsigned source);

#endif /* CL_AUDIO_SOUND_LOG_H */
