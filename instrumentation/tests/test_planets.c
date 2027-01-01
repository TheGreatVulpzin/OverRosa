/* The place of the planets (src/client/render/planets.h) against days that are in the almanacs, and the order of the star table. */
#include <math.h>
#include <stdio.h>

#include "render/planets.h"
#include "render/star_table.h"

#define DEGREE 0.017453292519943295

enum { MERCURY, VENUS, MARS, JUPITER, SATURN };

static int failures;

static void check(int good, const char *what, double value)
{
    if (!good) {
        printf("FAIL: %s (%.3f)\n", what, value);
        failures++;
    }
}

/* The angle between two places of the star map, in degrees. */
static double between(double ra, double dec, double ra2, double dec2)
{
    return acos(fmin(1.0, sin(dec * DEGREE) * sin(dec2 * DEGREE) + cos(dec * DEGREE) * cos(dec2 * DEGREE) * cos((ra - ra2) * DEGREE))) / DEGREE;
}

static double turn(double angle)
{
    angle = fmod(angle, 360.0);
    return angle < 0.0 ? angle + 360.0 : angle;
}

int main(void)
{
    Planet p[PLANET_COUNT];
    double sun, value;
    int i, day;

    /* 2000-01-01 12:00 UTC: the sun was at 18 h 45 m. */
    sun = planets_find(946728000.0, p);
    check(fabs(sun - 281.3) < 0.1, "the sun on 2000-01-01", sun);

    /* 2020-12-21 18:20 UTC: Jupiter and Saturn were a tenth of a degree apart. */
    planets_find(1608574800.0, p);
    value = between(p[JUPITER].right_ascension, p[JUPITER].declination, p[SATURN].right_ascension, p[SATURN].declination);
    check(value < 0.2, "Jupiter and Saturn on 2020-12-21", value);

    /* 2012-06-06 01:30 UTC: Venus went over the sun, which was at 22.68 degrees north. */
    sun = planets_find(1338946200.0, p);
    value = between(p[VENUS].right_ascension, p[VENUS].declination, sun, 22.68);
    check(value < 0.3, "Venus on the sun on 2012-06-06", value);

    /* 2020-10-13 and 2022-09-26: Mars and Jupiter were opposite the sun and very bright. */
    sun = planets_find(1602633600.0, p);
    value = turn(p[MARS].right_ascension - sun);
    check(fabs(value - 180.0) < 3.0, "Mars opposite the sun on 2020-10-13", value);
    check(fabs(p[MARS].magnitude + 2.6) < 0.2, "the light of Mars on 2020-10-13", p[MARS].magnitude);
    sun = planets_find(1664222400.0, p);
    value = turn(p[JUPITER].right_ascension - sun);
    check(fabs(value - 180.0) < 3.0, "Jupiter opposite the sun on 2022-09-26", value);
    check(fabs(p[JUPITER].magnitude + 2.9) < 0.2, "the light of Jupiter on 2022-09-26", p[JUPITER].magnitude);

    /* In 30 years no planet leaves the path of the sun, and the two inner ones stay near the sun. */
    for (day = 0; day < 365 * 30; day += 3) {
        sun = planets_find(946728000.0 + day * 86400.0, p);
        check(sun >= 0.0 && sun < 360.0, "the place of the sun", sun);
        for (i = 0; i < PLANET_COUNT; i++) {
            check(p[i].right_ascension >= 0.0 && p[i].right_ascension < 360.0 && fabs(p[i].declination) < 32.0, "the place of a planet", p[i].declination);
            check(p[i].magnitude > -5.0 && p[i].magnitude < (i == MERCURY ? 8.0 : 2.0), "the light of a planet", p[i].magnitude);
        }
        value = turn(p[VENUS].right_ascension - sun + 180.0) - 180.0;
        check(fabs(value) < 55.0, "Venus near the sun", value);
        value = turn(p[MERCURY].right_ascension - sun + 180.0) - 180.0;
        check(fabs(value) < 32.0, "Mercury near the sun", value);
    }

    check(star_count > 7000 && stars[0].magnitude == -146, "the first star is Sirius", stars[0].magnitude);
    for (i = 1; i < star_count; i++)
        check(stars[i].magnitude >= stars[i - 1].magnitude && stars[i].magnitude <= 650, "the order of the stars", i);

    sun = planets_find(1798761600.0, p);
    printf("2027-01-01: sun %.1f\n", sun);
    for (i = 0; i < PLANET_COUNT; i++)
        printf("  planet %d: right ascension %.1f, declination %.1f, magnitude %.1f\n", i, p[i].right_ascension, p[i].declination, p[i].magnitude);
    printf("%d failures\n", failures);
    return failures != 0;
}
