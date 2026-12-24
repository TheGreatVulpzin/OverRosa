/* Apply the events in the client receive ring. */
#ifndef CL_SETUP_EVENTS_H
#define CL_SETUP_EVENTS_H
#include "sr_types.h"

void client_eventsimulation(void);

/* What a bullet does on a wall (0), a body (1), metal (2) or with no hit sound (3): the pictures and the sound of the base game. */
void event_hit_look(int kind, const vec3 *pos, const vec3 *vec, int with_sound);
#endif
