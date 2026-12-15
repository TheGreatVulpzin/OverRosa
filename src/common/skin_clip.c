/* The clips of a skinned model. See skin_clip.h. */
#include "skin_clip.h"

#include <math.h>
#include <string.h>

static uint32_t word_le(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static float float_le(const uint8_t *bytes)
{
    const uint32_t bits = word_le(bytes);
    float value;

    memcpy(&value, &bits, 4);
    return value;
}

static void mat_from_quat(float m[9], const float q[4])
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    const float length = sqrtf(x * x + y * y + z * z + w * w);

    if (length > 0.0f) {
        x /= length;
        y /= length;
        z /= length;
        w /= length;
    } else {
        x = y = z = 0.0f;
        w = 1.0f;
    }
    m[0] = 1 - 2 * (y * y + z * z);
    m[1] = 2 * (x * y - z * w);
    m[2] = 2 * (x * z + y * w);
    m[3] = 2 * (x * y + z * w);
    m[4] = 1 - 2 * (x * x + z * z);
    m[5] = 2 * (y * z - x * w);
    m[6] = 2 * (x * z - y * w);
    m[7] = 2 * (y * z + x * w);
    m[8] = 1 - 2 * (x * x + y * y);
}

static void mat_mul(float out[9], const float a[9], const float b[9])
{
    float r[9];
    int i, j, k;

    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) {
            float sum = 0.0f;

            for (k = 0; k < 3; k++)
                sum += a[i * 3 + k] * b[k * 3 + j];
            r[i * 3 + j] = sum;
        }
    memcpy(out, r, sizeof r);
}

static void mat_vec(float out[3], const float m[9], const float v[3])
{
    out[0] = m[0] * v[0] + m[1] * v[1] + m[2] * v[2];
    out[1] = m[3] * v[0] + m[4] * v[1] + m[5] * v[2];
    out[2] = m[6] * v[0] + m[7] * v[1] + m[8] * v[2];
}

const char *skin_skeleton_build(SkinSkeleton *skeleton, const CsmView *view)
{
    uint32_t j;

    if (skeleton == NULL || view == NULL || !view->have_skel || view->joints == 0 || view->joints > MEDIA_SKIN_MAX_JOINTS)
        return "the model has no skeleton";
    memset(skeleton, 0, sizeof *skeleton);
    skeleton->joints = view->joints;
    for (j = 0; j < view->joints; j++) {
        const uint8_t *at = view->skel + 4 + (size_t)j * MEDIA_SKIN_JOINT_SIZE;
        float local_r[9], moved[3];
        int k;

        skeleton->parent[j] = (int32_t)word_le(at);
        for (k = 0; k < 3; k++)
            skeleton->local_t[j][k] = float_le(at + 8 + 4 * k);
        for (k = 0; k < 4; k++)
            skeleton->local_q[j][k] = float_le(at + 20 + 4 * k);
        mat_from_quat(local_r, skeleton->local_q[j]);
        if (skeleton->parent[j] < 0) {
            memcpy(skeleton->rest_r[j], local_r, sizeof local_r);
            memcpy(skeleton->rest_t[j], skeleton->local_t[j], sizeof skeleton->rest_t[j]);
        } else {
            const int32_t p = skeleton->parent[j];

            mat_mul(skeleton->rest_r[j], skeleton->rest_r[p], local_r);
            mat_vec(moved, skeleton->rest_r[p], skeleton->local_t[j]);
            for (k = 0; k < 3; k++)
                skeleton->rest_t[j][k] = skeleton->rest_t[p][k] + moved[k];
        }
    }
    return NULL;
}

/* The start of clip number "clip" in the CLIP chunk, or NULL. */
static const uint8_t *clip_at(const CsmView *view, int clip)
{
    const uint8_t *at;
    uint32_t c, t;

    if (view == NULL || !view->have_clip || clip < 0 || (uint32_t)clip >= view->clips)
        return NULL;
    at = view->clip + 4;
    for (c = 0; c < (uint32_t)clip; c++) {
        const uint32_t tracks = word_le(at + MEDIA_CLIP_NAME_SIZE + 4);

        at += MEDIA_CLIP_NAME_SIZE + 8;
        for (t = 0; t < tracks; t++) {
            const uint32_t rot = word_le(at + 4), pos = word_le(at + 8);

            at += 12 + (size_t)rot * 20 + (size_t)pos * 16;
        }
    }
    return at;
}

int skin_clip_find(const CsmView *view, const char *name)
{
    uint32_t c;
    char padded[MEDIA_CLIP_NAME_SIZE];

    if (view == NULL || name == NULL || strlen(name) >= MEDIA_CLIP_NAME_SIZE)
        return -1;
    memset(padded, 0, sizeof padded);
    memcpy(padded, name, strlen(name));
    for (c = 0; c < view->clips; c++) {
        const uint8_t *at = clip_at(view, (int)c);

        if (at != NULL && memcmp(at, padded, sizeof padded) == 0)
            return (int)c;
    }
    return -1;
}

float skin_clip_length(const CsmView *view, int clip)
{
    const uint8_t *at = clip_at(view, clip);

    return at != NULL ? float_le(at + MEDIA_CLIP_NAME_SIZE) : 0.0f;
}

/* Spherical interpolation between two unit quaternions, by the short way. */
static void slerp(const float a[4], const float b[4], float f, float out[4])
{
    float bb[4], dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], scale_a, scale_b, length;
    int i;

    for (i = 0; i < 4; i++)
        bb[i] = dot < 0.0f ? -b[i] : b[i];
    dot = dot < 0.0f ? -dot : dot;
    if (dot > 0.9995f) {
        scale_a = 1.0f - f;
        scale_b = f;
    } else {
        const float angle = acosf(dot), s = sinf(angle);

        scale_a = sinf((1.0f - f) * angle) / s;
        scale_b = sinf(f * angle) / s;
    }
    for (i = 0; i < 4; i++)
        out[i] = scale_a * a[i] + scale_b * bb[i];
    length = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    if (length > 0.0f)
        for (i = 0; i < 4; i++)
            out[i] /= length;
}

/* The two keys around a time and the share between them: the keys start at "keys" and have "stride" bytes. Return the index of the key before. */
static uint32_t find_keys(const uint8_t *keys, uint32_t count, size_t stride, float time, float *share)
{
    uint32_t i;

    if (time <= float_le(keys)) {
        *share = 0.0f;
        return 0;
    }
    for (i = 0; i + 1 < count; i++) {
        const float t0 = float_le(keys + i * stride), t1 = float_le(keys + (i + 1) * stride);

        if (time < t1) {
            *share = t1 > t0 ? (time - t0) / (t1 - t0) : 0.0f;
            return i;
        }
    }
    *share = 0.0f;
    return count - 1;
}

int skin_clip_pose(const SkinSkeleton *skeleton, const CsmView *view, int clip, float time, int loop, SkinJoint *out)
{
    const uint8_t *at = clip_at(view, clip);
    float length, rot[MEDIA_SKIN_MAX_JOINTS][4], pos[MEDIA_SKIN_MAX_JOINTS][3], world_r[MEDIA_SKIN_MAX_JOINTS][9],
        world_t[MEDIA_SKIN_MAX_JOINTS][3];
    uint32_t tracks, t, j;

    if (at == NULL || skeleton == NULL || out == NULL || skeleton->joints != view->joints)
        return 0;
    length = float_le(at + MEDIA_CLIP_NAME_SIZE);
    tracks = word_le(at + MEDIA_CLIP_NAME_SIZE + 4);
    if (!(time == time))
        time = 0.0f;
    if (loop)
        time = time - length * floorf(time / length);
    else
        time = time < 0.0f ? 0.0f : (time > length ? length : time);
    for (j = 0; j < skeleton->joints; j++) {
        memcpy(rot[j], skeleton->local_q[j], sizeof rot[j]);
        memcpy(pos[j], skeleton->local_t[j], sizeof pos[j]);
    }
    at += MEDIA_CLIP_NAME_SIZE + 8;
    for (t = 0; t < tracks; t++) {
        const uint32_t joint = word_le(at), rot_keys = word_le(at + 4), pos_keys = word_le(at + 8);
        const uint8_t *rk = at + 12, *pk = at + 12 + (size_t)rot_keys * 20;
        float share;
        uint32_t i;
        int k;

        if (rot_keys > 0) {
            float a[4], b[4];

            i = find_keys(rk, rot_keys, 20, time, &share);
            for (k = 0; k < 4; k++)
                a[k] = float_le(rk + i * 20 + 4 + 4 * k);
            if (share > 0.0f && i + 1 < rot_keys) {
                for (k = 0; k < 4; k++)
                    b[k] = float_le(rk + (i + 1) * 20 + 4 + 4 * k);
                slerp(a, b, share, rot[joint]);
            } else {
                memcpy(rot[joint], a, sizeof a);
            }
        }
        if (pos_keys > 0) {
            i = find_keys(pk, pos_keys, 16, time, &share);
            for (k = 0; k < 3; k++) {
                const float a = float_le(pk + i * 16 + 4 + 4 * k);
                const float b = share > 0.0f && i + 1 < pos_keys ? float_le(pk + (i + 1) * 16 + 4 + 4 * k) : a;

                pos[joint][k] = a + (b - a) * share;
            }
        }
        at += 12 + (size_t)rot_keys * 20 + (size_t)pos_keys * 16;
    }
    for (j = 0; j < skeleton->joints; j++) {
        float local_r[9], moved[3], inverse[9], placed[3];
        int k, p = skeleton->parent[j];

        mat_from_quat(local_r, rot[j]);
        if (p < 0) {
            memcpy(world_r[j], local_r, sizeof local_r);
            memcpy(world_t[j], pos[j], sizeof world_t[j]);
        } else {
            mat_mul(world_r[j], world_r[p], local_r);
            mat_vec(moved, world_r[p], pos[j]);
            for (k = 0; k < 3; k++)
                world_t[j][k] = world_t[p][k] + moved[k];
        }
        /* The matrix from rest to the pose: r = pose * transpose(rest), t = pose place - r * rest place. */
        for (k = 0; k < 9; k++)
            inverse[k] = skeleton->rest_r[j][(k % 3) * 3 + k / 3];
        mat_mul(out[j].r, world_r[j], inverse);
        mat_vec(placed, out[j].r, skeleton->rest_t[j]);
        for (k = 0; k < 3; k++)
            out[j].t[k] = world_t[j][k] - placed[k];
    }
    return 1;
}
