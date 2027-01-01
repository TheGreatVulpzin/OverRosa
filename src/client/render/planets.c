/* The place of the planets in the sky, from the ellipse of each one around the sun.
 *
 * The numbers and the steps are the ones of JPL for the years 1800 to 2050 (https://ssd.jpl.nasa.gov/planets/approx_pos.html). The error is under 1
 * percent of a degree. */
#include "render/planets.h"

#include <math.h>

#define DEGREE 0.017453292519943295
#define START 946728000.0      /* 2000-01-01 12:00 UTC */
#define CENTURY 3155760000.0   /* seconds */
#define EARTH_TILT 23.43928    /* degrees */

/* The size (the distance to the sun is 1 for the Earth), the form, the tilt, the place, the nearest point to the sun and the place where the way goes up,
 * in degrees. Then the change of each one in 100 years. */
typedef struct Way {
    double now[6], change[6];
} Way;

static const Way earth = {{1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0.0}, {0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0.0}};
static const Way ways[PLANET_COUNT] = {
    {{0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593}, {0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081}},
    {{0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255}, {0.00000390, -0.00004107, -0.00078890, 58517.81538729, 0.00268329, -0.27769418}},
    {{1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891}, {0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343}},
    {{5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909}, {-0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106}},
    {{9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448}, {-0.00125060, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794}},
};
/* The magnitude at distance 1 with full light, and its change for the angle between the sun and the eye. */
static const double lights[PLANET_COUNT][4] = {{-0.42, 0.0380, -0.000273, 0.000002}, {-4.40, 0.0009, 0.000239, -0.00000065}, {-1.52, 0.016, 0.0, 0.0}, {-9.40, 0.005, 0.0, 0.0}, {-8.88, 0.044, 0.0, 0.0}};

static void find_place(const Way *way, double centuries, double out[3])
{
    double v[6], m, e, x, y, argument, node, tilt;
    int i;

    for (i = 0; i < 6; i++)
        v[i] = way->now[i] + way->change[i] * centuries;
    m = fmod(v[3] - v[4], 360.0) * DEGREE;
    e = m + v[1] * sin(m);
    for (i = 0; i < 8; i++)
        e += (m - (e - v[1] * sin(e))) / (1.0 - v[1] * cos(e));
    x = v[0] * (cos(e) - v[1]);
    y = v[0] * sqrt(1.0 - v[1] * v[1]) * sin(e);
    argument = (v[4] - v[5]) * DEGREE;
    node = v[5] * DEGREE;
    tilt = v[2] * DEGREE;
    out[0] = (cos(argument) * cos(node) - sin(argument) * sin(node) * cos(tilt)) * x - (sin(argument) * cos(node) + cos(argument) * sin(node) * cos(tilt)) * y;
    out[1] = (cos(argument) * sin(node) + sin(argument) * cos(node) * cos(tilt)) * x - (sin(argument) * sin(node) - cos(argument) * cos(node) * cos(tilt)) * y;
    out[2] = sin(argument) * sin(tilt) * x + cos(argument) * sin(tilt) * y;
}

static double length_of(const double v[3])
{
    return sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

/* Turn a direction from the plane of the Earth's way to the star map. Returns the right ascension. */
static double on_star_map(const double v[3], double *declination)
{
    const double c = cos(EARTH_TILT * DEGREE), s = sin(EARTH_TILT * DEGREE), y = c * v[1] - s * v[2], z = s * v[1] + c * v[2];
    const double right_ascension = atan2(y, v[0]) / DEGREE;

    *declination = asin(z / length_of(v)) / DEGREE;
    return right_ascension < 0.0 ? right_ascension + 360.0 : right_ascension;
}

double planets_find(double time, Planet planets[PLANET_COUNT])
{
    const double centuries = (time - START) / CENTURY;
    double eye[3], to_sun[3], unused;
    int i, k;

    find_place(&earth, centuries, eye);
    for (i = 0; i < PLANET_COUNT; i++) {
        double place[3], to[3], sun, distance, angle;

        find_place(&ways[i], centuries, place);
        for (k = 0; k < 3; k++)
            to[k] = place[k] - eye[k];
        sun = length_of(place);
        distance = length_of(to);
        angle = acos((place[0] * to[0] + place[1] * to[1] + place[2] * to[2]) / (sun * distance)) / DEGREE;
        planets[i].right_ascension = on_star_map(to, &planets[i].declination);
        planets[i].magnitude = lights[i][0] + 5.0 * log10(sun * distance) + angle * (lights[i][1] + angle * (lights[i][2] + angle * lights[i][3]));
    }
    for (k = 0; k < 3; k++)
        to_sun[k] = -eye[k];
    return on_star_map(to_sun, &unused);
}
