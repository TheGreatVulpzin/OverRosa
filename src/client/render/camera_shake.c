/* The shake of the camera. See camera_shake.h.
 *
 * A move alone changes nothing on the screen for a thing that is far away, so the camera also turns. The way is smooth between random places: a new
 * random place in each frame looks like noise, and it depends on the number of frames in a second. */
#include "render/camera_shake.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "vectors.h"

#define SHAKES_MAX 8
#define STRENGTH_MAX 4.0f

/* The most of a shake with a strength of 1. */
#define MOVE_M 0.1f
#define TURN_RADIANS 0.035f
#define ROLL_RADIANS 0.03f

typedef struct Shake {
    double start, seconds; /* seconds of 0: the place is free */
    float strength, frequency;
} Shake;

static Shake shakes[SHAKES_MAX];

void camera_shake_clear(void)
{
    memset(shakes, 0, sizeof shakes);
}

/* The strength that is left. It goes away fast at first. */
static float strength_at(const Shake *shake, double now)
{
    const double part = shake->seconds > 0.0 ? 1.0 - (now - shake->start) / shake->seconds : 0.0;

    return part <= 0.0 || part > 1.0 ? 0.0f : shake->strength * (float)(part * part);
}

void camera_shake_start(double now, float strength, double seconds, float frequency)
{
    int i, weakest = 0;

    if (strength <= 0.0f || seconds <= 0.0)
        return;
    for (i = 1; i < SHAKES_MAX; i++)
        if (strength_at(&shakes[i], now) < strength_at(&shakes[weakest], now))
            weakest = i;
    if (strength_at(&shakes[weakest], now) >= strength)
        return;
    shakes[weakest] = (Shake){now, seconds, strength, frequency};
}

/* A number from -1 to 1 for a step of a line. */
static float random_place(uint32_t line, int64_t step)
{
    uint32_t h = (uint32_t)step * 0x9e3779b1u ^ (line + 1u) * 0x85ebca77u;

    h = (h ^ h >> 15) * 0x2c1b3c6du;
    h = (h ^ h >> 12) * 0x297a2d39u;
    h ^= h >> 15;
    return (float)(h & 0xffffu) / 32767.5f - 1.0f;
}

/* A smooth way through the random places of a line. */
static float smooth_line(uint32_t line, double at)
{
    const double step = floor(at);
    const float part = (float)(at - step), ease = part * part * (3.0f - 2.0f * part);
    const float from = random_place(line, (int64_t)step), to = random_place(line, (int64_t)step + 1);

    return from + (to - from) * ease;
}

void camera_shake_add(CameraShake *out, double now, float strength, float frequency)
{
    const double at = now * (double)frequency;

    out->move.x += smooth_line(0, at) * MOVE_M * strength;
    out->move.y += smooth_line(1, at) * MOVE_M * strength;
    out->move.z += smooth_line(2, at) * MOVE_M * strength;
    out->pitch += smooth_line(3, at) * TURN_RADIANS * strength;
    out->yaw += smooth_line(4, at) * TURN_RADIANS * strength;
    out->roll += smooth_line(5, at) * ROLL_RADIANS * strength;
}

int camera_shake_now(CameraShake *out, double now)
{
    float left[SHAKES_MAX], sum = 0.0f, scale;
    int i;

    for (i = 0; i < SHAKES_MAX; i++)
        sum += left[i] = strength_at(&shakes[i], now);
    if (sum <= 0.0f)
        return 0;
    /* Many explosions at one time do not turn the camera around. */
    scale = sum > STRENGTH_MAX ? STRENGTH_MAX / sum : 1.0f;
    for (i = 0; i < SHAKES_MAX; i++)
        if (left[i] > 0.0f)
            camera_shake_add(out, now, left[i] * scale, shakes[i].frequency);
    return 1;
}

void camera_shake_apply(const CameraShake *shake, vec3 *pos, vec3 rot[3])
{
    const vec3 right = rot[0], up = rot[1], back = rot[2];

    scaleaddvectors(pos, pos, &right, shake->move.x);
    scaleaddvectors(pos, pos, &up, shake->move.y);
    scaleaddvectors(pos, pos, &back, shake->move.z);
    rotateorientation(rot, &right, shake->pitch);
    rotateorientation(rot, &up, shake->yaw);
    rotateorientation(rot, &back, shake->roll);
}
