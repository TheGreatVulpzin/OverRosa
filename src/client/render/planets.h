/* The place of the planets in the sky. */
#ifndef CLIENT_RENDER_PLANETS_H
#define CLIENT_RENDER_PLANETS_H

enum { PLANET_COUNT = 5 }; /* Mercury, Venus, Mars, Jupiter and Saturn: the ones that the eye can see */

typedef struct Planet {
    double right_ascension, declination; /* degrees on the star map */
    double magnitude;
} Planet;

/* Find the planets for a time, in seconds after 1970-01-01 UTC. Returns the right ascension of the sun in degrees. */
double planets_find(double time, Planet planets[PLANET_COUNT]);

#endif
