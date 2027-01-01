/* The light and the dark parts of the moon, one value for each face of the side that the Earth sees. */
#ifndef CLIENT_RENDER_MOON_TABLE_H
#define CLIENT_RENDER_MOON_TABLE_H

#include <stdint.h>

/* The faces around the whole ball, and from the north pole to the south pole. */
enum { MOON_AROUND = 72, MOON_HIGH = 44 };

/* From north to south, and from the east of the moon (Mare Crisium) to its west. 255 is the brightest face. */
extern const uint8_t moon_faces[MOON_HIGH][MOON_AROUND / 2];

#endif
