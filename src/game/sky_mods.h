/* The sky of the active mods (sky_records.h), for the server and a client. */
#ifndef SR_SKY_MODS_H
#define SR_SKY_MODS_H

#include <math.h>

#include "sky_records.h"

#ifdef SR_OVERROSA_TABLES

void sky_reload(void);
const SkyRecord *sky_rules(void);

/* How far up the sun is now, from -1 to 1. "angle" is the hour: 0 at noon, and a full turn in a day. */
double sky_height(double angle);

#else

static __inline void sky_reload(void) {}

/* The sky of the game. */
static __inline const SkyRecord *sky_rules(void)
{
    static const SkyRecord plain = {.night_brightness = 1.0f, .moon_brightness = 1.0f, .star_brightness = 1.0f, .light_pollution = SKY_AUTO, .moon_phase = SKY_AUTO, .date = SKY_TODAY};

    return &plain;
}

static __inline double sky_height(double angle) { return cos(angle); }

#endif

#endif /* SR_SKY_MODS_H */
