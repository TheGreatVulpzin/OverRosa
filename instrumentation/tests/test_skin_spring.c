/* Test of the spring bones of src/common/skin_spring.c. It builds a model in memory: a root joint and a pivot above it, then a chain of two
 * joints that hang from the pivot, each 0.5 long. It needs no game file and no window. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "media_check.h"
#include "skin_spring.h"

static int checks, failures;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

static void put_le(uint8_t *at, uint32_t value)
{
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
    at[2] = (uint8_t)(value >> 16);
    at[3] = (uint8_t)(value >> 24);
}

static void put_f32(uint8_t *at, float value)
{
    uint32_t bits;

    memcpy(&bits, &value, 4);
    put_le(at, bits);
}

static size_t chunk(uint8_t *file, size_t at, const char *tag, uint32_t length)
{
    memcpy(file + at, tag, 4);
    put_le(file + at + 4, length);
    return at + 8;
}

static void put_joint(uint8_t *at, int parent, uint32_t bone, float x, float y, float z)
{
    put_le(at, (uint32_t)parent);
    put_le(at + 4, bone);
    put_f32(at + 8, x);
    put_f32(at + 12, y);
    put_f32(at + 16, z);
    put_f32(at + 20, 0.0f);
    put_f32(at + 24, 0.0f);
    put_f32(at + 28, 0.0f);
    put_f32(at + 32, 1.0f);
}

static uint8_t file[4096];
static size_t file_size;
/* A sphere on the root joint for the next model: its place (x, y) and radius (0: none), and the mask of the chain. */
static float collider[2], collider_radius;
static uint32_t collider_mask = 1;
/* The largest turn of the chain in degrees for the next model, written as a chunk SPLM (negative: no chunk). */
static float limit_degrees = -1.0f;

/* Joint 0 is the root, joint 1 the pivot (at y = 1), joints 2 and 3 hang from it by (dx, dy). The chain has the given numbers. */
static void make_model(float dx, float dy, float stiffness, float drag, float gravity, int with_chain)
{
    size_t p = 8, i;

    memset(file, 0, sizeof file);
    memcpy(file, "CSMo", 4);
    put_le(file + 4, 2);
    p = chunk(file, p, "VERT", 36);
    for (i = 0; i < 9; i++)
        put_f32(file + p + i * 4, (float)(i % 3) * 0.1f);
    p += 36;
    p = chunk(file, p, "TRIS", 12);
    put_le(file + p, 0);
    put_le(file + p + 4, 1);
    put_le(file + p + 8, 2);
    p += 12;
    p = chunk(file, p, "SKEL", 4 + 4 * 36);
    put_le(file + p, 4);
    put_joint(file + p + 4, -1, 0xffffffffu, 0.0f, 0.0f, 0.0f);
    put_joint(file + p + 40, 0, 0xffffffffu, 0.0f, 1.0f, 0.0f);
    put_joint(file + p + 76, 1, 0xffffffffu, dx, dy, 0.0f);
    put_joint(file + p + 112, 2, 0xffffffffu, dx, dy, 0.0f);
    p += 4 + 144;
    p = chunk(file, p, "SKIN", 24);
    for (i = 0; i < 3; i++) {
        file[p + i * 8] = 1;
        file[p + i * 8 + 4] = 255;
    }
    p += 24;
    if (with_chain) {
        p = chunk(file, p, "SPRG", 4 + 20 + 12 + 4 + (collider_radius > 0.0f ? 20 : 0));
        put_le(file + p, 1);
        put_le(file + p + 4, 3);
        put_f32(file + p + 8, stiffness);
        put_f32(file + p + 12, drag);
        put_f32(file + p + 16, gravity);
        put_le(file + p + 20, collider_radius > 0.0f ? collider_mask : 0u);
        put_le(file + p + 24, 1);
        put_le(file + p + 28, 2);
        put_le(file + p + 32, 3);
        put_le(file + p + 36, collider_radius > 0.0f ? 1 : 0);
        p += 40;
        if (collider_radius > 0.0f) {
            /* One sphere on the root joint. */
            put_le(file + p, 0);
            put_f32(file + p + 4, collider[0]);
            put_f32(file + p + 8, collider[1]);
            put_f32(file + p + 12, 0.0f);
            put_f32(file + p + 16, collider_radius);
            p += 20;
        }
        if (limit_degrees >= 0.0f) {
            p = chunk(file, p, "SPLM", 8);
            put_le(file + p, 1);
            put_f32(file + p + 4, limit_degrees);
            p += 8;
        }
    }
    file_size = p;
}

static int near(float a, float b)
{
    return fabsf(a - b) < 1e-3f;
}

static const float DOWN[3] = {0.0f, -1.0f, 0.0f};

static void identity(SkinJoint *pose, uint32_t count)
{
    uint32_t j;

    memset(pose, 0, count * sizeof *pose);
    for (j = 0; j < count; j++)
        pose[j].r[0] = pose[j].r[4] = pose[j].r[8] = 1.0f;
}

/* Where a joint is in a pose. */
static void place(const SkinSkeleton *skeleton, const SkinJoint *pose, uint32_t joint, float out[3])
{
    int k;

    for (k = 0; k < 3; k++)
        out[k] = pose[joint].r[k * 3] * skeleton->rest_t[joint][0] + pose[joint].r[k * 3 + 1] * skeleton->rest_t[joint][1] +
                 pose[joint].r[k * 3 + 2] * skeleton->rest_t[joint][2] + pose[joint].t[k];
}

static float distance(const float a[3], const float b[3])
{
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static int is_finite_pose(const SkinJoint *pose, uint32_t count)
{
    uint32_t j;
    int k;

    for (j = 0; j < count; j++) {
        for (k = 0; k < 9; k++)
            if (!isfinite(pose[j].r[k]))
                return 0;
        for (k = 0; k < 3; k++)
            if (!isfinite(pose[j].t[k]))
                return 0;
    }
    return 1;
}

/* The distance from the point (x, y, 0) to the segment from a to b. */
static float segment_dist(const float a[3], const float b[3], float x, float y)
{
    const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float len2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    float t = len2 > 1e-12f ? ((x - a[0]) * d[0] + (y - a[1]) * d[1] + (0.0f - a[2]) * d[2]) / len2 : 0.0f;
    float q[3];

    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    q[0] = a[0] + d[0] * t;
    q[1] = a[1] + d[1] * t;
    q[2] = a[2] + d[2] * t;
    return sqrtf((q[0] - x) * (q[0] - x) + (q[1] - y) * (q[1] - y) + q[2] * q[2]);
}

static float dist_to(const float a[3], float x, float y)
{
    return sqrtf((a[0] - x) * (a[0] - x) + (a[1] - y) * (a[1] - y) + a[2] * a[2]);
}

/* The chunk SPLM: the largest turn of a chain. A chain that sticks out to the side and falls under gravity turns down by an angle that the chunk limits. */
static void test_turn_limit(void)
{
    CsmView view;
    SkinSkeleton skeleton;
    SkinJoint base[MEDIA_SKIN_MAX_JOINTS], out[MEDIA_SKIN_MAX_JOINTS];
    SpringState state;
    const float tries[4] = {-1.0f, 0.0f, 20.0f, 100.0f};
    float angle[4];
    int t, step;

    for (t = 0; t < 4; t++) {
        float a[3], deg;

        limit_degrees = tries[t];
        make_model(0.5f, 0.0f, 0.0f, 0.1f, 9.8f, 1);
        check("limit: the file is good", media_check_csm(file, file_size, &view) == NULL);
        check("limit: the view says if the chunk is there", view.have_spring_limit == (tries[t] >= 0.0f));
        skin_skeleton_build(&skeleton, &view);
        identity(base, 4);
        skin_spring_reset(&state);
        for (step = 0; step < 200; step++)
            skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
        place(&skeleton, out, 2, a);
        /* The first segment starts at the pivot (0, 1) and its rest direction is +x. */
        deg = atan2f(1.0f - a[1], a[0]) * 180.0f / 3.14159265f;
        angle[t] = deg;
    }
    check("limit: no chunk and a zero both use the default of 70", near(angle[0], angle[1]) && angle[0] > 60.0f && angle[0] < 71.0f);
    check("limit: 20 degrees holds the chain near 20", angle[2] > 15.0f && angle[2] < 21.0f);
    check("limit: 100 degrees lets it fall farther than the default", angle[3] > angle[0] + 5.0f);
    limit_degrees = 3.0f;
    make_model(0.5f, 0.0f, 0.0f, 0.1f, 9.8f, 1);
    check("limit: an angle under 5 is refused", media_check_csm(file, file_size, &view) != NULL);
    limit_degrees = 200.0f;
    make_model(0.5f, 0.0f, 0.0f, 0.1f, 9.8f, 1);
    check("limit: an angle over 120 is refused", media_check_csm(file, file_size, &view) != NULL);
    limit_degrees = -1.0f;
}

static void test_colliders(void)
{
    CsmView view;
    SkinSkeleton skeleton;
    SkinJoint base[MEDIA_SKIN_MAX_JOINTS], out[MEDIA_SKIN_MAX_JOINTS];
    SpringState state;
    float a[3], low = 9.0f;
    int step, pass;

    /* A chain that sticks out to the side falls in a half circle around the pivot (0, 1). A sphere on the way stops it. */
    collider[0] = 0.7f;
    collider[1] = 0.45f;
    collider_radius = 0.25f;
    for (pass = 0; pass < 2; pass++) {
        float nearest = 9.0f, nearest_segment = 9.0f;

        collider_mask = pass == 0 ? 1u : 0u;
        make_model(0.5f, 0.0f, 0.0f, 0.1f, 9.8f, 1);
        check(pass == 0 ? "collider: the file is good" : "collider: the file with mask 0 is good", media_check_csm(file, file_size, &view) == NULL);
        skin_skeleton_build(&skeleton, &view);
        identity(base, 4);
        skin_spring_reset(&state);
        for (step = 0; step < 150; step++) {
            float d2, d3;

            skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
            place(&skeleton, out, 2, a);
            d2 = dist_to(a, 0.7f, 0.45f);
            place(&skeleton, out, 3, a);
            d3 = dist_to(a, 0.7f, 0.45f);
            nearest = fminf(nearest, fminf(d2, d3));
            {
                /* The whole segment between two joints counts, not only the joints: a tail or a lock of hair must not cut through a body. */
                float b2[3], b3[3];

                place(&skeleton, out, 2, b2);
                place(&skeleton, out, 3, b3);
                nearest_segment = fminf(nearest_segment, segment_dist(b2, b3, 0.7f, 0.45f));
            }
        }
        if (pass == 0)
            check("collider: no segment goes into the sphere", nearest_segment >= 0.25f - 0.02f);
        if (pass == 0)
            check("collider: no joint goes into the sphere", nearest >= 0.25f - 0.01f);
        else
            check("collider: with mask 0 the chain goes through the sphere", nearest < 0.2f);
    }
    collider_radius = 0.0f;
    collider_mask = 1;

    /* A joint that is inside a sphere at rest (a tail inside the hips) is not pushed out of it: it keeps its place. */
    {
        float rest[3], far = 0.0f;

        make_model(0.5f, 0.0f, 0.5f, 0.1f, 0.0f, 1);
        media_check_csm(file, file_size, &view);
        skin_skeleton_build(&skeleton, &view);
        identity(base, 4);
        skin_spring_reset(&state);
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
        place(&skeleton, out, 2, rest);
        collider[0] = rest[0];
        collider[1] = rest[1];
        collider_radius = 0.3f;
        make_model(0.5f, 0.0f, 0.5f, 0.1f, 0.0f, 1);
        check("rest inside: the file is good", media_check_csm(file, file_size, &view) == NULL);
        skin_skeleton_build(&skeleton, &view);
        skin_spring_reset(&state);
        for (step = 0; step < 60; step++) {
            skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
            place(&skeleton, out, 2, a);
            far = fmaxf(far, dist_to(a, rest[0], rest[1]));
        }
        check("rest inside: the joint stays where it was", far < 0.05f);
        collider_radius = 0.0f;
    }

    /* The floor: a chain that hangs down stops at the height of the floor. */
    make_model(0.0f, -0.5f, 0.0f, 0.1f, 9.8f, 1);
    media_check_csm(file, file_size, &view);
    skin_skeleton_build(&skeleton, &view);
    identity(base, 4);
    skin_spring_reset(&state);
    skin_spring_floor(&state, 1, 0.3f);
    for (step = 0; step < 120; step++) {
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
        place(&skeleton, out, 3, a);
        low = fminf(low, a[1]);
    }
    check("floor: the tip stays above the floor", low >= 0.3f - 1e-3f);
    check("floor: the tip rests on the floor", near(a[1], 0.3f + SPRING_THICKNESS));
    skin_spring_reset(&state);
    skin_spring_floor(&state, 0, 0.3f);
    for (step = 0; step < 5; step++)
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
    place(&skeleton, out, 3, a);
    check("floor: no floor, the tip is where it was", near(a[1], 0.0f));
}

/* A body that moves toward the way that its chain points (a tail in front of a body that walks back) does not fold the chain through the pivot. */
static void test_leading(void)
{
    CsmView view;
    SkinSkeleton skeleton;
    SkinJoint base[MEDIA_SKIN_MAX_JOINTS], out[MEDIA_SKIN_MAX_JOINTS];
    SpringState state;
    float a[3], lowest = 9.0f, most = -9.0f;
    int step, g;

    for (g = 0; g < 2; g++) {
        collider_radius = 0.0f;
        make_model(0.3f, 0.0f, g == 0 ? 1.5f : 0.1f, g == 0 ? 0.55f : 0.25f, g == 0 ? 3.0f : 9.8f, 1);
        media_check_csm(file, file_size, &view);
        skin_skeleton_build(&skeleton, &view);
        identity(base, 4);
        skin_spring_reset(&state);
        lowest = 9.0f;
        for (step = 0; step < 90; step++) {
            float pivot_x = step < 60 ? 0.067f * (float)step : 0.067f * 60.0f;

            base[1].t[0] = pivot_x;
            skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
            place(&skeleton, out, 3, a);
            lowest = fminf(lowest, a[0] - pivot_x);
            most = fmaxf(most, a[0] - pivot_x);
        }
        check(g == 0 ? "leading: the tip stays in front of the pivot (firm)" : "leading: the tip stays in front of the pivot (loose)", lowest > 0.0f);
    }
}

/* A frame a little shorter than a step (the rounding of a clock) still runs the step, so the chain does not stop for a frame and then move twice. */
static void test_clock(void)
{
    CsmView view;
    SkinSkeleton skeleton;
    SkinJoint base[MEDIA_SKIN_MAX_JOINTS], out[MEDIA_SKIN_MAX_JOINTS];
    SpringState exact, shorter;
    float a[3], b[3], worst = 0.0f;
    int step;

    make_model(0.3f, 0.0f, 1.0f, 0.2f, 3.0f, 1);
    media_check_csm(file, file_size, &view);
    skin_skeleton_build(&skeleton, &view);
    identity(base, 4);
    skin_spring_reset(&exact);
    skin_spring_reset(&shorter);
    for (step = 0; step < 120; step++) {
        base[1].t[0] = 0.02f * (float)step;
        skin_spring_step(&exact, &skeleton, &view, base, SPRING_STEP, NULL, DOWN, out);
        place(&skeleton, out, 3, a);
        skin_spring_step(&shorter, &skeleton, &view, base, SPRING_STEP - 0.00005f, NULL, DOWN, out);
        place(&skeleton, out, 3, b);
        worst = fmaxf(worst, fabsf(a[0] - b[0]) + fabsf(a[1] - b[1]));
    }
    check("clock: a frame a little short of a step moves the chain as a full step does", worst < 0.01f);

    /* One slow frame of six steps, with the pivot moved by 0.3, gives about what six fast frames of 0.05 give. */
    skin_spring_reset(&exact);
    skin_spring_reset(&shorter);
    identity(base, 4);
    skin_spring_step(&exact, &skeleton, &view, base, SPRING_STEP, NULL, DOWN, out);
    skin_spring_step(&shorter, &skeleton, &view, base, SPRING_STEP, NULL, DOWN, out);
    for (step = 1; step <= 6; step++) {
        base[1].t[0] = 0.05f * (float)step;
        skin_spring_step(&exact, &skeleton, &view, base, SPRING_STEP, NULL, DOWN, out);
    }
    place(&skeleton, out, 3, a);
    base[1].t[0] = 0.3f;
    skin_spring_step(&shorter, &skeleton, &view, base, 6.0f * SPRING_STEP, NULL, DOWN, out);
    place(&skeleton, out, 3, b);
    check("clock: one slow frame does not swing the chain past what fast frames give", fabsf(a[0] - b[0]) < 0.05f && fabsf(a[1] - b[1]) < 0.05f);
}

/* Hair that lies in a sphere (a head) goes no deeper into it than it was, when the head moves toward it. */
static void test_hair_on_head(void)
{
    CsmView view;
    SkinSkeleton skeleton;
    SkinJoint base[MEDIA_SKIN_MAX_JOINTS], out[MEDIA_SKIN_MAX_JOINTS];
    SpringState state;
    float a[3], nearest = 9.0f;
    int step;

    collider[0] = 0.1f;
    collider[1] = 1.0f;
    collider_radius = 0.3f;
    make_model(0.2f, 0.0f, 1.0f, 0.2f, 9.8f, 1);
    check("hair: the file is good", media_check_csm(file, file_size, &view) == NULL);
    skin_skeleton_build(&skeleton, &view);
    identity(base, 4);
    skin_spring_reset(&state);
    for (step = 0; step < 90; step++) {
        base[1].t[1] = -0.3f * (float)(step < 30 ? step : 30) / 30.0f;
        skin_spring_step(&state, &skeleton, &view, base, SPRING_STEP, NULL, DOWN, out);
        place(&skeleton, out, 2, a);
        nearest = fminf(nearest, dist_to(a, 0.1f, 1.0f));
    }
    check("hair: the joint stays out of the depth that it had at rest", nearest > 0.1f * SPRING_DEPTH_KEEP - 0.01f);
    collider_radius = 0.0f;
}

static void test_springs(void)
{
    CsmView view;
    SkinSkeleton skeleton;
    SkinJoint base[MEDIA_SKIN_MAX_JOINTS], out[MEDIA_SKIN_MAX_JOINTS];
    SpringState state;
    float a[3], b[3], c[3];
    int step;

    /* A model with no chain: the pose comes back as it was. */
    make_model(0.0f, -0.5f, 1.0f, 0.1f, 0.0f, 0);
    check("no chain: the check passes", media_check_csm(file, file_size, &view) == NULL && !view.have_spring);
    check("no chain: the skeleton builds", skin_skeleton_build(&skeleton, &view) == NULL);
    identity(base, 4);
    base[2].t[0] = 5.0f;
    skin_spring_reset(&state);
    check("no chain: returns 0", skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out) == 0);
    check("no chain: a copy of the pose", memcmp(out, base, 4 * sizeof out[0]) == 0);

    /* A chain at rest with no gravity does not move. */
    make_model(0.0f, -0.5f, 1.0f, 0.1f, 0.0f, 1);
    check("chain: the check passes", media_check_csm(file, file_size, &view) == NULL && view.have_spring && view.springs == 1);
    skin_skeleton_build(&skeleton, &view);
    identity(base, 4);
    skin_spring_reset(&state);
    for (step = 0; step < 120; step++)
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
    place(&skeleton, out, 3, a);
    check("rest: the tip stays", near(a[0], 0.0f) && near(a[1], 0.0f) && near(a[2], 0.0f));
    check("rest: the root and the pivot are the pose", memcmp(out, base, 2 * sizeof out[0]) == 0);

    /* A chain that sticks out to the side and has no stiffness falls, and keeps its lengths. */
    make_model(0.5f, 0.0f, 0.0f, 0.1f, 9.8f, 1);
    media_check_csm(file, file_size, &view);
    skin_skeleton_build(&skeleton, &view);
    skin_spring_reset(&state);
    for (step = 0; step < 90; step++)
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
    place(&skeleton, out, 1, a);
    place(&skeleton, out, 2, b);
    place(&skeleton, out, 3, c);
    check("gravity: the first joint hangs down", b[1] < a[1] - 0.3f);
    check("gravity: the tip is lower than the first joint", c[1] < b[1]);
    check("gravity: the length of the first segment", near(distance(a, b), 0.5f));
    check("gravity: the length of the second segment", near(distance(b, c), 0.5f));
    check("gravity: a finite pose", is_finite_pose(out, 4));

    /* Stiffness holds the chain up more than no stiffness. */
    {
        float free_tip, stiff_tip;

        make_model(0.5f, 0.0f, 4.0f, 0.1f, 9.8f, 1);
        media_check_csm(file, file_size, &view);
        skin_skeleton_build(&skeleton, &view);
        skin_spring_reset(&state);
        for (step = 0; step < 90; step++)
            skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
        place(&skeleton, out, 3, c);
        stiff_tip = c[1];
        make_model(0.5f, 0.0f, 0.0f, 0.1f, 9.8f, 1);
        media_check_csm(file, file_size, &view);
        skin_spring_reset(&state);
        for (step = 0; step < 90; step++)
            skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
        place(&skeleton, out, 3, c);
        free_tip = c[1];
        check("stiffness: a stiff chain stays higher", stiff_tip > free_tip + 0.1f);
    }

    /* The tune replaces the numbers of the model: a chain with no gravity falls when the tune gives it gravity. */
    make_model(0.5f, 0.0f, 0.0f, 0.1f, 0.0f, 1);
    media_check_csm(file, file_size, &view);
    skin_skeleton_build(&skeleton, &view);
    identity(base, 4);
    skin_spring_reset(&state);
    for (step = 0; step < 90; step++)
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
    place(&skeleton, out, 3, c);
    check("tune: no gravity, the chain stays level", near(c[1], 1.0f));
    skin_spring_reset(&state);
    skin_spring_tune(&state, 4u, 0.0f, 0.0f, 99.0f);
    check("tune: the values are cut to the range", state.tune[2] == 20.0f && state.tune_mask == 4u);
    for (step = 0; step < 90; step++)
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
    place(&skeleton, out, 3, c);
    check("tune: the gravity of the tune makes the chain fall", c[1] < 0.8f);
    skin_spring_tune(&state, 0u, 0.0f, 0.0f, 0.0f);
    check("tune: mask 0 gives the model back", state.tune_mask == 0u);

    /* A pivot that moves: the chain lags behind it, and the lengths stay. */
    make_model(0.0f, -0.5f, 0.0f, 0.0f, 0.0f, 1);
    media_check_csm(file, file_size, &view);
    skin_skeleton_build(&skeleton, &view);
    identity(base, 4);
    skin_spring_reset(&state);
    for (step = 0; step < 10; step++) {
        base[1].t[0] = 0.1f * (float)(step + 1);
        base[0].t[0] = base[1].t[0];
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
    }
    place(&skeleton, out, 1, a);
    place(&skeleton, out, 2, b);
    place(&skeleton, out, 3, c);
    check("move: the tip lags behind the pivot", c[0] < a[0] - 0.01f);
    check("move: the lengths stay", near(distance(a, b), 0.5f) && near(distance(b, c), 0.5f));

    /* A shift of the frame is the same as a move of the pivot the other way. */
    {
        const float shift[3] = {-0.2f, 0.0f, 0.0f};

        make_model(0.0f, -0.5f, 0.0f, 0.0f, 0.0f, 1);
        media_check_csm(file, file_size, &view);
        identity(base, 4);
        skin_spring_reset(&state);
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, shift, DOWN, out);
        place(&skeleton, out, 3, c);
        place(&skeleton, out, 2, b);
        place(&skeleton, out, 1, a);
        check("shift: the tip is left behind", c[0] < -0.05f && c[0] > -0.25f);
        check("shift: the lengths stay", near(distance(a, b), 0.5f) && near(distance(b, c), 0.5f));
    }

    /* A jump of the pivot puts the chain back at rest. */
    make_model(0.0f, -0.5f, 0.0f, 0.0f, 0.0f, 1);
    media_check_csm(file, file_size, &view);
    identity(base, 4);
    skin_spring_reset(&state);
    skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
    base[1].t[0] = 50.0f;
    skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
    place(&skeleton, out, 3, c);
    check("jump: the tip is under the pivot at rest", near(c[0], 50.0f) && near(c[1], 0.0f));

    /* A time or a place that is not a number gives a finite pose. */
    {
        uint32_t nan_bits = 0x7fc00000u, inf_bits = 0x7f800000u;
        float not_a_number, infinity;

        memcpy(&not_a_number, &nan_bits, 4);
        memcpy(&infinity, &inf_bits, 4);
        identity(base, 4);
        skin_spring_reset(&state);
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
        skin_spring_step(&state, &skeleton, &view, base, not_a_number, NULL, DOWN, out);
        check("a time that is not a number", is_finite_pose(out, 4));
        skin_spring_step(&state, &skeleton, &view, base, infinity, NULL, DOWN, out);
        check("a time that is infinite", is_finite_pose(out, 4));
        skin_spring_step(&state, &skeleton, &view, base, -1.0f, NULL, DOWN, out);
        check("a time that is negative", is_finite_pose(out, 4));
        base[1].t[1] = not_a_number;
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
        check("a pivot that is not a number: no crash", 1);
        base[1].t[1] = 0.0f;
        state.cur[0][2][0] = not_a_number;
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
        check("a stored place that is not a number", is_finite_pose(out, 4));
    }

    /* The step can run in place. */
    identity(base, 4);
    skin_spring_reset(&state);
    skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, base);
    check("in place", is_finite_pose(base, 4));

    /* A chain that points up and then is told to go down (a turn of half a circle) still has a good turn. */
    make_model(0.0f, 0.5f, 4.0f, 0.1f, 20.0f, 1);
    media_check_csm(file, file_size, &view);
    skin_skeleton_build(&skeleton, &view);
    identity(base, 4);
    skin_spring_reset(&state);
    for (step = 0; step < 200; step++)
        skin_spring_step(&state, &skeleton, &view, base, 0.016f, NULL, DOWN, out);
    check("up: a finite pose", is_finite_pose(out, 4));
    {
        const float det = out[3].r[0] * (out[3].r[4] * out[3].r[8] - out[3].r[5] * out[3].r[7]) -
                          out[3].r[1] * (out[3].r[3] * out[3].r[8] - out[3].r[5] * out[3].r[6]) +
                          out[3].r[2] * (out[3].r[3] * out[3].r[7] - out[3].r[4] * out[3].r[6]);

        check("up: the turn has no scale", near(det, 1.0f));
    }
}

int main(void)
{
    test_springs();
    test_turn_limit();
    test_colliders();
    test_leading();
    test_clock();
    test_hair_on_head();
    printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
