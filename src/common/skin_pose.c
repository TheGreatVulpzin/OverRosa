#include "skin_pose.h"

#include <math.h>
#include <string.h>

/* The next bone down a limb, and the bone whose offset a bone with no next bone takes (the hands, the feet and the head). */
static const int8_t next_bone[MEDIA_SKIN_BONES] = {1, 2, -1, 4, 5, -1, 7, 8, -1, 10, 11, -1, 13, 14, -1};
static const int8_t turn_from[MEDIA_SKIN_BONES] = {-1, -1, 1, -1, -1, 4, -1, -1, 7, -1, -1, 10, -1, -1, 13};

/* The direction of each limb in the game at rest: the arms and the legs hang along -y, the spine goes up along +y. */
static void game_direction(int bone, float out[3])
{
    out[0] = 0.0f;
    out[1] = (bone == 0 || bone == 1) ? 1.0f : -1.0f;
    out[2] = 0.0f;
}

static float float_le(const uint8_t *bytes)
{
    uint32_t word = (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
    float value;

    memcpy(&value, &word, sizeof value);
    return value;
}

static uint32_t word_le(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static void mat_identity(float m[9])
{
    memset(m, 0, 9 * sizeof m[0]);
    m[0] = m[4] = m[8] = 1.0f;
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
    float r0 = m[0] * v[0] + m[1] * v[1] + m[2] * v[2];
    float r1 = m[3] * v[0] + m[4] * v[1] + m[5] * v[2];
    float r2 = m[6] * v[0] + m[7] * v[1] + m[8] * v[2];

    out[0] = r0;
    out[1] = r1;
    out[2] = r2;
}

static void mat_transpose(float out[9], const float m[9])
{
    float r[9];
    int i, j;

    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            r[i * 3 + j] = m[j * 3 + i];
    memcpy(out, r, sizeof r);
}

/* The matrix of the quaternion (x, y, z, w). A file may hold a quaternion that is a little off from the unit length (media_check allows
 * 2 percent), so the length is taken out first: a chain of 128 joints must not grow. */
static void mat_from_quat(float m[9], float x, float y, float z, float w)
{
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

static void unit(float v[3])
{
    float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    if (length > 0.0f) {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
}

/* The smallest turn that takes the direction a onto the direction b. */
static void mat_arc(float m[9], const float a_in[3], const float b_in[3])
{
    float a[3] = {a_in[0], a_in[1], a_in[2]}, b[3] = {b_in[0], b_in[1], b_in[2]};
    float v[3], c, k[9], k2[9];
    int i;

    unit(a);
    unit(b);
    c = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    if (c < -0.999999f) {
        /* Opposite directions: a half turn about any axis that is not along a. */
        float axis[3] = {a[1] * 0.0f - a[2] * 0.0f, a[2] * 1.0f - a[0] * 0.0f, a[0] * 0.0f - a[1] * 1.0f};

        if (axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2] < 1e-6f) {
            axis[0] = 0.0f;
            axis[1] = 0.0f;
            axis[2] = 1.0f;
        }
        unit(axis);
        for (i = 0; i < 9; i++)
            m[i] = 2.0f * axis[i / 3] * axis[i % 3] - (i % 4 == 0 ? 1.0f : 0.0f);
        return;
    }
    v[0] = a[1] * b[2] - a[2] * b[1];
    v[1] = a[2] * b[0] - a[0] * b[2];
    v[2] = a[0] * b[1] - a[1] * b[0];
    k[0] = 0.0f;
    k[1] = -v[2];
    k[2] = v[1];
    k[3] = v[2];
    k[4] = 0.0f;
    k[5] = -v[0];
    k[6] = -v[1];
    k[7] = v[0];
    k[8] = 0.0f;
    mat_mul(k2, k, k);
    for (i = 0; i < 9; i++)
        m[i] = (i % 4 == 0 ? 1.0f : 0.0f) + k[i] + k2[i] / (1.0f + c);
}

/* The turn "m" done for the part "share" of the way, by the shortest way. */
static void mat_partial(float out[9], const float m[9], float share)
{
    float w = sqrtf(fmaxf(0.0f, 1.0f + m[0] + m[4] + m[8])) / 2.0f;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float length, half, scale;

    if (w >= 0.1f) {
        x = (m[7] - m[5]) / (4.0f * w);
        y = (m[2] - m[6]) / (4.0f * w);
        z = (m[3] - m[1]) / (4.0f * w);
    }
    /* Near a half turn the trace form loses the axis: take it from the largest diagonal term instead. */
    if (w < 0.1f) {
        const float xx = (m[0] + 1.0f) / 2.0f, yy = (m[4] + 1.0f) / 2.0f, zz = (m[8] + 1.0f) / 2.0f;

        if (xx >= yy && xx >= zz) {
            x = sqrtf(fmaxf(0.0f, xx) / 2.0f);
            y = (m[1] + m[3]) / (4.0f * (x > 1e-6f ? x : 1e-6f));
            z = (m[2] + m[6]) / (4.0f * (x > 1e-6f ? x : 1e-6f));
        } else if (yy >= zz) {
            y = sqrtf(fmaxf(0.0f, yy) / 2.0f);
            x = (m[1] + m[3]) / (4.0f * (y > 1e-6f ? y : 1e-6f));
            z = (m[5] + m[7]) / (4.0f * (y > 1e-6f ? y : 1e-6f));
        } else {
            z = sqrtf(fmaxf(0.0f, zz) / 2.0f);
            x = (m[2] + m[6]) / (4.0f * (z > 1e-6f ? z : 1e-6f));
            y = (m[5] + m[7]) / (4.0f * (z > 1e-6f ? z : 1e-6f));
        }
    }
    if (w < 0.0f) {
        w = -w;
        x = -x;
        y = -y;
        z = -z;
    }
    length = sqrtf(x * x + y * y + z * z);
    if (length < 1e-6f) {
        mat_identity(out);
        return;
    }
    half = atan2f(length, w) * share;
    scale = sinf(half) / length;
    mat_from_quat(out, x * scale, y * scale, z * scale, cosf(half));
}

const char *skin_rig_build(SkinRig *rig, const CsmView *view)
{
    uint32_t j, b;
    int bone_set[MEDIA_SKIN_BONES] = {0};
    int32_t seen = 0;

    if (view == NULL || !view->have_skel || !view->have_skin)
        return "the model has no skeleton or no skin";
    if ((view->bone_mask & ((1u << MEDIA_SKIN_BONES) - 1u)) != (1u << MEDIA_SKIN_BONES) - 1u)
        return "the model does not have the 15 bones of the game";
    memset(rig, 0, sizeof *rig);
    rig->arm_scale[0] = rig->arm_scale[1] = 1.0f;
    rig->clavicle[0] = rig->clavicle[1] = -1;
    rig->joints = view->joints;
    for (b = 0; b < MEDIA_SKIN_BONES; b++)
        rig->joint_of_bone[b] = -1;
    for (j = 0; j < view->joints; j++) {
        const uint8_t *at = view->skel + 4 + (size_t)j * MEDIA_SKIN_JOINT_SIZE;
        uint32_t bone = word_le(at + 4);

        rig->parent[j] = (int32_t)word_le(at);
        rig->bone[j] = -1;
        if (bone < MEDIA_SKIN_BONES && !bone_set[bone]) {
            bone_set[bone] = 1;
            rig->bone[j] = (int32_t)bone;
            rig->joint_of_bone[bone] = (int32_t)j;
            seen++;
        }
        rig->owner[j] = rig->bone[j] >= 0 ? rig->bone[j] : (rig->parent[j] >= 0 ? rig->owner[rig->parent[j]] : -1);
        rig->local_t[j][0] = float_le(at + 8);
        rig->local_t[j][1] = float_le(at + 12);
        rig->local_t[j][2] = float_le(at + 16);
        mat_from_quat(rig->local_r[j], float_le(at + 20), float_le(at + 24), float_le(at + 28), float_le(at + 32));
        if (rig->parent[j] < 0) {
            memcpy(rig->rest_r[j], rig->local_r[j], sizeof rig->rest_r[j]);
            memcpy(rig->rest_t[j], rig->local_t[j], sizeof rig->rest_t[j]);
        } else {
            const int32_t p = rig->parent[j];
            float moved[3];

            mat_mul(rig->rest_r[j], rig->rest_r[p], rig->local_r[j]);
            mat_vec(moved, rig->rest_r[p], rig->local_t[j]);
            rig->rest_t[j][0] = rig->rest_t[p][0] + moved[0];
            rig->rest_t[j][1] = rig->rest_t[p][1] + moved[1];
            rig->rest_t[j][2] = rig->rest_t[p][2] + moved[2];
        }
    }
    if (seen != MEDIA_SKIN_BONES)
        return "the model does not have the 15 bones of the game";
    for (b = 0; b < 2; b++) {
        const int32_t arm = rig->joint_of_bone[b == 0 ? 3 : 6];
        const int32_t up = arm >= 0 ? rig->parent[arm] : -1;

        if (up >= 0 && rig->bone[up] < 0)
            rig->clavicle[b] = up;
    }
    for (b = 0; b < MEDIA_SKIN_BONES; b++) {
        if (next_bone[b] >= 0) {
            const float *here = rig->rest_t[rig->joint_of_bone[b]];
            const float *there = rig->rest_t[rig->joint_of_bone[next_bone[b]]];
            float along[3] = {there[0] - here[0], there[1] - here[1], there[2] - here[2]}, want[3];

            if (along[0] * along[0] + along[1] * along[1] + along[2] * along[2] < 1e-12f)
                return "two joints of a limb stand at one place";
            game_direction((int)b, want);
            mat_arc(rig->offset[b], along, want);
        }
    }
    for (b = 0; b < MEDIA_SKIN_BONES; b++)
        if (turn_from[b] >= 0)
            memcpy(rig->offset[b], rig->offset[turn_from[b]], sizeof rig->offset[b]);
    return NULL;
}

void skin_rig_pose(const SkinRig *rig, const float turn[MEDIA_SKIN_BONES][9], const float hips[3], SkinJoint *out)
{
    float world_r[MEDIA_SKIN_MAX_JOINTS][9];
    float world_t[MEDIA_SKIN_MAX_JOINTS][3];
    float shift[3];
    uint32_t j;
    const int32_t hip_joint = rig->joint_of_bone[0];

    for (j = 0; j < rig->joints; j++) {
        const int32_t p = rig->parent[j];

        if (rig->bone[j] >= 0) {
            float first[9];

            mat_mul(first, turn[rig->bone[j]], rig->offset[rig->bone[j]]);
            mat_mul(world_r[j], first, rig->rest_r[j]);
        } else if (p < 0) {
            memcpy(world_r[j], rig->rest_r[j], sizeof world_r[j]);
        } else {
            mat_mul(world_r[j], world_r[p], rig->local_r[j]);
            if (rig->shoulder_share > 0.0f && (j == (uint32_t)rig->clavicle[0] || j == (uint32_t)rig->clavicle[1])) {
                float part[9], joined[9];

                mat_partial(part, turn[j == (uint32_t)rig->clavicle[0] ? 3 : 6], rig->shoulder_share);
                mat_mul(joined, part, world_r[j]);
                memcpy(world_r[j], joined, sizeof joined);
            }
        }
        if (p < 0) {
            memcpy(world_t[j], rig->rest_t[j], sizeof world_t[j]);
        } else {
            float moved[3];

            mat_vec(moved, world_r[p], rig->local_t[j]);
            world_t[j][0] = world_t[p][0] + moved[0];
            world_t[j][1] = world_t[p][1] + moved[1];
            world_t[j][2] = world_t[p][2] + moved[2];
        }
    }
    /* Only the hips take a place from the game. */
    shift[0] = hips[0] - world_t[hip_joint][0];
    shift[1] = hips[1] - world_t[hip_joint][1];
    shift[2] = hips[2] - world_t[hip_joint][2];
    for (j = 0; j < rig->joints; j++) {
        float back[9], moved[3];

        mat_transpose(back, rig->rest_r[j]);
        mat_mul(out[j].r, world_r[j], back);
        mat_vec(moved, out[j].r, rig->rest_t[j]);
        out[j].t[0] = world_t[j][0] + shift[0] - moved[0];
        out[j].t[1] = world_t[j][1] + shift[1] - moved[1];
        out[j].t[2] = world_t[j][2] + shift[2] - moved[2];
    }
}

void skin_apply(const SkinJoint *joints, const uint8_t *skin, uint32_t count, const float *rest_pos, const float *rest_normal,
                float *out_pos, float *out_normal)
{
    uint32_t v;
    int k;

    for (v = 0; v < count; v++) {
        const uint8_t *entry = skin + (size_t)v * MEDIA_SKIN_VERTEX_SIZE;
        float p[3] = {0.0f, 0.0f, 0.0f}, n[3] = {0.0f, 0.0f, 0.0f};

        for (k = 0; k < 4; k++) {
            const float w = (float)entry[4 + k] * (1.0f / 255.0f);
            const SkinJoint *joint = &joints[entry[k]];
            float moved[3];

            if (entry[4 + k] == 0)
                continue;
            mat_vec(moved, joint->r, rest_pos + v * 3);
            p[0] += (moved[0] + joint->t[0]) * w;
            p[1] += (moved[1] + joint->t[1]) * w;
            p[2] += (moved[2] + joint->t[2]) * w;
            if (rest_normal != NULL) {
                mat_vec(moved, joint->r, rest_normal + v * 3);
                n[0] += moved[0] * w;
                n[1] += moved[1] * w;
                n[2] += moved[2] * w;
            }
        }
        memcpy(out_pos + v * 3, p, sizeof p);
        if (rest_normal != NULL && out_normal != NULL) {
            unit(n);
            memcpy(out_normal + v * 3, n, sizeof n);
        }
    }
}

/* Dual quaternion skinning (Kavan and others, I3D 2007). A joint is a unit quaternion q (w, x, y, z) and a dual part d = 0.5 * (0, t) * q. The
 * vertex blends the dual quaternions with its weights, so a twist keeps the volume where the linear blend collapses ("candy wrapper"). It
 * needs matrices without scale. */
static void quat_from_matrix(const float m[9], float q[4])
{
    const float trace = m[0] + m[4] + m[8];

    if (trace > 0.0f) {
        const float s = sqrtf(trace + 1.0f) * 2.0f;

        q[0] = 0.25f * s;
        q[1] = (m[7] - m[5]) / s;
        q[2] = (m[2] - m[6]) / s;
        q[3] = (m[3] - m[1]) / s;
    } else if (m[0] > m[4] && m[0] > m[8]) {
        const float s = sqrtf(1.0f + m[0] - m[4] - m[8]) * 2.0f;

        q[0] = (m[7] - m[5]) / s;
        q[1] = 0.25f * s;
        q[2] = (m[1] + m[3]) / s;
        q[3] = (m[2] + m[6]) / s;
    } else if (m[4] > m[8]) {
        const float s = sqrtf(1.0f + m[4] - m[0] - m[8]) * 2.0f;

        q[0] = (m[2] - m[6]) / s;
        q[1] = (m[1] + m[3]) / s;
        q[2] = 0.25f * s;
        q[3] = (m[5] + m[7]) / s;
    } else {
        const float s = sqrtf(1.0f + m[8] - m[0] - m[4]) * 2.0f;

        q[0] = (m[3] - m[1]) / s;
        q[1] = (m[2] + m[6]) / s;
        q[2] = (m[5] + m[7]) / s;
        q[3] = 0.25f * s;
    }
}

static void quat_mul(const float a[4], const float b[4], float out[4])
{
    out[0] = a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3];
    out[1] = a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2];
    out[2] = a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1];
    out[3] = a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0];
}

/* Turn the vector v by the unit quaternion q: v + 2 w (u x v) + 2 u x (u x v), with u the vector part of q. */
static void quat_turn(const float q[4], const float v[3], float out[3])
{
    const float cx = q[2] * v[2] - q[3] * v[1], cy = q[3] * v[0] - q[1] * v[2], cz = q[1] * v[1] - q[2] * v[0];

    out[0] = v[0] + 2.0f * (q[0] * cx + q[2] * cz - q[3] * cy);
    out[1] = v[1] + 2.0f * (q[0] * cy + q[3] * cx - q[1] * cz);
    out[2] = v[2] + 2.0f * (q[0] * cz + q[1] * cy - q[2] * cx);
}

void skin_apply_dual(const SkinJoint *joints, uint32_t joint_count, const uint8_t *skin, uint32_t count, const float *rest_pos,
                     const float *rest_normal, float *out_pos, float *out_normal)
{
    float real[MEDIA_SKIN_MAX_JOINTS][4], dual[MEDIA_SKIN_MAX_JOINTS][4];
    uint32_t j, v;
    int k;

    if (joint_count > MEDIA_SKIN_MAX_JOINTS)
        joint_count = MEDIA_SKIN_MAX_JOINTS;
    for (j = 0; j < joint_count; j++) {
        const float shift[4] = {0.0f, joints[j].t[0], joints[j].t[1], joints[j].t[2]};
        float half[4];
        int i;

        quat_from_matrix(joints[j].r, real[j]);
        quat_mul(shift, real[j], half);
        for (i = 0; i < 4; i++)
            dual[j][i] = 0.5f * half[i];
    }
    for (v = 0; v < count; v++) {
        const uint8_t *entry = skin + (size_t)v * MEDIA_SKIN_VERTEX_SIZE;
        float q[4] = {0.0f, 0.0f, 0.0f, 0.0f}, d[4] = {0.0f, 0.0f, 0.0f, 0.0f}, length, conj[4], t4[4], moved[3], first[4];
        int have_first = 0, i;

        for (k = 0; k < 4; k++) {
            const float w = (float)entry[4 + k] * (1.0f / 255.0f);
            float sign = 1.0f;

            if (entry[4 + k] == 0 || entry[k] >= joint_count)
                continue;
            if (!have_first) {
                memcpy(first, real[entry[k]], sizeof first);
                have_first = 1;
            }
            /* q and -q are the same turn: the blend must take the shorter way. */
            if (first[0] * real[entry[k]][0] + first[1] * real[entry[k]][1] + first[2] * real[entry[k]][2] + first[3] * real[entry[k]][3] < 0.0f)
                sign = -1.0f;
            for (i = 0; i < 4; i++) {
                q[i] += sign * w * real[entry[k]][i];
                d[i] += sign * w * dual[entry[k]][i];
            }
        }
        length = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (length < 1e-6f) {
            memcpy(out_pos + v * 3, rest_pos + v * 3, 12);
            if (rest_normal != NULL && out_normal != NULL)
                memcpy(out_normal + v * 3, rest_normal + v * 3, 12);
            continue;
        }
        for (i = 0; i < 4; i++) {
            q[i] /= length;
            d[i] /= length;
        }
        /* The blend of the dual parts is not exactly perpendicular to q, so take the part that is: d - q (q . d). */
        {
            const float dot = q[0] * d[0] + q[1] * d[1] + q[2] * d[2] + q[3] * d[3];

            for (i = 0; i < 4; i++)
                d[i] -= q[i] * dot;
        }
        conj[0] = q[0];
        conj[1] = -q[1];
        conj[2] = -q[2];
        conj[3] = -q[3];
        quat_mul(d, conj, t4);
        quat_turn(q, rest_pos + v * 3, moved);
        out_pos[v * 3] = moved[0] + 2.0f * t4[1];
        out_pos[v * 3 + 1] = moved[1] + 2.0f * t4[2];
        out_pos[v * 3 + 2] = moved[2] + 2.0f * t4[3];
        if (rest_normal != NULL && out_normal != NULL) {
            quat_turn(q, rest_normal + v * 3, moved);
            memcpy(out_normal + v * 3, moved, sizeof moved);
            unit(out_normal + v * 3);
        }
    }
}

/* The bones of the two arms of the game: shoulder, elbow and wrist (the hand bone). */
static const int arm_bones[2][3] = {{3, 4, 5}, {6, 7, 8}};

static float distance3(const float a[3], const float b[3])
{
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

    return sqrtf(x * x + y * y + z * z);
}

/* The arm that owns a bone (0 or 1), or -1. */
static int arm_of_bone(int32_t bone)
{
    if (bone >= 3 && bone <= 5)
        return 0;
    if (bone >= 6 && bone <= 8)
        return 1;
    return -1;
}

void skin_rig_arm_scale(SkinRig *rig)
{
    int side;

    for (side = 0; side < 2; side++) {
        const float *shoulder = rig->rest_t[rig->joint_of_bone[arm_bones[side][0]]];
        const float *elbow = rig->rest_t[rig->joint_of_bone[arm_bones[side][1]]];
        const float *wrist = rig->rest_t[rig->joint_of_bone[arm_bones[side][2]]];
        const float length = distance3(shoulder, elbow) + distance3(elbow, wrist);
        float scale = length > 1e-6f ? SKIN_GAME_ARM_LENGTH / length : 1.0f;

        rig->arm_scale[side] = scale < 0.5f ? 0.5f : (scale > 2.0f ? 2.0f : scale);
        memcpy(rig->arm_pivot[side], shoulder, sizeof rig->arm_pivot[side]);
    }
}

void skin_fit_arm_vertices(const SkinRig *rig, const uint8_t *skin, uint32_t count, float *pos)
{
    uint32_t v;

    for (v = 0; v < count; v++) {
        const uint8_t *entry = skin + (size_t)v * MEDIA_SKIN_VERTEX_SIZE;
        float move[3] = {0.0f, 0.0f, 0.0f};
        int k;

        for (k = 0; k < 4; k++) {
            const unsigned weight = entry[4 + k];
            const uint32_t joint = entry[k];
            int side;

            if (weight == 0 || joint >= rig->joints)
                continue;
            side = arm_of_bone(rig->owner[joint]);
            if (side < 0)
                continue;
            {
                const float share = (float)weight / 255.0f * (rig->arm_scale[side] - 1.0f);
                int c;

                for (c = 0; c < 3; c++)
                    move[c] += share * (pos[(size_t)v * 3 + c] - rig->arm_pivot[side][c]);
            }
        }
        pos[(size_t)v * 3] += move[0];
        pos[(size_t)v * 3 + 1] += move[1];
        pos[(size_t)v * 3 + 2] += move[2];
    }
}

void skin_rig_arm_apply(SkinRig *rig)
{
    uint32_t j;

    for (j = 0; j < rig->joints; j++) {
        const int side = arm_of_bone(rig->owner[j]);

        if (side >= 0) {
            int c;

            for (c = 0; c < 3; c++)
                rig->rest_t[j][c] = rig->arm_pivot[side][c] + rig->arm_scale[side] * (rig->rest_t[j][c] - rig->arm_pivot[side][c]);
        }
    }
    for (j = 0; j < rig->joints; j++) {
        const int32_t p = rig->parent[j];

        if (p >= 0) {
            float back[9], diff[3];

            mat_transpose(back, rig->rest_r[p]);
            diff[0] = rig->rest_t[j][0] - rig->rest_t[p][0];
            diff[1] = rig->rest_t[j][1] - rig->rest_t[p][1];
            diff[2] = rig->rest_t[j][2] - rig->rest_t[p][2];
            mat_vec(rig->local_t[j], back, diff);
        } else {
            memcpy(rig->local_t[j], rig->rest_t[j], sizeof rig->local_t[j]);
        }
    }
}

void skin_joint_place(const SkinRig *rig, const SkinJoint *joints, uint32_t joint, float out[3])
{
    mat_vec(out, joints[joint].r, rig->rest_t[joint]);
    out[0] += joints[joint].t[0];
    out[1] += joints[joint].t[1];
    out[2] += joints[joint].t[2];
}
