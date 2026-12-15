/* Test of the pose rule of src/common/skin_pose.c. The numbers in skin_pose_golden.inc come from the reference rule in
 * tools/skin_retarget.py (tools/make_skin_golden.py writes them). It builds a model in memory. It needs no game file and no window. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "media_check.h"
#include "skin_pose.h"

#include "skin_pose_golden.inc"

static int checks;
static int failures;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

#define JOINTS 17
#define NO_BONE 0xffffffffu

/* A model in a T pose, 1.8 high: the 15 bones, a hair joint under the head and a sleeve joint under the upper arm a. */
static const int parent_of[JOINTS] = {-1, 0, 1, 1, 3, 4, 1, 6, 7, 0, 9, 10, 0, 12, 13, 2, 3};
static const float world_of[JOINTS][3] = {{0, 1.0f, 0},       {0, 1.3f, 0},       {0, 1.55f, 0},      {-0.2f, 1.5f, 0},   {-0.5f, 1.5f, 0},
                                          {-0.8f, 1.5f, 0},   {0.2f, 1.5f, 0},    {0.5f, 1.5f, 0},    {0.8f, 1.5f, 0},   {-0.1f, 0.95f, 0},
                                          {-0.1f, 0.5f, 0},   {-0.1f, 0.1f, 0},   {0.1f, 0.95f, 0},   {0.1f, 0.5f, 0},    {0.1f, 0.1f, 0},
                                          {0, 1.75f, -0.1f},  {-0.2f, 1.4f, 0}};

static void put_le(uint8_t *at, uint32_t value)
{
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
    at[2] = (uint8_t)(value >> 16);
    at[3] = (uint8_t)(value >> 24);
}

static void put_float(uint8_t *at, float value)
{
    uint32_t word;

    memcpy(&word, &value, sizeof word);
    put_le(at, word);
}

static size_t chunk(uint8_t *file, size_t at, const char *tag, uint32_t length)
{
    memcpy(file + at, tag, 4);
    put_le(file + at + 4, length);
    return at + 8;
}

static uint8_t file[4096];

/* Build a model from tables. Every vertex stands on its joint and has all its weight on it. bone_of[j] is the bone of joint j, or -1. */
static size_t build_from(uint32_t joints, const int *parent_in, const float (*world_in)[3], const int *bone_of)
{
    size_t at = 8, i;
    uint32_t j;

    memset(file, 0, sizeof file);
    memcpy(file, "CSMo", 4);
    put_le(file + 4, 2);
    at = chunk(file, at, "VERT", joints * 12);
    for (j = 0; j < joints; j++)
        for (i = 0; i < 3; i++)
            put_float(file + at + j * 12 + i * 4, world_in[j][i]);
    at += joints * 12;
    at = chunk(file, at, "TRIS", 12);
    at += 12;
    at = chunk(file, at, "SKEL", 4 + joints * 36);
    put_le(file + at, joints);
    for (j = 0; j < joints; j++) {
        uint8_t *record = file + at + 4 + j * 36;
        const int p = parent_in[j];

        put_le(record, (uint32_t)p);
        put_le(record + 4, bone_of[j] >= 0 ? (uint32_t)bone_of[j] : NO_BONE);
        for (i = 0; i < 3; i++)
            put_float(record + 8 + i * 4, p < 0 ? world_in[j][i] : world_in[j][i] - world_in[p][i]);
        put_float(record + 32, 1.0f);
    }
    at += 4 + joints * 36;
    at = chunk(file, at, "SKIN", joints * 8);
    for (j = 0; j < joints; j++) {
        file[at + j * 8] = (uint8_t)j;
        file[at + j * 8 + 1] = (uint8_t)j;
        file[at + j * 8 + 2] = (uint8_t)j;
        file[at + j * 8 + 3] = (uint8_t)j;
        file[at + j * 8 + 4] = 255;
    }
    return at + joints * 8;
}

/* The model of the tests: joints is how many of the 17 to write (the first ones), and bones how many of the first 15 have their bone. */
static size_t build(uint32_t joints, int bones)
{
    int bone_of[JOINTS];
    uint32_t j;

    for (j = 0; j < JOINTS; j++)
        bone_of[j] = (j < 15 && (int)j < bones) ? (int)j : -1;
    return build_from(joints, parent_of, world_of, bone_of);
}

static int near(float a, float b)
{
    return fabsf(a - b) < 1e-4f;
}

static float distance3(const float *a, const float *b)
{
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static void identity_turns(float turn[MEDIA_SKIN_BONES][9])
{
    int b;

    memset(turn, 0, MEDIA_SKIN_BONES * 9 * sizeof(float));
    for (b = 0; b < MEDIA_SKIN_BONES; b++)
        turn[b][0] = turn[b][4] = turn[b][8] = 1.0f;
}

/* The vertices of the model posed: each stands on its joint, so the result is the world place of each joint. */
static void pose_vertices(const SkinRig *rig, const CsmView *view, const float turn[MEDIA_SKIN_BONES][9], const float hips[3], float *out)
{
    SkinJoint joints[MEDIA_SKIN_MAX_JOINTS];
    float rest[JOINTS * 3];
    uint32_t v;

    for (v = 0; v < rig->joints * 3; v++) {
        const uint8_t *at = view->vert + v * 4;
        uint32_t word = (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;

        memcpy(&rest[v], &word, sizeof word);
    }
    skin_rig_pose(rig, turn, hips, joints);
    skin_apply(joints, view->skin, rig->joints, rest, NULL, out, NULL);
}

static void test_rule(void)
{
    static SkinRig rig;
    CsmView view;
    float turn[MEDIA_SKIN_BONES][9];
    float out[JOINTS * 3], hips[3];
    size_t size = build(JOINTS, 15);
    int j, bone;
    const char *why;
    /* The next bone down each limb: the direction of the limb in the game is along -y (+y for the spine). */
    static const int pairs[][2] = {{3, 4}, {4, 5}, {6, 7}, {7, 8}, {9, 10}, {10, 11}, {12, 13}, {13, 14}, {0, 1}, {1, 2}};

    check("rule: the model is good", media_check_csm(file, size, &view) == NULL && view.joints == JOINTS);
    why = skin_rig_build(&rig, &view);
    check("rule: the rig builds", why == NULL);
    if (why != NULL)
        return;
    check("rule: each bone has a joint", rig.joint_of_bone[0] == 0 && rig.joint_of_bone[14] == 14 && rig.bone[15] == -1);

    /* At rest the limbs follow the game. */
    identity_turns(turn);
    hips[0] = world_of[0][0];
    hips[1] = world_of[0][1];
    hips[2] = world_of[0][2];
    pose_vertices(&rig, &view, turn, hips, out);
    for (j = 0; j < 10; j++) {
        const float *here = out + pairs[j][0] * 3, *there = out + pairs[j][1] * 3;
        float along[3] = {there[0] - here[0], there[1] - here[1], there[2] - here[2]};
        float length = sqrtf(along[0] * along[0] + along[1] * along[1] + along[2] * along[2]);
        const float up = (pairs[j][0] == 0 || pairs[j][0] == 1) ? 1.0f : -1.0f;

        check("rule: at rest a limb follows the direction of the game",
              near(along[0] / length, 0.0f) && near(along[1] / length, up) && near(along[2] / length, 0.0f));
    }

    /* The numbers of the reference rule, for a pose of all the bones. */
    for (bone = 0; bone < MEDIA_SKIN_BONES; bone++)
        memcpy(turn[bone], golden_turn[bone], sizeof turn[bone]);
    pose_vertices(&rig, &view, turn, golden_hips, out);
    for (j = 0; j < JOINTS; j++)
        check("rule: the joints stand where the reference rule puts them", distance3(out + j * 3, golden_pos[j]) < 1e-4f);

    /* The hips follow the place of the game, and nothing else moves. */
    identity_turns(turn);
    hips[0] += 2.0f;
    pose_vertices(&rig, &view, turn, hips, out);
    check("rule: the hips joint stands on the place that the game gives", near(out[0], hips[0]) && near(out[1], hips[1]) && near(out[2], hips[2]));
}

static void test_refusals(void)
{
    static SkinRig rig;
    CsmView view;
    size_t size = build(JOINTS, 15);

    check("refusal: a model with 14 bones", (size = build(JOINTS, 14), media_check_csm(file, size, &view) == NULL) &&
                                                 skin_rig_build(&rig, &view) != NULL);
    size = build(JOINTS, 15);
    media_check_csm(file, size, &view);
    view.have_skin = 0;
    check("refusal: a model with no skin", skin_rig_build(&rig, &view) != NULL);
    check("refusal: no view", skin_rig_build(&rig, NULL) != NULL);
}

static void test_normals(void)
{
    static SkinRig rig;
    CsmView view;
    SkinJoint joints[MEDIA_SKIN_MAX_JOINTS];
    float turn[MEDIA_SKIN_BONES][9], hips[3] = {0, 1, 0};
    float rest[3] = {0, 0, 0}, normal[3] = {0, 0, 1}, out[3], out_normal[3];
    uint8_t skin[8] = {0, 1, 0, 0, 128, 127, 0, 0};
    size_t size = build(JOINTS, 15);
    int b;

    media_check_csm(file, size, &view);
    skin_rig_build(&rig, &view);
    for (b = 0; b < MEDIA_SKIN_BONES; b++)
        memcpy(turn[b], golden_turn[b], sizeof turn[b]);
    skin_rig_pose(&rig, turn, hips, joints);
    skin_apply(joints, skin, 1, rest, normal, out, out_normal);
    check("normals: a blended normal is a unit vector",
          near(out_normal[0] * out_normal[0] + out_normal[1] * out_normal[1] + out_normal[2] * out_normal[2], 1.0f));
}

/* The fit of the arms: the arms of this model are 0.6 long and the arms of the game are 0.75, so the factor is 1.25. After the fit, the
 * wrist stands at the length of the arm of the game, the legs and the spine do not move, and the place of a joint agrees with the vertex on it. */
static void test_arms(void)
{
    static SkinRig rig;
    CsmView view;
    SkinJoint joints[MEDIA_SKIN_MAX_JOINTS];
    float turn[MEDIA_SKIN_BONES][9], rest[JOINTS * 3], out[JOINTS * 3], place[3], hips[3];
    size_t size = build(JOINTS, 15);
    uint32_t v;
    int side;

    if (media_check_csm(file, size, &view) != NULL || skin_rig_build(&rig, &view) != NULL) {
        check("arms: the model builds", 0);
        return;
    }
    check("arms: the sleeve joint belongs to the upper arm and the hair joint to the head", rig.owner[16] == 3 && rig.owner[15] == 2 && rig.owner[0] == 0);
    for (v = 0; v < rig.joints * 3; v++) {
        const uint8_t *at = view.vert + v * 4;
        uint32_t word = (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;

        memcpy(&rest[v], &word, sizeof word);
    }
    skin_rig_arm_scale(&rig);
    check("arms: the factor is the arm of the game over the arm of the model", near(rig.arm_scale[0], 1.25f) && near(rig.arm_scale[1], 1.25f));
    skin_fit_arm_vertices(&rig, view.skin, rig.joints, rest);
    skin_rig_arm_apply(&rig);
    check("arms: the wrist of arm a is 0.75 from the shoulder", near(distance3(rest + 5 * 3, rest + 3 * 3), SKIN_GAME_ARM_LENGTH));
    check("arms: the shoulder, the spine and the legs did not move",
          distance3(rest + 3 * 3, world_of[3]) < 1e-5f && distance3(rest + 1 * 3, world_of[1]) < 1e-5f && distance3(rest + 11 * 3, world_of[11]) < 1e-5f);
    identity_turns(turn);
    hips[0] = world_of[0][0];
    hips[1] = world_of[0][1];
    hips[2] = world_of[0][2];
    skin_rig_pose(&rig, turn, hips, joints);
    skin_apply(joints, view.skin, rig.joints, rest, NULL, out, NULL);
    for (side = 0; side < 2; side++) {
        const int shoulder = side == 0 ? 3 : 6, wrist = side == 0 ? 5 : 8;

        skin_joint_place(&rig, joints, (uint32_t)wrist, place);
        check("arms: the place of the wrist joint agrees with the vertex on it", distance3(place, out + wrist * 3) < 1e-4f);
        check("arms: in the pose the wrist is the length of the arm of the game from the shoulder",
              near(distance3(out + wrist * 3, out + shoulder * 3), SKIN_GAME_ARM_LENGTH));
    }
}

/* The clavicle: a model with a joint and no bone between the chest and each upper arm. Joints: 0 to 2 hips, chest, head; 3 and 4 the clavicles;
 * 5 to 7 the arm of the bones 3 to 5; 8 to 10 the arm of the bones 6 to 8; 11 to 16 the legs (bones 9 to 14). */
static void test_clavicle(void)
{
    static const int parents[17] = {-1, 0, 1, 1, 1, 3, 5, 6, 4, 8, 9, 0, 11, 12, 0, 14, 15};
    static const int bones[17] = {0, 1, 2, -1, -1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14};
    static const float world[17][3] = {{0, 1.0f, 0},     {0, 1.3f, 0},      {0, 1.55f, 0},     {-0.1f, 1.5f, 0},  {0.1f, 1.5f, 0},  {-0.2f, 1.5f, 0},
                                       {-0.5f, 1.5f, 0}, {-0.8f, 1.5f, 0},  {0.2f, 1.5f, 0},   {0.5f, 1.5f, 0},   {0.8f, 1.5f, 0},  {-0.1f, 0.95f, 0},
                                       {-0.1f, 0.5f, 0}, {-0.1f, 0.1f, 0},  {0.1f, 0.95f, 0},  {0.1f, 0.5f, 0},   {0.1f, 0.1f, 0}};
    static SkinRig rig;
    CsmView view;
    SkinJoint plain[17], shared[17];
    float turn[MEDIA_SKIN_BONES][9], hips[3] = {0, 1.0f, 0};
    size_t size = build_from(17, parents, world, bones);
    const float angle = 80.0f * 3.14159265f / 180.0f;
    float quarter_cos = cosf(angle / 4.0f), quarter_sin = sinf(angle / 4.0f);
    int k;

    if (media_check_csm(file, size, &view) != NULL || skin_rig_build(&rig, &view) != NULL) {
        check("clavicle: the model builds", 0);
        return;
    }
    check("clavicle: the rig finds the two clavicles", rig.clavicle[0] == 3 && rig.clavicle[1] == 4);
    identity_turns(turn);
    /* The upper arm a turns 80 degrees about z. */
    turn[3][0] = cosf(angle);
    turn[3][1] = -sinf(angle);
    turn[3][3] = sinf(angle);
    turn[3][4] = cosf(angle);
    rig.shoulder_share = 0.0f;
    skin_rig_pose(&rig, turn, hips, plain);
    rig.shoulder_share = 0.5f;
    skin_rig_pose(&rig, turn, hips, shared);
    check("clavicle: with no share the clavicle stays at rest", near(plain[3].r[0], 1.0f) && near(plain[3].r[1], 0.0f) && near(plain[3].r[4], 1.0f));
    /* Half of 80 degrees is 40 degrees: cos(40) on the diagonal and sin(40) off it. */
    check("clavicle: with half the share the clavicle turns 40 degrees",
          near(shared[3].r[0], cosf(angle / 2.0f)) && near(shared[3].r[1], -sinf(angle / 2.0f)) && near(shared[3].r[3], sinf(angle / 2.0f)));
    check("clavicle: the other clavicle has no turn to follow", near(shared[4].r[0], 1.0f) && near(shared[4].r[3], 0.0f));
    check("clavicle: the joint of the upper arm keeps its turn", near(shared[5].r[0], plain[5].r[0]) && near(shared[5].r[3], plain[5].r[3]));
    check("clavicle: the arm pivot moves with the clavicle", distance3(shared[5].t, plain[5].t) > 1e-3f);
    for (k = 11; k < 17; k++)
        check("clavicle: the legs stay", distance3(shared[k].t, plain[k].t) < 1e-6f && near(shared[k].r[0], plain[k].r[0]));
    (void)quarter_cos;
    (void)quarter_sin;
    /* A half turn (the arm straight up and back): the share keeps a turn of the right size, with no NaN. */
    identity_turns(turn);
    turn[3][0] = -1.0f;
    turn[3][4] = -1.0f;
    rig.shoulder_share = 0.5f;
    skin_rig_pose(&rig, turn, hips, shared);
    check("clavicle: a half turn gives a turn of a quarter", near(shared[3].r[0], 0.0f) && near(fabsf(shared[3].r[1]), 1.0f) && shared[3].r[2] == shared[3].r[2]);
}

/* Dual quaternion skinning: the same result as the linear blend for one joint, and a twist that keeps the volume. */
static void turn_z(SkinJoint *joint, float angle, float tx, float ty, float tz)
{
    const float c = cosf(angle), si = sinf(angle);

    memset(joint, 0, sizeof *joint);
    joint->r[0] = c;
    joint->r[1] = -si;
    joint->r[3] = si;
    joint->r[4] = c;
    joint->r[8] = 1.0f;
    joint->t[0] = tx;
    joint->t[1] = ty;
    joint->t[2] = tz;
}

static void test_dual(void)
{
    SkinJoint joints[2];
    const uint8_t one[8] = {1, 0, 0, 0, 255, 0, 0, 0};
    const uint8_t half[8] = {0, 1, 0, 0, 128, 127, 0, 0};
    const float rest[3] = {0.3f, 0.2f, 0.1f};
    float a[3], b[3], na[3], nb[3];
    const float normal[3] = {0.0f, 1.0f, 0.0f};
    float distance;
    int k, close = 1;

    turn_z(&joints[0], 0.0f, 0.0f, 0.0f, 0.0f);
    turn_z(&joints[1], 1.2f, 0.5f, -0.25f, 2.0f);
    skin_apply(joints, one, 1, rest, normal, a, na);
    skin_apply_dual(joints, 2, one, 1, rest, normal, b, nb);
    for (k = 0; k < 3; k++)
        close = close && fabsf(a[k] - b[k]) < 1e-4f && fabsf(na[k] - nb[k]) < 1e-4f;
    check("dual: one joint gives the linear result", close);
    /* A twist of 180 degrees about z between two joints, a point on a circle of radius 1 around the axis. The linear blend of the two halves
     * puts the point on the axis (radius 0). The dual quaternion blend keeps a radius that is near 1. */
    turn_z(&joints[0], 0.0f, 0.0f, 0.0f, 0.0f);
    turn_z(&joints[1], 3.14159265f, 0.0f, 0.0f, 0.0f);
    {
        const float on_circle[3] = {1.0f, 0.0f, 0.0f};

        skin_apply(joints, half, 1, on_circle, NULL, a, NULL);
        skin_apply_dual(joints, 2, half, 1, on_circle, NULL, b, NULL);
        distance = sqrtf(a[0] * a[0] + a[1] * a[1]);
        check("dual: the linear blend collapses at 180 degrees", distance < 0.05f);
        distance = sqrtf(b[0] * b[0] + b[1] * b[1]);
        check("dual: the dual quaternion blend keeps the volume", distance > 0.9f && distance < 1.1f);
    }
    /* Two joints that only shift: the middle. */
    turn_z(&joints[0], 0.0f, 1.0f, 0.0f, 0.0f);
    turn_z(&joints[1], 0.0f, -1.0f, 0.0f, 0.0f);
    skin_apply_dual(joints, 2, half, 1, rest, NULL, b, NULL);
    check("dual: two shifts blend to the middle", fabsf(b[0] - rest[0]) < 0.02f && fabsf(b[1] - rest[1]) < 1e-4f && fabsf(b[2] - rest[2]) < 1e-4f);
    /* A joint number past the count gets no weight: the vertex stays. */
    {
        const uint8_t bad[8] = {9, 0, 0, 0, 255, 0, 0, 0};

        skin_apply_dual(joints, 2, bad, 1, rest, NULL, b, NULL);
        check("dual: a joint past the count leaves the vertex", fabsf(b[0] - rest[0]) < 1e-6f && fabsf(b[1] - rest[1]) < 1e-6f);
    }
}

int main(void)
{
    test_rule();
    test_arms();
    test_clavicle();
    test_dual();
    test_refusals();
    test_normals();
    printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
