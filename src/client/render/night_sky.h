/* The sky from the evening to the morning: the stars, the moon, the colors of the twilight and the glow of a city. See night_sky.c. */
#ifndef CL_RENDER_NIGHT_SKY_H
#define CL_RENDER_NIGHT_SKY_H

#include "sr_types.h"

/* Turn the light of the sun to the place that a mod gives the sun (type=sky). With no such mod the light stays as it is. Call it before the colors. */
void night_sky_sun_light(double tilt, double heading, float light[4]);

/* Set the sun of this frame. "tilt" is its angle from straight up, and it grows from the morning to the evening. Call it with the colors of the sun in
 * cl_data_light_*. At night the light of the world comes from the moon after this call. */
void night_sky_setup(double tilt, double heading);

/* The direction to the sun, also when it is under the ground. */
const vec3 *night_sky_sun(void);

/* Draw the landscape between these two calls. The shader of the game gives it the same light at all hours. */
void night_sky_land_begin(void);
void night_sky_land_end(void);

/* Draw the stars and the moon. Call it with the view of the frame, before the air (renderframeatmosphere) goes over them. */
void night_sky_draw_far(void);

/* Draw the sun, the colors of the twilight and the glow of the lamps. Call it with the view of the frame, after the air. */
void night_sky_draw_near(void);

/* Set how the color of the air goes on the picture. */
void night_sky_air_blend(void);

/* The glass of the windows shows the sky. Put the sky of this hour in the text of a shader with such a glass, and give the new text back. The file of the
 * game does not change. */
char *night_sky_source(char *source);

/* A shooting star goes across the sky from time to time. Call it in each tick. */
void night_sky_tick(void);

/* A test starts a shooting star in the middle of the view. */
extern int cl_meteor_test;

/* A test sets the part of the year, 0 to 1. Below 0 the date of the computer counts. */
extern double cl_year_test;

/* A test sets the phase of the moon: 0 is the new moon and 0.5 the full moon. Negative means the moon of today. */
extern double cl_moon_phase_test;

#endif /* CL_RENDER_NIGHT_SKY_H */
