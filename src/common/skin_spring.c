/* Spring bones. See skin_spring.h. */
#include "skin_spring.h"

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

static void mat_vec(float out[3], const float m[9], const float v[3])
{
    out[0] = m[0] * v[0] + m[1] * v[1] + m[2] * v[2];
    out[1] = m[3] * v[0] + m[4] * v[1] + m[5] * v[2];
    out[2] = m[6] * v[0] + m[7] * v[1] + m[8] * v[2];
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

static int finite3(const float v[3])
{
    return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

static float length3(const float v[3])
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

/* The turn that takes the unit vector a to the unit vector b by the shortest way. */
static void turn_between(float m[9], const float a[3], const float b[3])
{
    const float c = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    float v[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};

    if (c < -0.9999f) {
        /* The two vectors are opposite: turn half a circle about any axis at a right angle to a. */
        float axis[3];
        float n;

        if (fabsf(a[0]) < 0.9f) {
            axis[0] = 0.0f;
            axis[1] = -a[2];
            axis[2] = a[1];
        } else {
            axis[0] = a[2];
            axis[1] = 0.0f;
            axis[2] = -a[0];
        }
        n = length3(axis);
        axis[0] /= n;
        axis[1] /= n;
        axis[2] /= n;
        m[0] = 2 * axis[0] * axis[0] - 1;
        m[1] = 2 * axis[0] * axis[1];
        m[2] = 2 * axis[0] * axis[2];
        m[3] = 2 * axis[1] * axis[0];
        m[4] = 2 * axis[1] * axis[1] - 1;
        m[5] = 2 * axis[1] * axis[2];
        m[6] = 2 * axis[2] * axis[0];
        m[7] = 2 * axis[2] * axis[1];
        m[8] = 2 * axis[2] * axis[2] - 1;
        return;
    }
    {
        /* Rodrigues: R = I + [v] + [v]^2 / (1 + c). */
        const float k = 1.0f / (1.0f + c);

        m[0] = 1.0f + k * (-v[2] * v[2] - v[1] * v[1]);
        m[1] = -v[2] + k * (v[0] * v[1]);
        m[2] = v[1] + k * (v[0] * v[2]);
        m[3] = v[2] + k * (v[0] * v[1]);
        m[4] = 1.0f + k * (-v[2] * v[2] - v[0] * v[0]);
        m[5] = -v[0] + k * (v[1] * v[2]);
        m[6] = -v[1] + k * (v[0] * v[2]);
        m[7] = v[0] + k * (v[1] * v[2]);
        m[8] = 1.0f + k * (-v[1] * v[1] - v[0] * v[0]);
    }
}

void skin_spring_reset(SpringState *state)
{
    state->ready = 0;
}

/* The chain is at rest: each joint is where the pivot turn puts it. */
static void place_at_rest(SpringState *state, int chain, const SkinSkeleton *skeleton, const uint32_t *ids, uint32_t n, const SkinJoint *pose)
{
    float pivot[3];
    uint32_t i;

    mat_vec(pivot, pose[ids[0]].r, skeleton->rest_t[ids[0]]);
    for (i = 0; i < 3; i++)
        pivot[i] += pose[ids[0]].t[i];
    for (i = 0; i < n; i++) {
        float d[3], turned[3];
        int k;

        for (k = 0; k < 3; k++)
            d[k] = skeleton->rest_t[ids[i]][k] - skeleton->rest_t[ids[0]][k];
        mat_vec(turned, pose[ids[0]].r, d);
        for (k = 0; k < 3; k++) {
            state->cur[chain][i][k] = pivot[k] + turned[k];
            state->prev[chain][i][k] = pivot[k] + turned[k];
        }
    }
}

int skin_spring_step(SpringState *state, const SkinSkeleton *skeleton, const CsmView *view, const SkinJoint *pose, float dt, const float *shift,
                     const float down[3], SkinJoint *out)
{
    const uint8_t *at;
    uint32_t chains, c;
    int run = 1;
    /* A step of no time keeps the places (the same frame can ask twice). */

    if (out != pose)
        memcpy(out, pose, (size_t)skeleton->joints * sizeof *out);
    if (!view->have_spring)
        return 0;
    if (!(dt > 0.0f) || !isfinite(dt))
        dt = 0.0f;
    if (dt > SPRING_MAX_STEP)
        dt = SPRING_MAX_STEP;
    at = view->spring + 4;
    chains = word_le(view->spring);
    for (c = 0; c < chains; c++) {
        const uint32_t n = word_le(at);
        const float stiffness = float_le(at + 4), drag = float_le(at + 8), gravity = float_le(at + 12);
        uint32_t ids[MEDIA_SPRG_MAX_JOINTS], i;
        float pivot[3], hold[9];
        int k, reset = !state->ready;

        for (i = 0; i < n; i++)
            ids[i] = word_le(at + 16 + i * 4);
        at += 16 + (size_t)n * 4;
        /* A model that was checked keeps n at 16 or fewer, but a caller can pass a view that was not. */
        if (n > MEDIA_SPRG_MAX_JOINTS || c >= MEDIA_SPRG_MAX_CHAINS)
            return run;
        mat_vec(pivot, pose[ids[0]].r, skeleton->rest_t[ids[0]]);
        for (k = 0; k < 3; k++)
            pivot[k] += pose[ids[0]].t[k];
        if (!finite3(pivot))
            continue;
        if (!reset) {
            float d[3];

            if (shift != NULL)
                for (i = 0; i < n; i++)
                    for (k = 0; k < 3; k++) {
                        state->cur[c][i][k] += shift[k];
                        state->prev[c][i][k] += shift[k];
                    }
            for (k = 0; k < 3; k++)
                d[k] = pivot[k] - state->cur[c][0][k];
            if (!finite3(d) || length3(d) > SPRING_MAX_JUMP)
                reset = 1;
            for (i = 1; i < n && !reset; i++)
                if (!finite3(state->cur[c][i]) || !finite3(state->prev[c][i]))
                    reset = 1;
        }
        if (reset)
            place_at_rest(state, (int)c, skeleton, ids, n, pose);
        memcpy(hold, pose[ids[0]].r, sizeof hold);
        for (k = 0; k < 3; k++) {
            state->cur[c][0][k] = pivot[k];
            state->prev[c][0][k] = pivot[k];
        }
        for (i = 1; i < n; i++) {
            float segment[3], dir[3], next[3], to[3], align[9], frame[9], length, drop;

            for (k = 0; k < 3; k++)
                segment[k] = skeleton->rest_t[ids[i]][k] - skeleton->rest_t[ids[i - 1]][k];
            length = length3(segment);
            if (length < 1.0e-6f) {
                memcpy(next, state->cur[c][i], sizeof next);
                memcpy(frame, hold, sizeof frame);
            } else {
                mat_vec(dir, hold, segment);
                drop = gravity * dt * dt;
                for (k = 0; k < 3; k++)
                    next[k] = state->cur[c][i][k] + (state->cur[c][i][k] - state->prev[c][i][k]) * (dt > 0.0f ? 1.0f - drag : 0.0f) +
                              dir[k] / length * stiffness * dt + down[k] * drop;
                for (k = 0; k < 3; k++)
                    to[k] = next[k] - state->cur[c][i - 1][k];
                {
                    const float reach = length3(to);

                    if (!(reach > 1.0e-6f)) {
                        for (k = 0; k < 3; k++)
                            to[k] = dir[k] / length;
                    } else {
                        for (k = 0; k < 3; k++)
                            to[k] /= reach;
                    }
                }
                for (k = 0; k < 3; k++) {
                    next[k] = state->cur[c][i - 1][k] + to[k] * length;
                    dir[k] /= length;
                }
                turn_between(align, dir, to);
                mat_mul(frame, align, hold);
            }
            memcpy(state->prev[c][i], state->cur[c][i], sizeof next);
            memcpy(state->cur[c][i], next, sizeof next);
            memcpy(out[ids[i]].r, frame, sizeof frame);
            mat_vec(to, frame, skeleton->rest_t[ids[i]]);
            for (k = 0; k < 3; k++)
                out[ids[i]].t[k] = next[k] - to[k];
            memcpy(hold, frame, sizeof hold);
        }
    }
    state->ready = 1;
    return run;
}
