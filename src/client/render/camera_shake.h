/* The shake of the camera: the camera moves and turns a little, and the shake gets weaker until its end. */
#ifndef CL_RENDER_CAMERA_SHAKE_H
#define CL_RENDER_CAMERA_SHAKE_H

#include "sr_types.h"

/* How far the camera is from its usual place and turn. The place is in the axes of the camera, and the angles are in radians. */
typedef struct CameraShake {
    vec3 move;
    float pitch, yaw, roll;
} CameraShake;

/* Start a shake. "now" and "seconds" are in seconds, and "frequency" is how many times in a second the camera changes its direction. A strength of 1 is
 * strong. More than one shake can run, and they add up. When there are too many, the weakest one goes. */
void camera_shake_start(double now, float strength, double seconds, float frequency);

/* Add one shake with a strength that the caller knows. */
void camera_shake_add(CameraShake *out, double now, float strength, float frequency);

/* Add the shakes that run. Return 1 when there is one. */
int camera_shake_now(CameraShake *out, double now);

/* Turn and move a camera. */
void camera_shake_apply(const CameraShake *shake, vec3 *pos, vec3 rot[3]);

void camera_shake_clear(void);

#endif /* CL_RENDER_CAMERA_SHAKE_H */
