/* The shadow volume of a model. See shadow.c. */
#ifndef CL_RENDER_SHADOW_H
#define CL_RENDER_SHADOW_H

#include "sr_types.h"

void __cdecl rendermodelshadow(int model, const void *placement, const vec3 rotation[3]);

/* The volume of a lamp starts a little behind its triangle, as a factor for the distance from the lamp. The street is a sheet with two sides at one place, so
 * a volume that starts exactly there puts dark points on the line between two triangles. */
#define LAMP_SHADOW_START 1.002f

/* The same for a lamp at a place of the world. The volume ends "push" times as far from the lamp as the model. */
void rendermodellampshadow(int model, const vec3 *placement, const vec3 rotation[3], const vec3 *lamp, float push);

/* Put the volume of a lamp in cl_data_shadow_list, in the axes of the model. Gives the number of points. */
int model_lamp_volume(int model, const vec3 *placement, const vec3 rotation[3], const vec3 *lamp, float push);

#endif /* CL_RENDER_SHADOW_H */
