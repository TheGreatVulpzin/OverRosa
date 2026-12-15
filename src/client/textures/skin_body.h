/* The skinned body of the humans (slice S5c). See skin_body.c. */
#ifndef CL_TEXTURES_SKIN_BODY_H
#define CL_TEXTURES_SKIN_BODY_H

#include "sr_types.h"

/* Read the files of the body once: the parts model/<name>_0.csm, model/<name>_1.csm and so on, with the pictures
 * data/texture/<name>_N.png. Return the number of parts, or 0 when there is no body or a file fails a check. A later call does nothing. */
int skin_body_load(const char *name);

/* The number of parts of the body that is loaded, or 0. */
int skin_body_parts(void);

/* Pose the body of one human from its 15 bones. Return 0 when the human has no body of its own (index past
 * CONTENT_SKIN_HUMANS, or no body loaded). */
int skin_body_pose(int human, const Human *state);

/* The model number and the texture number of a part. */
int skin_body_model(int human, int part);
int skin_body_texture(int part);

#endif /* CL_TEXTURES_SKIN_BODY_H */
