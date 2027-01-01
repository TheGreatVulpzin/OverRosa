/* Spatial sound sources and voice playback. */
#ifndef CL_AUDIO_SOUND_H
#define CL_AUDIO_SOUND_H
#include "sr_types.h"
void soundsimulation(const vec3 *position, const vec3 rotation[3], const vec3 *velocity);
void deletesound(int index);
/* How much the tires of a vehicle slide: the volume of the tire sound of the game. */
float vehicle_slip(const Object *object);
/* The place of the sound of the engine, or of the tires. */
void vehicle_sound_place(const Object *object, int is_engine, vec3 *place);
#endif
