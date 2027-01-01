/* The record of the sky: a section of content/<file>.ini with type=sky.
 *
 * With no record the sky is the one of the game: the sun goes straight over the map, and the night has the stars and the moon of today. A record with
 * date, latitude or longitude gives the sun its real way for that day and place, so the days are longer in summer and the sun is low in winter.
 *
 * The server and a client find the sun with the same functions, so the condition "night" is the same on both. With more than one record the last one
 * wins. The code has no dependency on the game.
 */
#ifndef SR_SKY_RECORDS_H
#define SR_SKY_RECORDS_H

#include "mod_records.h"

#define SKY_RECORDS_MAX 64
#define SKY_AUTO (-1.0f)     /* light_pollution and moon_phase: the game finds the value */
#define SKY_TODAY (-1000000) /* date */

typedef struct SkyRecord {
    char name[MOD_NAME_SIZE];
    float night_brightness, moon_brightness, star_brightness; /* 1 is the sky of the game */
    float light_pollution; /* 0 to 1, or SKY_AUTO */
    float moon_phase;      /* 0 is the new moon and 0.5 the full moon, or SKY_AUTO */
    int date;              /* days after 1970-01-01, or SKY_TODAY */
    float latitude, longitude, north_offset; /* degrees */
    int has_place;         /* 1: the sun has its real way for the date and the place */
} SkyRecord;

extern const ModType mod_type_sky;

/* The sky of a records file: the last record, or the one of the game. */
void sky_rules_build(SkyRecord *sky, const char *text, size_t length);

/* The time that the sky shows, in seconds after 1970-01-01 UTC. "now" is the clock of the computer. A date of the record is noon at its longitude. */
double sky_time(const SkyRecord *sky, double now);

/* The place of the sun for a time: its longitude on its way through the stars, and how far north of the equator it is. Both are in degrees. */
void sky_sun_place(double time, double *longitude, double *declination);

/* How far up the sun is: 1 is straight up, and below 0 it is under the ground. "angle" is the hour: 0 at noon, and a full turn in a day. */
double sky_sun_up(const SkyRecord *sky, double angle, double now);

#endif /* SR_SKY_RECORDS_H */
