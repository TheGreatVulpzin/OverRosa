/* The real stars, from the strongest to the weakest. */
#ifndef CLIENT_RENDER_STAR_TABLE_H
#define CLIENT_RENDER_STAR_TABLE_H

#include <stdint.h>

typedef struct Star {
    uint16_t right_ascension; /* 65536 is a full turn */
    int16_t declination;      /* 32767 is the north pole */
    int16_t magnitude;        /* times 100 */
    int16_t color;            /* the color index (B-V) times 100: -30 is blue, 60 is the sun, 160 is red */
} Star;

extern const Star stars[];
extern const int star_count;

#endif
