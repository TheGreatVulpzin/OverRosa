/* Test of the movement of the parts of the effects (effect_parts.c). It has a flat ground and needs no game file and no window. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "client.h"
#include "render/camera_shake.h"
#include "render/effect_parts.h"
#include "sr_runtime.h"
#include "vectors.h"

#define NEAR 0.001f

static int failures, checks;
static EffectRecord record;
static int plays;
static EffectSource played;

vec3 sr_data_yaxis = {0.0f, 1.0f, 0.0f};
Intersect sr_data_intersect;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL: %s\n", what);
    }
}

/* ---- what effect_parts.c takes from the other files ---- */

const EffectRecord *effect_record(int effect)
{
    (void)effect;
    return &record;
}

int effect_entity_axes(int entity, int index, vec3 *pos, vec3 rot[3])
{
    (void)entity;
    (void)index;
    (void)pos;
    (void)rot;
    return 0;
}

int lineintersectlevel(float *from, float *to, int with_objects)
{
    LevelHit *hit = (LevelHit *)&sr_data_intersect;

    (void)with_objects;
    if (from[1] < 0.0f || to[1] >= 0.0f)
        return 0;
    hit->pos = (vec3){to[0], 0.0f, to[2]};
    hit->normal = sr_data_yaxis;
    return 1;
}

static void play(int effect, const EffectSource *source)
{
    (void)effect;
    plays++;
    played = *source;
}

/* ---- the scene ---- */

static ModRange fixed(float value)
{
    ModRange range = {value, value};

    return range;
}

/* One part of a picture that has no key but these, 10 m over the ground. */
static EffectSource start_sized(float time_scale, float scale)
{
    static const vec3 level[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    static const vec3 center = {0.0f, 0.0f, 0.0f};
    EffectSource source = {0};

    source.pos = (vec3){0.0f, 10.0f, 0.0f};
    memcpy(source.rot, level, sizeof source.rot);
    source.scale = scale;
    source.time_scale = time_scale;
    effect_part_count = 0;
    effect_loaded[0].trail = effect_loaded[0].land = effect_loaded[0].end = -1;
    effect_part_start(0, &source, &center);
    return source;
}

static EffectSource start(float time_scale)
{
    return start_sized(time_scale, 1.0f);
}

static void ticks(int count)
{
    int i;

    for (i = 0; i < count; i++)
        effect_parts_tick(play);
}

static void clear_record(void)
{
    memset(&record, 0, sizeof record);
    record.lifetime = fixed(100.0f);
    record.facing = EFFECT_FACE_CAMERA;
}

static void test_time(void)
{
    vec3 full;

    clear_record();
    record.velocity[0] = 0.1f;
    record.gravity = 1.0f;
    record.drag = 0.5f;
    start(1.0f);
    ticks(30);
    full = effect_parts[0].pos;
    check("a part flies and falls", full.x > 2.0f && full.y < 9.5f);
    start_sized(1.0f, 2.0f);
    ticks(30);
    check("a scale of 2 makes the whole way two times as long",
          fabsf(effect_parts[0].pos.x - full.x * 2.0f) < 0.01f && fabsf(effect_parts[0].pos.y - 10.0f - (full.y - 10.0f) * 2.0f) < 0.01f);
    start(0.5f);
    ticks(60);
    check("slow motion has the same way in two times the ticks",
          fabsf(effect_parts[0].pos.x - full.x) < 0.05f && fabsf(effect_parts[0].pos.y - full.y) < 0.05f);
    check("a life is longer in slow motion", effect_parts[0].life == 200);
    start(2.0f);
    check("a life is shorter when the effect is fast", effect_parts[0].life == 50);
    start(1000.0f);
    check("a very fast part still shows", effect_parts[0].life == 1);
    start(0.0f);
    check("a source with no time_scale has the usual speed", effect_parts[0].life == 100 && effect_parts[0].time_scale == 1.0f);
    clear_record();
    start(0.5f);
    effect_loaded[0].trail = 0;
    record.rate = 60.0f;
    plays = 0;
    ticks(20);
    check("the trail of a slow part has the same distance between its steps", plays == 10 && played.time_scale == 0.5f);
}

static float ring_distance(const EffectPart *p)
{
    return sqrtf(p->pos.x * p->pos.x + p->pos.z * p->pos.z);
}

static void test_vortex(void)
{
    int i, up_inside = 0, down_outside = 0, out_above = 0, in_below = 0, wrong = 0;

    clear_record();
    record.shape = EFFECT_SPHERE;
    record.shape_size[0] = record.shape_size[1] = record.shape_size[2] = 8.0f;
    record.lifetime = fixed(10000.0f);
    record.vortex = 0.02f;
    for (i = 0; i < 200; i++) {
        const EffectPart *p = &effect_parts[0];
        vec3 before;
        float out, up, far, rise, widen;

        start(1.0f);
        before = p->pos;
        out = ring_distance(p) - p->ring;
        up = before.y - 10.0f;
        far = ring_distance(p);
        ticks(1);
        rise = p->pos.y - before.y;
        widen = ring_distance(p) - far;
        if (fabsf(out) > 0.5f && fabsf(up) < 0.1f) {
            up_inside += out < 0.0f && rise > 0.0f;
            down_outside += out > 0.0f && rise < 0.0f;
            wrong += (out < 0.0f) != (rise > 0.0f);
        }
        if (fabsf(up) > 0.5f && fabsf(out) < 0.1f) {
            out_above += up > 0.0f && widen > 0.0f;
            in_below += up < 0.0f && widen < 0.0f;
            wrong += (up > 0.0f) != (widen > 0.0f);
        }
    }
    check("the ring is half as wide as the shape", fabsf(effect_parts[0].ring - 2.0f) < NEAR);
    check("a vortex goes up in the middle and down outside", wrong == 0 && up_inside + down_outside > 0 && out_above + in_below > 0);

    start(1.0f);
    {
        const float out = effect_parts[0].roll_out, up = effect_parts[0].roll_up, size = sqrtf(out * out + up * up);

        ticks(500);
        check("a part keeps its distance from the core",
              fabsf(sqrtf(effect_parts[0].roll_out * effect_parts[0].roll_out + effect_parts[0].roll_up * effect_parts[0].roll_up) - size) < 0.01f);
    }
    record.velocity[1] = 0.05f;
    record.speed = fixed(0.02f);
    start(1.0f);
    ticks(100);
    check("the ring rises and grows with the speed of its parts", fabsf(effect_parts[0].ring_pos.y - 15.0f) < 0.01f && fabsf(effect_parts[0].ring - 4.0f) < 0.01f);
    record.velocity[1] = 0.0f;
    record.speed = fixed(0.0f);

    /* A piece turns with its roll: the axis that looked up looks out after the part went over the top. */
    record.facing = EFFECT_FACE_NONE;
    start(1.0f);
    ticks(1);
    check("a piece turns out with the roll", dotproduct(&effect_parts[0].rot[1], &effect_parts[0].ring_out) > 0.0f);
}

/* The largest move and turn in a time, in steps of 1/60 s. */
static void most(double from, double to, float *move, float *turn, float *step)
{
    CameraShake last = {0};
    double at;

    *move = *turn = *step = 0.0f;
    for (at = from; at < to; at += 1.0 / 60.0) {
        CameraShake now = {0};

        camera_shake_now(&now, at);
        *move = fmaxf(*move, fabsf(now.move.x));
        *turn = fmaxf(*turn, fabsf(now.pitch));
        if (at > from)
            *step = fmaxf(*step, fabsf(now.pitch - last.pitch));
        last = now;
    }
}

static void test_shake(void)
{
    float move, turn, step, move2, turn2, step2;
    CameraShake shake = {0};
    vec3 pos = {1.0f, 2.0f, 3.0f}, rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};

    camera_shake_clear();
    check("no shake", !camera_shake_now(&shake, 5.0));
    camera_shake_start(5.0, 1.0f, 2.0, 10.0f);
    most(5.0, 5.5, &move, &turn, &step);
    most(6.5, 7.0, &move2, &turn2, &step2);
    check("a shake moves and turns the camera", move > 0.02f && move <= 0.1f && turn > 0.01f && turn <= 0.035f);
    check("a shake gets weaker", move2 < move * 0.2f && turn2 < turn * 0.2f);
    check("a shake ends", !camera_shake_now(&shake, 7.01));
    camera_shake_clear();
    camera_shake_start(5.0, 1.0f, 2.0, 2.0f);
    most(5.0, 6.0, &move2, &turn2, &step2);
    check("a low frequency is slow", step2 < step * 0.5f);
    camera_shake_clear();
    camera_shake_start(5.0, 4.0f, 2.0, 10.0f);
    most(5.0, 5.5, &move2, &turn2, &step2);
    check("a strength of 4 is 4 times as much", fabsf(turn2 - turn * 4.0f) < NEAR);
    {
        int i;

        for (i = 0; i < 20; i++)
            camera_shake_start(5.0, 4.0f, 2.0, 10.0f);
    }
    most(5.0, 5.5, &move, &turn, &step);
    check("many shakes are not more than the most", turn <= 0.035f * 4.0f + NEAR);
    camera_shake_clear();
    shake = (CameraShake){{0.5f, 0.0f, 0.0f}, 0.0f, 0.1f, 0.0f};
    camera_shake_apply(&shake, &pos, rot);
    check("a shake keeps the camera straight", fabsf(pos.x - 1.5f) < NEAR && fabsf(rot[1].y - 1.0f) < NEAR && fabsf(rot[2].z - cosf(0.1f)) < NEAR);
}

/* A flat shading takes its light from the side of the cloud that the part is on. */
static void test_flat(void)
{
    int i, outside = 1, plain = 1;

    clear_record();
    record.shape = EFFECT_SPHERE;
    record.shape_size[0] = record.shape_size[1] = record.shape_size[2] = 4.0f;
    record.shading = EFFECT_SHADE_FLAT;
    for (i = 0; i < 50; i++) {
        const EffectPart *p = &effect_parts[0];
        vec3 from;

        start(1.0f);
        from = (vec3){p->pos.x, p->pos.y - 10.0f, p->pos.z};
        outside = outside && from.x * p->out.x + from.y * p->out.y + from.z * p->out.z > 0.3f * vectorlength(&from);
    }
    check("a flat part looks away from the middle of its cloud", outside);
    record.shading = EFFECT_SHADE_SMOOTH;
    for (i = 0; i < 5; i++) {
        start(1.0f);
        plain = plain && vectorlength(&effect_parts[0].out) == 0.0f;
    }
    check("the other shadings do not need a direction", plain);
}

void x87_init(void);

int main(void)
{
    x87_init();
    test_time();
    test_vortex();
    test_shake();
    test_flat();
    printf("test_effect_parts: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
