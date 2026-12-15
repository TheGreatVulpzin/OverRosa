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

/* Build the model. joints is how many of the 17 to write (the first ones). Every vertex stands on its joint and has all its weight on it. */
static size_t build(uint32_t joints, int bones)
{
    size_t at = 8, i;
    uint32_t j;

    memset(file, 0, sizeof file);
    memcpy(file, "CSMo", 4);
    put_le(file + 4, 2);
    at = chunk(file, at, "VERT", joints * 12);
    for (j = 0; j < joints; j++)
        for (i = 0; i < 3; i++)
            put_float(file + at + j * 12 + i * 4, world_of[j][i]);
    at += joints * 12;
    at = chunk(file, at, "TRIS", 12);
    at += 12;
    at = chunk(file, at, "SKEL", 4 + joints * 36);
    put_le(file + at, joints);
    for (j = 0; j < joints; j++) {
        uint8_t *record = file + at + 4 + j * 36;
        const int p = parent_of[j];

        put_le(record, (uint32_t)p);
        put_le(record + 4, (j < 15 && (int)j < bones) ? j : NO_BONE);
        for (i = 0; i < 3; i++)
            put_float(record + 8 + i * 4, p < 0 ? world_of[j][i] : world_of[j][i] - world_of[p][i]);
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

int main(void)
{
    test_rule();
    test_refusals();
    test_normals();
    printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
