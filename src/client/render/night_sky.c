/* The sky from the evening to the morning.
 *
 * The game has one sky: a shader that shows the air in the light of the sun. With a sun under the ground it is black, and the ambient light is below
 * zero. This file keeps the day as it is and adds the rest.
 *
 * The moon goes on the same way as the sun, behind it by its phase. So a half moon is in the sky in the afternoon, and a full moon comes up when the sun
 * goes down. The sun lights the faces of the moon, and the form of the moon comes from that.
 *
 * The stars are the real ones (star_table.c). The sun of the game goes straight over the map, so this is the sky of a place at the equator. A mod can
 * give another place and another date (sky_records.h), and then the sun, the moon and the stars go their real way for it. The day of the year
 * says which half of the stars is in the sky at night: Orion in January, the middle of the Milky Way in July. The planets are at their place of today.
 *
 * The list goes from the strongest to the weakest star, and the frame draws the first part of it. The light of the lamps near the camera, the moon and the twilight make this part smaller. So a city shows some hundred stars, and the desert shows
 * all of them with the Milky Way. */
#include "render/night_sky.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "client.h"
#include "gl_slots.h"
#include "render/map_lights.h"
#include "render/models_draw.h"
#include "render/moon_table.h"
#include "render/planets.h"
#include "render/star_table.h"
#include "sky_mods.h"
#include "setup/ab_switch.h"
#include "setup/world_lock.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "system_libs.h"
#include "vectors.h"

void *__stdcall wglGetProcAddress(const char *name);

enum { ONE = 1, ZERO = 0, SRC_ALPHA = 0x302, CONSTANT_COLOR = 0x8001, LEQUAL = 0x203, BLEND = 0xbe2, CULL_FACE = 0xb44, TEXTURE_2D = 0xde1, LIGHT0 = 0x4000, LIGHT1 = 0x4001, LIGHT2 = 0x4002,
       LIGHT_AMBIENT = 0x1200, LIGHT_DIFFUSE = 0x1201, LIGHT_SPECULAR = 0x1202, LIGHT_POSITION = 0x1203, ARRAY_POSITION = 0x8074, ARRAY_COLOR = 0x8076, ARRAY_BUFFER = 0x8892, STATIC_DRAW = 0x88e4, UNSIGNED_BYTE = 0x1401, FLOAT = 0x1406,
       POINTS = 0, LINES = 1, QUADS = 7, MODELVIEW = 0x1700 };

#define PI 3.14159265358979
#define DEGREE (PI / 180.0)
#define FAR_PART 0.92f     /* the stars and the moon are here, as a part of the distance to the far plane. All the land is nearer */
#define DISC 0.015625f     /* the radius of the sun of the game over its distance. The moon has the same size, as in the real sky */
#define SUN_DOWN (-0.02f)  /* below this height the light of the world comes from the moon */
#define MOON_MONTH 29.530588853
#define MOON_NEW 947182440.0 /* a new moon, 2000-01-06 18:14 UTC */
#define MOON_SIDE 0.14     /* how far the way of the moon is from the one of the sun, so that they do not meet at each new moon */
#define EARTH_TILT (23.43928 * DEGREE)
#define TEST_YEAR 1798761600.0 /* 2027-01-01 */
#define YEAR 31557600.0    /* seconds */
#define WEAK_STARS 6000    /* stars that are not in the table */
#define WEAK_FROM 3.3      /* from this magnitude a star has one pixel */
#define TABLE_FAINTEST 6.5f
#define METEOR_TICKS 42    /* how long a shooting star shows */
#define METEOR_CHANCE 11000 /* one in this number of ticks, about 3 minutes. Most of them are not in the view */
#define METEOR_WAY 0.38f   /* radians */
#define METEOR_TAIL 0.13f
#define FAINTEST 7.0f      /* the magnitude of the last star */
#define STAR_FADE 2.5f     /* a star goes from no light to its full light over so many magnitudes of a sky that gets darker */
#define STAR_FIRST 0.25f   /* the part of its light that a star has when the eye sees it for the first time */
#define STAR_STEPS 24      /* the steps of light in that range */
#define BAND_LONG 192      /* the parts of the Milky Way around the sky and across */
#define BAND_WIDE 32
#define BAND_HALF 0.42     /* radians */
#define DOME_AROUND 24
#define DOME_HIGH 7
/* The light of a town on the sky, from the measures of R. Berry in 12 towns (Journal of the RASC 70, 1976). Over the middle of a town it grows with the
 * square root of the people: 22.7 times the root, and the dark sky has 205, in the same unit. A street lamp is there for about 10 people. */
#define LAMP_LIGHT 180.0f        /* brightness x range x range of a lamp for each of the people */
#define TOWN_LIGHT (22.7f / 205.0f)
#define POLLUTION_MOST 60.0f
#define TOWN_FAR 4.0f            /* the cities of the game are small, so a distance on the map counts as so many times more */
#define GLOW_TIME 30       /* frames between two looks at the lamps */

double cl_moon_phase_test = -1.0, cl_year_test = -1.0;
int cl_meteor_test;

typedef void(__stdcall *BlendColorFn)(float red, float green, float blue, float alpha);

typedef struct SkyPoint {
    vec3 pos;
    uint8_t color[4];
} SkyPoint;

/* A color for a height of the sun. The values between two rows are a mix. */
typedef struct SkyKey {
    float height; /* degrees over the horizon */
    float near_sun[3], far_from_sun[3], top[3]; /* the color of the twilight at the horizon and straight up */
    float ambient[3];
} SkyKey;

static const SkyKey keys[] = {
    {18.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}},
    {9.0f, {0.22f, 0.12f, 0.04f}, {0.05f, 0.05f, 0.07f}, {0.03f, 0.05f, 0.10f}, {0.30f, 0.27f, 0.30f}},
    {3.0f, {0.52f, 0.25f, 0.08f}, {0.13f, 0.10f, 0.13f}, {0.05f, 0.08f, 0.17f}, {0.50f, 0.43f, 0.50f}},
    {0.0f, {0.62f, 0.27f, 0.08f}, {0.16f, 0.11f, 0.17f}, {0.05f, 0.08f, 0.19f}, {0.50f, 0.43f, 0.56f}},
    {-4.0f, {0.52f, 0.19f, 0.07f}, {0.08f, 0.07f, 0.15f}, {0.025f, 0.045f, 0.13f}, {0.30f, 0.28f, 0.44f}},
    {-8.0f, {0.26f, 0.10f, 0.07f}, {0.03f, 0.035f, 0.09f}, {0.01f, 0.02f, 0.065f}, {0.13f, 0.14f, 0.26f}},
    {-13.0f, {0.06f, 0.035f, 0.05f}, {0.008f, 0.01f, 0.03f}, {0.003f, 0.006f, 0.02f}, {0.04f, 0.05f, 0.10f}},
    {-18.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}},
};

/* The size of a star in pixels up to a magnitude. */
static const struct {
    float magnitude, size;
} star_sizes[] = {{0.3f, 5.0f}, {1.4f, 4.0f}, {2.1f, 3.0f}, {(float)WEAK_FROM, 2.0f}, {FAINTEST, 1.0f}};

static const float night_ambient[3] = {0.050f, 0.060f, 0.105f}, moon_ambient[3] = {0.050f, 0.070f, 0.120f}, moon_diffuse[3] = {0.130f, 0.170f, 0.270f};
static const float night_air[3] = {0.014f, 0.024f, 0.055f}, moon_air[3] = {0.030f, 0.050f, 0.100f};
/* The light of the day that the landscape shader of the game stands for. */
static const float day_ambient[3] = {1.35f, 1.24f, 0.97f}, day_diffuse[3] = {1.06f, 1.04f, 0.98f};

static vec3 sun = {0.0f, 1.0f, 0.0f}, moon, turn[3]; /* turn: the axes of the star map in the world */
static SkyKey now;              /* the colors for the sun of this frame */
static float sun_color[3], air[3], land[3];
static float moon_light;        /* 0 to 1: how much it hides the stars */
static float glow, glow_around[DOME_AROUND], glow_color[3]; /* the light of the lamps on the sky: 1 is as much as the dark sky has */
static unsigned buffer;
static Planet planets[PLANET_COUNT];
static BlendColorFn blend_color;
static struct {
    vec3 from, way; /* directions */
    int age;        /* ticks, 0 for no shooting star */
    float light;
} meteor;

static float smooth(float from, float to, float at)
{
    float t = (at - from) / (to - from);

    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}

/* ---- the sun, the moon and the light of the world ---- */

/* The time that the sky shows. The record of a mod can have another date (sky_records.h). */
static double shown_time(void)
{
    return cl_year_test >= 0.0 ? TEST_YEAR + cl_year_test * YEAR : sky_time(sky_rules(), (double)time(NULL));
}

static double moon_phase(void)
{
    const double age = (sky_time(sky_rules(), (double)time(NULL)) - MOON_NEW) / (86400.0 * MOON_MONTH);

    if (cl_moon_phase_test >= 0.0)
        return cl_moon_phase_test;
    return sky_rules()->moon_phase >= 0.0f ? sky_rules()->moon_phase : age - floor(age);
}

/* The place of the sun on the star map, as an angle. It goes one time around in a year. This also finds the planets. */
static double sun_on_map(void)
{
    static double last = -1.0e30, place;
    const double now_time = shown_time();

    if (fabs(now_time - last) >= 60.0) {
        last = now_time;
        place = planets_find(now_time, planets) * DEGREE;
    }
    return place;
}

static void find_colors(float height)
{
    const int count = (int)(sizeof keys / sizeof keys[0]);
    const float *from, *to;
    float *out = &now.height;
    float part;
    size_t i;
    int k = 0;

    if (height >= keys[0].height || height <= keys[count - 1].height) {
        now = keys[0];
        return;
    }
    while (height < keys[k + 1].height)
        k++;
    part = (keys[k].height - height) / (keys[k].height - keys[k + 1].height);
    from = &keys[k].height;
    to = &keys[k + 1].height;
    for (i = 0; i < sizeof now / sizeof(float); i++)
        out[i] = from[i] + (to[i] - from[i]) * part;
}

/* The axes of the sky in the world: the east, the place where the equator of the sky is highest, and the north pole of the sky. */
static vec3 sky_east, sky_middle, sky_pole;

static void find_axes(double heading)
{
    const double latitude = sky_rules()->latitude * DEGREE, c = cos(latitude), s = sin(latitude);

    heading += sky_rules()->north_offset * DEGREE;
    sky_east = (vec3){(float)cos(heading), 0.0f, (float)sin(heading)};
    sky_middle = (vec3){(float)(-s * sin(heading)), (float)c, (float)(s * cos(heading))};
    sky_pole = (vec3){(float)(c * sin(heading)), (float)s, (float)(-c * cos(heading))};
}

/* A direction in the sky. "hour" is 0 when it is highest, and it grows to the west. "up" is the angle from the equator of the sky to the north. */
static vec3 on_sky(double hour, double up)
{
    vec3 out;

    scalevector(&out, &sky_middle, (float)(cos(up) * cos(hour)));
    scaleaddvectors(&out, &out, &sky_east, (float)(-cos(up) * sin(hour)));
    scaleaddvectors(&out, &out, &sky_pole, (float)sin(up));
    normalizevector(&out, &out);
    return out;
}

/* The shader of the glass reads the sky from values of the lights that no shader of the game uses. Light 1 and light 2 are never on. */
static void share_colors(void)
{
    const float part[4] = {fminf(air[0], 1.0f), fminf(air[1], 1.0f), fminf(air[2], 1.0f), 1.0f}, top[4] = {now.top[0], now.top[1], now.top[2], 1.0f};
    const float near_sun[4] = {now.near_sun[0], now.near_sun[1], now.near_sun[2], 1.0f}, far_from_sun[4] = {now.far_from_sun[0], now.far_from_sun[1], now.far_from_sun[2], 1.0f};
    const float to_sun[4] = {sun.x, sun.y, sun.z, 1.0f};

    glLightfv(LIGHT0, LIGHT_SPECULAR, part);
    glLightfv(LIGHT1, LIGHT_AMBIENT, top);
    glLightfv(LIGHT1, LIGHT_DIFFUSE, far_from_sun);
    glLightfv(LIGHT1, LIGHT_SPECULAR, near_sun);
    glLightfv(LIGHT2, LIGHT_AMBIENT, to_sun);
}

/* The same colors as in dome_color, without the lamps. */
static const char glass_source[] =
    "vec3 sky_of_hour(vec3 air,vec3 way)\n"
    "  {\n"
    "  vec2 flat_sun=gl_LightSource[2].ambient.xz;\n"
    "  float low=exp(-max(way.y,0.0)/0.24);\n"
    "  float side=pow(0.5+0.5*dot(way.xz,flat_sun)/max(length(way.xz)*length(flat_sun),0.001),2.2);\n"
    "  return air*gl_LightSource[0].specular.rgb+gl_LightSource[1].ambient.rgb*(1.0-low*0.6)+mix(gl_LightSource[1].diffuse.rgb,gl_LightSource[1].specular.rgb,side)*low;\n"
    "  }\n";

char *night_sky_source(char *source)
{
    static const struct {
        const char *call, *line;
    } glasses[] = {
        {"atmosphericscattering2(color,position,reflectvec,lightnormal);", "\n  color.rgb=sky_of_hour(color.rgb,reflectvec);"},
        {"atmosphericscattering2(color2,position,reflectvec,lightnormal);", "\n    color2.rgb=sky_of_hour(color2.rgb,reflectvec);"},
    };
    size_t i;

    for (i = 0; source != NULL && i < sizeof glasses / sizeof glasses[0]; i++) {
        const char *place = strstr(source, glasses[i].call);
        char *out;
        int length;

        if (place == NULL || strncmp(source, "#version", 8) == 0)
            continue;
        length = (int)(place - source) + (int)strlen(glasses[i].call);
        out = os_malloc(strlen(source) + sizeof glass_source + strlen(glasses[i].line));
        if (out == NULL)
            return source;
        sprintf(out, "%s%.*s%s%s", glass_source, length, source, glasses[i].line, source + length);
        os_free(source);
        return out;
    }
    return source;
}

/* 1 when the sun does not go the way of the game. */
static int is_moved(void)
{
    return sky_rules()->has_place || sky_rules()->north_offset != 0.0f;
}

void night_sky_sun_light(double tilt, double heading, float light[4])
{
    double longitude, up;

    if (!is_moved())
        return;
    sky_sun_place(shown_time(), &longitude, &up);
    find_axes(heading);
    *(vec3 *)light = on_sky(tilt, sky_rules()->has_place ? up * DEGREE : 0.0);
}

void night_sky_setup(double tilt, double heading)
{
    const SkyRecord *sky = sky_rules();
    const double phase = moon_phase(), place = sun_on_map(), stars_hour = tilt + place;
    double longitude, sun_up = 0.0, moon_hour = tilt - phase * 2.0 * PI, moon_up = 0.0;
    const float lit = (float)(0.5 - 0.5 * cos(phase * 2.0 * PI));
    float night, full, moon_world;
    int i;

    if (sky->has_place) {
        sky_sun_place(shown_time(), &longitude, &sun_up);
        /* The moon goes the way of the sun through the stars, ahead of it by its phase. */
        longitude = longitude * DEGREE + phase * 2.0 * PI;
        moon_hour = stars_hour - atan2(cos(EARTH_TILT) * sin(longitude), cos(longitude));
        moon_up = asin(sin(EARTH_TILT) * sin(longitude));
    }
    find_axes(heading);
    sun = on_sky(tilt, sun_up * DEGREE);
    moon = on_sky(moon_hour, moon_up - atan(MOON_SIDE));
    turn[0] = on_sky(stars_hour, 0.0);
    turn[1] = on_sky(stars_hour - PI * 0.5, 0.0);
    turn[2] = sky_pole;
    find_colors((float)(asin(sun.y) / DEGREE));
    night = smooth(0.0f, -0.22f, sun.y);
    moon_light = powf(lit, 1.6f) * smooth(-0.02f, 0.25f, moon.y);
    moon_world = moon_light * sky->moon_brightness;
    moon_light = fminf(moon_light, moon_world); /* a moon with no light hides no stars */
    full = smooth(-0.02f, 0.04f, sun.y);
    memcpy(sun_color, cl_data_light_diffuse, sizeof sun_color);
    for (i = 0; i < 3; i++) {
        cl_data_light_ambient[i] = fmaxf(cl_data_light_ambient[i], 0.0f) * smooth(-0.02f, 0.02f, sun.y) + now.ambient[i] + night * (night_ambient[i] * sky->night_brightness + moon_ambient[i] * moon_world);
        cl_data_light_diffuse[i] = sun.y > SUN_DOWN ? cl_data_light_diffuse[i] * full : moon_diffuse[i] * moon_world * smooth(-0.03f, -0.2f, sun.y);
        air[i] = sun.y > SUN_DOWN ? full : smooth(-0.02f, -0.22f, sun.y) * (night_air[i] * sky->night_brightness + moon_air[i] * moon_world);
        land[i] = 0.35f * cl_data_light_ambient[i] / day_ambient[i] + 0.65f * cl_data_light_diffuse[i] / day_diffuse[i];
        land[i] = fminf(land[i] + (1.0f - land[i]) * smooth(0.3f, 0.5f, sun.y), 1.0f);
    }
    if (sun.y <= SUN_DOWN) {
        const vec3 up = {0.0f, 1.0f, 0.0f};

        *(vec3 *)cl_data_light_position = moon.y > 0.0f ? moon : up;
    }
    glLightfv(LIGHT0, LIGHT_POSITION, cl_data_light_position);
    share_colors();
}

const vec3 *night_sky_sun(void)
{
    return &sun;
}

/* ---- how the colors go on the picture ---- */

/* Multiply what comes next with a color. An old card with no such blend keeps the picture of the game. */
static int set_part(const float color[3])
{
    static int is_known;

    if (!is_known) {
        is_known = 1;
        blend_color = (BlendColorFn)wglGetProcAddress("glBlendColor");
    }
    if (blend_color == NULL)
        return 0;
    blend_color(color[0], color[1], color[2], 1.0f);
    return 1;
}

void night_sky_air_blend(void)
{
    if (air[0] < 1.0f && set_part(air))
        glBlendFunc(CONSTANT_COLOR, SRC_ALPHA);
}

void night_sky_land_begin(void)
{
    if (sun.y < 0.5f && set_part(land)) {
        glEnable(BLEND);
        glBlendFunc(CONSTANT_COLOR, ZERO);
    }
}

void night_sky_land_end(void)
{
    glDisable(BLEND);
}

/* ---- the stars and the Milky Way ---- */

static uint32_t seed = 20270101u;

static double chance(void)
{
    seed = seed * 1664525u + 1013904223u;
    return (double)(seed >> 8) / 16777216.0;
}

/* The same number for the same place, smooth between the places of a grid. The grid starts again after "around" places. */
static double noise(double x, double y, int around)
{
    const int ix = (int)floor(x), iy = (int)floor(y);
    double corner[2][2], fx = x - ix, fy = y - iy;
    int i, k;

    for (i = 0; i < 2; i++)
        for (k = 0; k < 2; k++) {
            uint32_t n = (uint32_t)((ix + i) % around) * 374761393u + (uint32_t)(iy + k + 100) * 668265263u;

            n = (n ^ (n >> 13)) * 1274126177u;
            corner[i][k] = (double)((n ^ (n >> 16)) & 0xffffu) / 65535.0;
        }
    fx = fx * fx * (3.0 - 2.0 * fx);
    fy = fy * fy * (3.0 - 2.0 * fy);
    return (corner[0][0] * (1.0 - fx) + corner[1][0] * fx) * (1.0 - fy) + (corner[0][1] * (1.0 - fx) + corner[1][1] * fx) * fy;
}

/* A direction on the star map, from a place along the Milky Way and across it. Place 0 is its middle, in Sagittarius. */
static vec3 on_band(double along, double across)
{
    static const vec3 pole = {-0.86767f, -0.19806f, 0.45598f};
    vec3 middle = {-0.05488f, -0.87344f, -0.48384f}, side, out;

    scaleaddvectors(&middle, &middle, &pole, -dotproduct(&middle, &pole));
    normalizevector(&middle, &middle);
    crossproduct(&side, &middle, &pole);
    scalevector(&out, &middle, (float)(cos(along) * cos(across)));
    scaleaddvectors(&out, &out, &side, (float)(sin(along) * cos(across)));
    scaleaddvectors(&out, &out, &pole, (float)sin(across));
    normalizevector(&out, &out);
    return out;
}

static double bell(double x, double width)
{
    return exp(-(x * x) / (width * width));
}

static uint8_t byte_of(double value)
{
    return (uint8_t)(value <= 0.0 ? 0 : value >= 1.0 ? 255 : value * 255.0);
}

static void set_color(SkyPoint *p, double red, double green, double blue)
{
    p->color[0] = byte_of(red);
    p->color[1] = byte_of(green);
    p->color[2] = byte_of(blue);
    p->color[3] = 255;
}

/* The color of a star from its color index (B-V): -0.3 is blue, 0.6 is the sun, 1.8 is red. The colors are stronger than for the eye, as on a photo. */
static void set_star(SkyPoint *p, double light, double index)
{
    const double warm = index < 0.35 ? 0.0 : index > 1.8 ? 1.0 : (index - 0.35) / 1.45, cold = index > 0.35 ? 0.0 : index < -0.25 ? 1.0 : (0.35 - index) / 0.6;

    set_color(p, light * (1.0 - 0.42 * cold), light * (1.0 - 0.18 * cold - 0.45 * warm), light * (1.0 - 0.72 * warm));
}

/* The number of stars up to a magnitude. */
static int stars_up_to(float magnitude)
{
    int from = 0, to = star_count;

    if (magnitude >= TABLE_FAINTEST)
        return star_count + (int)(WEAK_STARS * fminf((magnitude - TABLE_FAINTEST) / (FAINTEST - TABLE_FAINTEST), 1.0f));
    while (from < to) {
        const int middle = (from + to) / 2;

        if ((float)stars[middle].magnitude <= magnitude * 100.0f)
            from = middle + 1;
        else
            to = middle;
    }
    return from;
}

/* A direction from the degrees of a star map: x is the place of the sun at the start of spring, z is the north pole. */
static vec3 on_map(double right_ascension, double declination)
{
    const double ra = right_ascension * DEGREE, dec = declination * DEGREE;

    return (vec3){(float)(cos(dec) * cos(ra)), (float)(cos(dec) * sin(ra)), (float)sin(dec)};
}

/* The size of a strong star grows. The light of a star with one pixel gets weaker. */
static void make_star(SkyPoint *p, const Star *star)
{
    const double magnitude = star->magnitude / 100.0;

    p->pos = on_map(star->right_ascension * 360.0 / 65536.0, star->declination * 90.0 / 32767.0);
    set_star(p, magnitude < WEAK_FROM ? 1.0 - 0.07 * fmax(magnitude, 0.0) : pow(0.80, magnitude - WEAK_FROM), star->color / 100.0);
}

/* A star that the eye almost does not see. These are not in the table, and most of them are in the Milky Way. */
static void make_weak_star(SkyPoint *p)
{
    p->pos = on_band((chance() + chance() + chance() - 1.5) * 2.0 * PI / 1.5, (chance() + chance() + chance() - 1.5) * 0.32);
    set_star(p, 0.28 + 0.14 * chance(), -0.1 + 1.2 * chance());
}

static void make_band_point(SkyPoint *p, int x, int y)
{
    const double along = (double)x * 2.0 * PI / BAND_LONG, across = ((double)y / BAND_WIDE * 2.0 - 1.0) * BAND_HALF, core = bell(x > BAND_LONG / 2 ? x - BAND_LONG : x, BAND_LONG / 7.5);
    const double round = (double)x / BAND_LONG, wide = (double)y / BAND_WIDE;
    const double cloud = 0.45 + 0.6 * noise(round * 40, wide * 7.0, 40) + 0.3 * noise(round * 96, wide * 16.0 + 30.0, 96);
    const double from_coalsack = along - 303.0 * DEGREE;
    /* The dark clouds along the middle line. They are strongest from the middle of the Milky Way to the Swan, and the Coalsack is beside the Southern Cross. */
    const double lane = bell(across - 0.03 * sin(along * 3.0) - 0.03 * (noise(round * 50, 60.0, 50) - 0.5), 0.05) * (0.35 + 0.45 * core + 0.3 * bell(along - 0.7, 0.6)) * (0.3 + noise(round * 44, 50.0 + wide * 6.0, 44));
    const double dark = fmin(fmax(lane, 0.8 * exp(-(from_coalsack * from_coalsack + (across + 0.01) * (across + 0.01)) / 0.0045)), 0.95);
    double light = bell(across, 0.14 + 0.06 * core) * cloud * (0.22 + 0.27 * core) * (1.0 - dark);

    if (y == 0 || y == BAND_WIDE)
        light = 0.0;
    p->pos = on_band(along, across);
    set_color(p, light * (0.90 + 0.15 * core), light * 0.92, light * (1.10 - 0.2 * core));
}

/* One buffer: first the stars, then the squares of the Milky Way. */
static void make_buffer(void)
{
    const int count = star_count + WEAK_STARS + BAND_LONG * BAND_WIDE * 4;
    SkyPoint *points = os_malloc((size_t)count * sizeof *points), *p = points;
    int i, x, y;

    if (points == NULL)
        return;
    for (i = 0; i < star_count; i++)
        make_star(p++, &stars[i]);
    for (i = 0; i < WEAK_STARS; i++)
        make_weak_star(p++);
    for (x = 0; x < BAND_LONG; x++)
        for (y = 0; y < BAND_WIDE; y++) {
            make_band_point(p++, x, y);
            make_band_point(p++, (x + 1) % BAND_LONG, y);
            make_band_point(p++, (x + 1) % BAND_LONG, y + 1);
            make_band_point(p++, x, y + 1);
        }
    cl_glGenBuffersARB(1, &buffer);
    cl_glBindBufferARB(ARRAY_BUFFER, buffer);
    cl_glBufferDataARB(ARRAY_BUFFER, count * (int)sizeof *points, points, STATIC_DRAW);
    os_free(points);
}

/* The light of the lamps that are near the camera, in each direction. */
/* The part of the light of a town that is still on the sky at a distance (m): the formula of Berry, 1 in the town. */
static float town_part(float distance)
{
    const float far_away = distance * TOWN_FAR * 0.001f, square = far_away * far_away + 2.4f * 2.4f, root = sqrtf(square);

    return (2.59f / square + 0.08f / root) * expf(-0.026f * root) / 0.4538f;
}

/* The light on the sky from the lamps with this power. A mod can set it with light_pollution: 0.5 is a town of 5000 people, and 1 a city of 300000. */
static float town_light(float power)
{
    const float fixed = sky_rules()->light_pollution;

    return fixed >= 0.0f ? POLLUTION_MOST * fixed * fixed * fixed : TOWN_LIGHT * sqrtf(power / LAMP_LIGHT);
}

static void look_at_lamps(void)
{
    static const float sodium[3] = {1.0f, 0.72f, 0.35f};
    static int wait;
    static float wanted, wanted_around[DOME_AROUND], wanted_color[3];
    const vec3 *eye = &cl_data_audio_camera.pos;
    const int is_first = glow_color[0] == 0.0f;
    float total = 0.0f, near_light = 0.0f, color[3] = {0.0f, 0.0f, 0.0f}, around[DOME_AROUND] = {0.0f};
    int c, i, k;

    if (wait-- <= 0) {
        wait = GLOW_TIME;
        world_lock_enter(WORLD_LOCK_FX);
        for (c = 0; c < map_light_cell_count; c++) {
            const MapLightCell *cell = &map_light_cells[c];
            const float dx = cell->middle.x - eye->x, dz = cell->middle.z - eye->z, distance = sqrtf(dx * dx + dz * dz), part = town_part(distance);
            float power = 0.0f;

            for (i = cell->first; i < cell->first + cell->count; i++) {
                const LightRecord *record = map_lights[i].record;

                if (record->inside_only || !map_light_is_on(&map_lights[i]))
                    continue;
                power += record->light.brightness * record->light.range * record->light.range;
                for (k = 0; k < 3; k++)
                    color[k] += record->light.brightness * record->light.range * record->light.range * record->light.color[k];
            }
            if (power <= 0.0f)
                continue;
            total += power;
            near_light += power * part * part; /* the root comes after the sum */
            for (k = 0; k < DOME_AROUND; k++) {
                const float angle = (float)(k * 2.0 * PI / DOME_AROUND), along = distance > 1.0f ? (dx * cosf(angle) + dz * sinf(angle)) / distance : 1.0f;
                const float all = 1.0f / (1.0f + distance * distance / (400.0f * 400.0f)); /* inside the city the glow is all around */

                around[k] += power * part * (all + (1.0f - all) * powf(fmaxf(along, 0.0f), 4.0f));
            }
        }
        world_lock_leave(WORLD_LOCK_FX);
        wanted = town_light(near_light);
        for (k = 0; k < DOME_AROUND; k++)
            wanted_around[k] = town_light(around[k]);
        for (k = 0; k < 3; k++)
            wanted_color[k] = total > 0.0f ? color[k] / total : sodium[k];
    }
    for (k = 0; k < DOME_AROUND; k++)
        glow_around[k] += (wanted_around[k] - glow_around[k]) * (is_first ? 1.0f : 0.02f);
    for (k = 0; k < 3; k++)
        glow_color[k] += (wanted_color[k] - glow_color[k]) * (is_first ? 1.0f : 0.02f);
    glow += (wanted - glow) * (is_first ? 1.0f : 0.02f);
}

/* The weakest star that the eye sees in the twilight, as a magnitude. R. Belokrylov and others (Bulgarian Astronomical Journal 16, 2011) measured when each
 * star shows: Vega comes with the sun 2.5 degrees under the horizon. The line gets flatter at 7.7 degrees. The last stars come at 18 degrees. */
static float twilight_limit(void)
{
    const float under = -(float)(asin(sun.y) / DEGREE), turn_point = -2.01f + 0.81f * 7.7f;

    if (under < 7.7f)
        return -2.01f + 0.81f * under;
    return fminf(turn_point + (FAINTEST - turn_point) * (under - 7.7f) / (18.0f - 7.7f), FAINTEST);
}

/* A star is a little weaker on the brighter sky of the twilight. */
static float star_strength(float seen)
{
    return 0.55f + 0.45f * smooth(0.0f, FAINTEST, seen);
}

/* Add points of the buffer to the picture. A color of a blend is at most 1, so a stronger light goes on the picture more than one time. */
static void add_points(int mode, int first, int count, float light)
{
    for (; light > 0.004f; light -= 1.0f) {
        const float one = fminf(light, 1.0f), part[3] = {one, one, one};

        if (!set_part(part))
            return;
        glDrawArrays(mode, first, count);
    }
}

static void draw_stars(float distance)
{
    const float seen = twilight_limit();
    /* The weakest star that the eye sees in a sky with more light (the formula of B. Schaefer, 0.824 is the darkest sky). */
    const float town = 5.0f * log10f((1.0f + 0.824f * sqrtf(1.0f + glow)) / 1.824f);
    const float lost = FAINTEST - seen + town + 0.7f * moon_light;
    /* The magnitude of a star with no light yet. A star that the eye sees just now has a part of its light, and in the darkest sky each star of the
     * table has all of it. */
    const float limit = FAINTEST - lost + STAR_FADE * fmaxf(1.0f - lost / 1.5f, STAR_FIRST);
    const int count = stars_up_to(limit);
    const float band = smooth(5.0f, FAINTEST, seen) * powf(1.0f + glow, -0.7f) * (1.0f - 0.75f * moon_light);
    const float most = sky_rules()->star_brightness, star = star_strength(seen) * most;
    const float matrix[16] = {turn[0].x * distance, turn[0].y * distance, turn[0].z * distance, 0.0f, turn[1].x * distance, turn[1].y * distance, turn[1].z * distance, 0.0f,
                              turn[2].x * distance, turn[2].y * distance, turn[2].z * distance, 0.0f, cl_data_audio_camera.pos.x, cl_data_audio_camera.pos.y,
                              cl_data_audio_camera.pos.z, 1.0f};
    /* A star keeps its size on a screen with more points. */
    const float point = fmaxf(1.0f, floorf((float)cl_data_render_height / 720.0f + 0.5f));
    int first = 0, step = STAR_STEPS;
    size_t i = 0;

    if (count <= 0 || most <= 0.0f)
        return;
    if (buffer == 0)
        make_buffer();
    if (buffer == 0)
        return;
    cl_glBindBufferARB(ARRAY_BUFFER, buffer);
    glEnableClientState(ARRAY_POSITION);
    glEnableClientState(ARRAY_COLOR);
    glVertexPointer(3, FLOAT, sizeof(SkyPoint), NULL);
    glColorPointer(4, UNSIGNED_BYTE, sizeof(SkyPoint), (const void *)sizeof(vec3));
    glPushMatrix();
    glMultMatrixf(matrix);
    glBlendFunc(CONSTANT_COLOR, ONE);
    if (band > 0.01f)
        add_points(QUADS, star_count + WEAK_STARS, BAND_LONG * BAND_WIDE * 4, band * most);
    /* The table goes from the strongest star to the weakest, so the stars with one size and one step of light are one range of it. */
    while (first < count && i < sizeof star_sizes / sizeof star_sizes[0] && step > 0) {
        const int size_end = stars_up_to(star_sizes[i].magnitude), step_end = stars_up_to(limit - STAR_FADE * (float)step / STAR_STEPS);
        const int end = size_end < step_end ? size_end : step_end;

        if (end > first) {
            glPointSize(point * star_sizes[i].size);
            add_points(POINTS, first, end - first, star * (float)step / STAR_STEPS);
            first = end;
        }
        if (size_end <= step_end)
            i++;
        else
            step--;
    }
    glPointSize(1.0f);
    glPopMatrix();
    glDisableClientState(ARRAY_COLOR);
    glDisableClientState(ARRAY_POSITION);
    cl_glBindBufferARB(ARRAY_BUFFER, 0);
}

/* ---- the planets ---- */

/* A planet is a strong star that goes slowly over the star map. It is drawn after the air, so Venus stays bright near the horizon. */
static void draw_planets(float distance)
{
    static const float colors[PLANET_COUNT][3] = {{0.90f, 0.85f, 0.78f}, {1.0f, 0.98f, 0.90f}, {1.0f, 0.52f, 0.30f}, {1.0f, 0.93f, 0.80f}, {0.98f, 0.88f, 0.62f}};
    const float seen = twilight_limit(), point = fmaxf(1.0f, floorf((float)cl_data_render_height / 720.0f + 0.5f));
    int i;

    glBlendFunc(ONE, ONE);
    for (i = 0; i < PLANET_COUNT; i++) {
        const float magnitude = (float)planets[i].magnitude;
        const float light = sky_rules()->star_brightness * star_strength(seen) * smooth(seen + STAR_FADE * STAR_FIRST, seen - STAR_FADE * (1.0f - STAR_FIRST), magnitude) * (1.0f - 0.10f * fmaxf(magnitude, 0.0f));
        const vec3 map = on_map(planets[i].right_ascension, planets[i].declination);
        vec3 place;

        if (light < 0.05f)
            continue;
        scalevector(&place, &turn[0], map.x);
        scaleaddvectors(&place, &place, &turn[1], map.y);
        scaleaddvectors(&place, &place, &turn[2], map.z);
        if (dotproduct(&place, &moon) > cosf(DISC)) /* behind the moon */
            continue;
        scaleaddvectors(&place, &cl_data_audio_camera.pos, &place, distance);
        glPointSize(point * (magnitude < -3.0f ? 7.0f : magnitude < -1.0f ? 6.0f : 5.0f));
        glBegin(POINTS);
        glColor3f(colors[i][0] * light, colors[i][1] * light, colors[i][2] * light);
        glVertex3fv(&place.x);
        glEnd();
    }
    glPointSize(1.0f);
}

/* ---- a shooting star ---- */

void night_sky_tick(void)
{
    const int is_test = cl_meteor_test;
    vec3 out;
    double y, angle;

    if (meteor.age > 0) {
        meteor.age = meteor.age < METEOR_TICKS ? meteor.age + 1 : 0;
        return;
    }
    if (!is_test && (sun.y > -0.1f || chance() * METEOR_CHANCE >= 1.0))
        return;
    cl_meteor_test = 0;
    y = 0.25 + 0.65 * chance();
    angle = chance() * 2.0 * PI;
    out = (vec3){(float)(sqrt(1.0 - y * y) * cos(angle)), (float)y, (float)(sqrt(1.0 - y * y) * sin(angle))};
    if (is_test)
        scalevector(&out, &cl_data_audio_camera.rot[2], -1.0f);
    angle = chance() * 2.0 * PI;
    meteor.way = (vec3){(float)cos(angle), -0.5f, (float)sin(angle)};
    scaleaddvectors(&meteor.way, &meteor.way, &out, -dotproduct(&meteor.way, &out));
    normalizevector(&meteor.way, &meteor.way);
    meteor.from = out;
    meteor.light = (float)(0.55 + 0.45 * chance());
    meteor.age = 1;
}

static void meteor_point(float along, float light, float distance)
{
    vec3 point;

    scalevector(&point, &meteor.from, cosf(along) * distance);
    scaleaddvectors(&point, &point, &meteor.way, sinf(along) * distance);
    addvectors(&point, &point, &cl_data_audio_camera.pos);
    glColor3f(light * 0.85f, light * 0.95f, light);
    glVertex3fv(&point.x);
}

/* A line that is bright at its head and dark at its end. */
static void draw_meteor(float distance)
{
    const float part = (float)meteor.age / METEOR_TICKS, head = part * METEOR_WAY, light = meteor.light * smooth(0.0f, 0.2f, part) * smooth(1.0f, 0.6f, part) * smooth(0.0f, -0.15f, sun.y);

    if (meteor.age == 0)
        return;
    glBlendFunc(ONE, ONE);
    glLineWidth(fmaxf(2.0f, (float)cl_data_render_height / 400.0f));
    glBegin(LINES);
    meteor_point(head, light, distance);
    meteor_point(fmaxf(head - METEOR_TAIL * 0.3f, 0.0f), light * 0.45f, distance);
    meteor_point(fmaxf(head - METEOR_TAIL * 0.3f, 0.0f), light * 0.45f, distance);
    meteor_point(fmaxf(head - METEOR_TAIL, 0.0f), 0.0f, distance);
    glEnd();
    glLineWidth(1.0f);
}

/* ---- the moon ---- */

#define MOON_GLOW_AROUND 32

/* The part of the moon that the sun lights: 0 is the new moon, and 1 the full moon. */
static float moon_lit(void)
{
    return 0.5f - 0.5f * dotproduct(&moon, &sun);
}

/* The air around the moon in its light. It starts at the side that the sun lights, and it goes softly to nothing. A thin moon has it too. */
static void draw_moon_glow(const vec3 *center, const vec3 *right, const vec3 *up, const vec3 *light_way, float radius)
{
    static const float rings[] = {0.0f, 1.0f, 1.5f, 2.2f, 3.2f, 4.6f, 6.5f, 9.0f};
    enum { RINGS = sizeof rings / sizeof rings[0] };
    const float lit = moon_lit(), last = expf(-(rings[RINGS - 1] - 1.0f) / 2.2f), side = sqrtf(light_way->x * light_way->x + light_way->y * light_way->y);
    const float strength = (0.09f + 0.17f * lit) * fminf(sky_rules()->moon_brightness, 2.0f) * smooth(0.05f, -0.15f, sun.y) * smooth(-0.05f, 0.1f, moon.y);
    const float move = side > 0.01f ? (1.0f - lit) * 0.6f * radius / side : 0.0f;
    float light[RINGS];
    vec3 middle;
    int i, k, n;

    if (strength < 0.004f)
        return;
    for (i = 0; i < RINGS; i++)
        light[i] = strength * (fminf(expf(-(rings[i] - 1.0f) / 2.2f), 1.0f) - last) / (1.0f - last);
    scaleaddvectors(&middle, center, right, light_way->x * move);
    scaleaddvectors(&middle, &middle, up, light_way->y * move);
    glBlendFunc(ONE, ONE);
    glBegin(QUADS);
    for (i = 0; i + 1 < RINGS; i++)
        for (k = 0; k < MOON_GLOW_AROUND; k++)
            for (n = 0; n < 4; n++) {
                const int ring = i + (n == 1 || n == 2);
                const float angle = (float)((k + (n >= 2)) * 2.0 * PI / MOON_GLOW_AROUND);
                vec3 point;

                scaleaddvectors(&point, &middle, right, cosf(angle) * rings[ring] * radius);
                scaleaddvectors(&point, &point, up, sinf(angle) * rings[ring] * radius);
                glColor3f(light[ring] * 0.80f, light[ring] * 0.88f, light[ring]);
                glVertex3fv(&point.x);
            }
    glEnd();
}

/* A ball with flat faces. Each face has one color: the light of the sun on it, and the dark seas of the moon (moon_table.c). Its north pole points to
 * the north of the star map, so the moon turns on its way over the sky as the real one does. The dark side has the weak light that comes from the Earth. It
 * is strongest for a thin moon. The ball hides the stars behind it, also with its dark side.
 *
 * The air of the game makes a low moon gray. By day this is right. At night the sun side comes on the picture a second time after the air ("is_over_air"),
 * so the moon is the brightest thing in the sky. */
static void draw_moon(float distance, int is_over_air)
{
    enum { SIDE = MOON_AROUND / 2 };
    static vec3 corners[MOON_HIGH + 1][SIDE + 1]; /* in the axes right, up and to the eye */
    const float night = smooth(0.05f, -0.1f, sun.y), radius = distance * DISC;
    const float strength = is_over_air ? night * (0.30f + 0.25f * smooth(0.0f, 0.4f, moon.y)) : 1.0f - 0.5f * smooth(-0.1f, 0.2f, sun.y);
    const float earth = is_over_air ? 0.0f : (0.13f + 0.12f * (1.0f - moon_lit())) * smooth(0.1f, -0.1f, sun.y);
    vec3 to_eye, right, up, center, light_way;
    int x, y, i;

    if (moon.y < -0.05f || strength <= 0.0f)
        return;
    if (corners[0][0].y == 0.0f)
        for (y = 0; y <= MOON_HIGH; y++)
            for (x = 0; x <= SIDE; x++) {
                const double a = x * 2.0 * PI / MOON_AROUND, b = y * PI / MOON_HIGH;

                corners[y][x] = (vec3){(float)(sin(b) * cos(a)), (float)cos(b), (float)(sin(b) * sin(a))};
            }
    scalevector(&to_eye, &moon, -1.0f);
    crossproduct(&right, &to_eye, &turn[2]);
    normalizevector(&right, &right);
    crossproduct(&up, &right, &to_eye);
    scaleaddvectors(&center, &cl_data_audio_camera.pos, &moon, distance);
    light_way = (vec3){dotproduct(&right, &sun), dotproduct(&up, &sun), dotproduct(&to_eye, &sun)};
    if (!is_over_air)
        draw_moon_glow(&center, &right, &up, &light_way, radius);
    glBlendFunc(ONE, is_over_air ? ONE : ZERO);
    glBegin(QUADS);
    for (y = 0; y < MOON_HIGH; y++)
        for (x = 0; x < SIDE; x++) {
            const vec3 *corner[4] = {&corners[y][x], &corners[y][x + 1], &corners[y + 1][x + 1], &corners[y + 1][x]};
            float light = 0.0f;

            for (i = 0; i < 4; i++)
                light += dotproduct(corner[i], &light_way) * 0.25f;
            light = light < 0.0f ? 0.0f : fminf(light * 3.0f, 1.0f);
            {
                const float face = strength * (float)moon_faces[y][x] / 255.0f, dark = earth * (1.0f - light);

                glColor3f(face * (light + dark * 0.85f), face * (light * 0.97f + dark * 0.95f), face * (light * 0.90f + dark * 1.10f));
            }
            for (i = 0; i < 4; i++) {
                vec3 point;

                scaleaddvectors(&point, &center, &right, corner[i]->x * radius);
                scaleaddvectors(&point, &point, &up, corner[i]->y * radius);
                scaleaddvectors(&point, &point, &to_eye, corner[i]->z * radius);
                glVertex3fv(&point.x);
            }
        }
    glEnd();
}

void night_sky_draw_far(void)
{
    const float distance = cl_data_view_far * FAR_PART;

    if (ab_skip(AB_SKY))
        return;
    look_at_lamps();
    glDisable(TEXTURE_2D);
    glDisable(CULL_FACE);
    glEnable(BLEND);
    glDepthFunc(LEQUAL);
    glDepthMask(0);
    draw_stars(distance);
    draw_meteor(distance);
    draw_moon(distance * 0.99f, 0);
    glEnable(CULL_FACE);
}

/* ---- the twilight, the glow of a city and the sun ---- */

/* The color of a direction. "low" is 1 at the horizon and goes to 0 higher up. */
static void dome_color(int around, float high, float out[3])
{
    const float angle = (float)(around * 2.0 * PI / DOME_AROUND), low = expf(-high / 0.24f), lamp_low = expf(-high / 0.30f);
    const float flat = sqrtf(sun.x * sun.x + sun.z * sun.z), toward = flat > 0.001f ? (cosf(angle) * sun.x + sinf(angle) * sun.z) / flat : 0.0f;
    const float side = powf(0.5f + 0.5f * toward, 2.2f), all_lamps = glow_around[around % DOME_AROUND], lamps = all_lamps / (all_lamps + 6.0f) * lamp_low * smooth(0.0f, -0.2f, sun.y) * 0.20f;
    int i;

    for (i = 0; i < 3; i++)
        out[i] = now.top[i] * (1.0f - low * 0.6f) + (now.far_from_sun[i] + (now.near_sun[i] - now.far_from_sun[i]) * side) * low + glow_color[i] * lamps;
}

static void dome_point(int around, int ring, float distance)
{
    static const float heights[DOME_HIGH + 1] = {-0.06f, 0.0f, 0.08f, 0.18f, 0.34f, 0.6f, 1.0f, 1.5707f};
    const float angle = (float)(around * 2.0 * PI / DOME_AROUND), high = heights[ring];
    const vec3 *eye = &cl_data_audio_camera.pos;
    float color[3];

    dome_color(around, fmaxf(high, 0.0f), color);
    glColor3fv(color);
    glVertex3f(eye->x + cosf(angle) * cosf(high) * distance, eye->y + sinf(high) * distance, eye->z + sinf(angle) * cosf(high) * distance);
}

void night_sky_draw_near(void)
{
    const float distance = cl_data_view_far * FAR_PART;
    vec3 color, point;
    int x, y;

    if (ab_skip(AB_SKY))
        return;
    glDepthFunc(LEQUAL);
    glDepthMask(0);
    glDisable(CULL_FACE);
    if (sun.y < 0.31f) {
        glBegin(QUADS);
        for (y = 0; y < DOME_HIGH; y++)
            for (x = 0; x < DOME_AROUND; x++) {
                dome_point(x, y, distance);
                dome_point(x + 1, y, distance);
                dome_point(x + 1, y + 1, distance);
                dome_point(x, y + 1, distance);
            }
        glEnd();
    }
    draw_moon(distance * 0.98f, 1);
    draw_planets(distance * 0.97f);
    glEnable(CULL_FACE);
    if (sun.y > -0.03f) {
        scaleaddvectors(&point, &cl_data_audio_camera.pos, &sun, distance * 0.97f);
        normalizevector(&color, (const vec3 *)sun_color);
        glColor3fv(&color.x);
        rendersphere(&point, distance * 0.97f * DISC, 3);
    }
}
