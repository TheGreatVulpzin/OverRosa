/* The long sounds, which play in parts. See sound_stream.c. */
#ifndef CL_AUDIO_SOUND_STREAM_H
#define CL_AUDIO_SOUND_STREAM_H

/* Start the file of a sound number on a source of OpenAL. With no "stereo" the two channels become one, because OpenAL gives a place only to a sound of
 * one channel. "loud" makes the samples louder. It starts "seconds" after the start of the file. Return 0 when too many play or the file is not good. */
int sound_stream_start(unsigned source, int sound, int stereo, float loud, int looping, float seconds);

/* Stop the stream of a source. A source with no stream stays as it is. */
void sound_stream_stop(unsigned source);

/* Say if a source has a stream that did not come to its end. */
int sound_stream_plays(unsigned source);

/* The seconds that the stream of a source played, with the ones before its start (sound_stream_start). They do not start again with the file.
 * -1: the source has no stream. */
float sound_stream_seconds(unsigned source);

/* Read the next part of each stream. Call it for each frame. */
void sound_stream_frame(void);

#endif /* CL_AUDIO_SOUND_STREAM_H */
