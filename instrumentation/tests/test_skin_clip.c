/* Test of the clip sampler of src/common/skin_clip.c. It builds a model in memory with a root joint and a child above it, and two clips: "spin"
 * turns the root by 90 degrees about z in one second, "move" lifts the root by 2 units in z. It needs no game file and no window. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "media_check.h"
#include "skin_clip.h"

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

/* Three vertices (the second joint holds all of them), one triangle, two joints, and the clips. */
static void make_model(int bad_clip_name)
{
    size_t p = 8, i, q;
    uint8_t *c;
    const float s = 0.70710678f;

    memset(file, 0, sizeof file);
    memcpy(file, "CSMo", 4);
    put_le(file + 4, 2);
    p = chunk(file, p, "VERT", 36);
    for (i = 0; i < 9; i++)
        put_f32(file + p + i * 4, i == 1 ? 2.0f : (float)(i % 3) * 0.1f);
    p += 36;
    p = chunk(file, p, "TRIS", 12);
    put_le(file + p, 0);
    put_le(file + p + 4, 1);
    put_le(file + p + 8, 2);
    p += 12;
    p = chunk(file, p, "SKEL", 4 + 2 * 36);
    put_le(file + p, 2);
    put_joint(file + p + 4, -1, 0xffffffffu, 0.0f, 0.0f, 0.0f);
    put_joint(file + p + 40, 0, 0xffffffffu, 0.0f, 1.0f, 0.0f);
    p += 4 + 72;
    p = chunk(file, p, "SKIN", 24);
    for (i = 0; i < 3; i++) {
        file[p + i * 8] = 1;
        file[p + i * 8 + 4] = 255;
    }
    p += 24;
    {
        /* clip "spin": one track, the root, two rotation keys. clip "move": one track, the root, two position keys. */
        const size_t spin = 16 + 8 + 12 + 2 * 20, move = 16 + 8 + 12 + 2 * 16;

        p = chunk(file, p, "CLIP", (uint32_t)(4 + spin + move));
        c = file + p;
        put_le(c, 2);
        q = 4;
        memcpy(c + q, bad_clip_name ? "Spin" : "spin", 4);
        put_f32(c + q + 16, 1.0f);
        put_le(c + q + 20, 1);
        put_le(c + q + 24, 0);
        put_le(c + q + 28, 2);
        put_le(c + q + 32, 0);
        q += 36;
        put_f32(c + q, 0.0f);
        put_f32(c + q + 4, 0.0f);
        put_f32(c + q + 8, 0.0f);
        put_f32(c + q + 12, 0.0f);
        put_f32(c + q + 16, 1.0f);
        put_f32(c + q + 20, 1.0f);
        put_f32(c + q + 24, 0.0f);
        put_f32(c + q + 28, 0.0f);
        put_f32(c + q + 32, s);
        put_f32(c + q + 36, s);
        q += 40;
        memcpy(c + q, "move", 4);
        put_f32(c + q + 16, 2.0f);
        put_le(c + q + 20, 1);
        put_le(c + q + 24, 0);
        put_le(c + q + 28, 0);
        put_le(c + q + 32, 2);
        q += 36;
        put_f32(c + q, 0.0f);
        put_f32(c + q + 16, 2.0f);
        put_f32(c + q + 28, 2.0f);
        p += 4 + spin + move;
    }
    file_size = p;
}

static int near(float a, float b)
{
    return fabsf(a - b) < 1e-3f;
}

static void test_clips(void)
{
    CsmView view;
    SkinSkeleton skeleton;
    SkinJoint pose[2];
    float out[3], normal[3];
    const float rest[3] = {0.0f, 2.0f, 0.0f}, up[3] = {0.0f, 1.0f, 0.0f};
    const uint8_t skin[8] = {1, 0, 0, 0, 255, 0, 0, 0};
    int spin, move;

    make_model(0);
    check("the model is good", media_check_csm(file, file_size, &view) == NULL && view.clips == 2);
    check("the skeleton", skin_skeleton_build(&skeleton, &view) == NULL && skeleton.joints == 2 && near(skeleton.rest_t[1][1], 1.0f));
    spin = skin_clip_find(&view, "spin");
    move = skin_clip_find(&view, "move");
    check("find by name", spin == 0 && move == 1 && skin_clip_find(&view, "none") == -1 && skin_clip_find(&view, NULL) == -1 &&
                              skin_clip_find(&view, "a_name_that_is_too_long") == -1);
    check("the length", near(skin_clip_length(&view, spin), 1.0f) && near(skin_clip_length(&view, move), 2.0f) && skin_clip_length(&view, 5) == 0.0f);

    check("pose at the start is the rest pose", skin_clip_pose(&skeleton, &view, spin, 0.0f, 0, pose));
    skin_apply(pose, skin, 1, rest, up, out, normal);
    check("spin 0: the vertex stays", near(out[0], 0.0f) && near(out[1], 2.0f) && near(out[2], 0.0f));
    skin_clip_pose(&skeleton, &view, spin, 0.5f, 0, pose);
    skin_apply(pose, skin, 1, rest, up, out, normal);
    check("spin 0.5: 45 degrees about z", near(out[0], -sqrtf(2.0f)) && near(out[1], sqrtf(2.0f)) && near(out[2], 0.0f));
    check("spin 0.5: the normal turns too", near(normal[0], -0.70710678f) && near(normal[1], 0.70710678f));
    skin_clip_pose(&skeleton, &view, spin, 1.0f, 0, pose);
    skin_apply(pose, skin, 1, rest, up, out, normal);
    check("spin 1: 90 degrees", near(out[0], -2.0f) && near(out[1], 0.0f));
    skin_clip_pose(&skeleton, &view, spin, 5.0f, 0, pose);
    skin_apply(pose, skin, 1, rest, up, out, normal);
    check("spin 5, no loop: it holds the last key", near(out[0], -2.0f) && near(out[1], 0.0f));
    skin_clip_pose(&skeleton, &view, spin, 1.5f, 1, pose);
    skin_apply(pose, skin, 1, rest, up, out, normal);
    check("spin 1.5, loop: the same as 0.5", near(out[0], -sqrtf(2.0f)) && near(out[1], sqrtf(2.0f)));
    skin_clip_pose(&skeleton, &view, spin, -0.5f, 1, pose);
    skin_apply(pose, skin, 1, rest, up, out, normal);
    check("spin -0.5, loop: the same as 0.5", near(out[0], -sqrtf(2.0f)) && near(out[1], sqrtf(2.0f)));
    skin_clip_pose(&skeleton, &view, spin, -3.0f, 0, pose);
    skin_apply(pose, skin, 1, rest, up, out, normal);
    check("a time before the start holds the first key", near(out[0], 0.0f) && near(out[1], 2.0f));

    skin_clip_pose(&skeleton, &view, move, 1.0f, 0, pose);
    skin_apply(pose, skin, 1, rest, up, out, normal);
    check("move 1: half way up", near(out[0], 0.0f) && near(out[1], 2.0f) && near(out[2], 1.0f));
    skin_clip_pose(&skeleton, &view, move, 2.0f, 0, pose);
    skin_apply(pose, skin, 1, rest, up, out, normal);
    check("move 2: all the way", near(out[2], 2.0f));

    check("a clip number that is wrong", !skin_clip_pose(&skeleton, &view, 2, 0.0f, 0, pose) && !skin_clip_pose(&skeleton, &view, -1, 0.0f, 0, pose));
    {
        uint32_t bits = 0x7fc00000u;
        float not_a_number;

        memcpy(&not_a_number, &bits, 4);
        check("a time that is not a number", skin_clip_pose(&skeleton, &view, spin, not_a_number, 0, pose));
    }
    check("the check refuses a bad name", (make_model(1), media_check_csm(file, file_size, NULL) != NULL));
    check("a model with no skeleton", skin_skeleton_build(&skeleton, &(CsmView){0}) != NULL && skin_skeleton_build(&skeleton, NULL) != NULL);
}

int main(void)
{
    test_clips();
    printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
