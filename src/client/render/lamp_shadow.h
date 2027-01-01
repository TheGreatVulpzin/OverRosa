/* The shadow volumes of a lamp. See lamp_shadow.c. */
#ifndef CL_RENDER_LAMP_SHADOW_H
#define CL_RENDER_LAMP_SHADOW_H

#include "sr_types.h"

/* Draw the volumes of everything in the range of a lamp. The caller sets the state of the shadow pass (glstateshadowtwoside), the program and the
 * array of the positions. */
void lamp_shadow_draw(const vec3 *lamp, float range);

/* The corners of a model changed (a body, a model that plays a clip, or a new model in the slot), so its kept volumes are old. */
void lamp_shadow_model_changed(int model);

#endif /* CL_RENDER_LAMP_SHADOW_H */
