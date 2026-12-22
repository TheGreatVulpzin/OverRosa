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
    memset(state, 0, sizeof *state);
}

static float cut(float value, float high)
{
    return value >= 0.0f && value <= high ? value : (value > high ? high : 0.0f);
}

void skin_spring_tune(SpringState *state, unsigned mask, float stiffness, float drag, float gravity)
{
    state->tune_mask = mask & 7u;
    state->tune[0] = cut(stiffness, 4.0f);
    state->tune[1] = cut(drag, 1.0f);
    state->tune[2] = cut(gravity, 20.0f);
}

void skin_spring_floor(SpringState *state, int has_floor, float floor_height)
{
    state->has_floor = has_floor && isfinite(floor_height);
    state->floor = state->has_floor ? floor_height : 0.0f;
}

/* The point of the segment from a to b that is nearest to the point c, as a part t from 0 to 1 of the way from a to b. */
static float nearest_on_segment(const float a[3], const float b[3], const float c[3], float q[3])
{
    const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float len2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    float t = len2 > 1.0e-12f ? ((c[0] - a[0]) * d[0] + (c[1] - a[1]) * d[1] + (c[2] - a[2]) * d[2]) / len2 : 0.0f;

    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    q[0] = a[0] + d[0] * t;
    q[1] = a[1] + d[1] * t;
    q[2] = a[2] + d[2] * t;
    return t;
}

/* Push a place out of the spheres of the chain (the bits of mask, each with its radius in radii) and above the floor. Return 1 when it moved. The segment
 * from anchor (the joint before) to the place is a capsule: when its middle goes into a sphere (and the sphere is not in skip_segment), the end is moved so
 * that the segment is out. A place at the start of the segment does not move, so the push is larger when the touch is near the anchor, and it is
 * limited at the part SPRING_SEGMENT_MIN of the segment. */
static int collide(const SpringState *state, const float (*spheres)[4], const float *radii, uint32_t mask, uint32_t count, float p[3], const float before[3],
                   const float anchor[3], uint32_t skip_segment)
{
    uint32_t s;
    int moved = 0;

    for (s = 0; s < count; s++) {
        float d[3], dist, radius;

        if (!((mask >> s) & 1u))
            continue;
        radius = radii[s];
        d[0] = p[0] - spheres[s][0];
        d[1] = p[1] - spheres[s][1];
        d[2] = p[2] - spheres[s][2];
        dist = length3(d);
        if (dist < radius) {
            if (dist < radius * 0.25f) {
                /* Near the center the direction out is not stable. The side where the joint was before the step is the side that it came from. */
                d[0] = before[0] - spheres[s][0];
                d[1] = before[1] - spheres[s][1];
                d[2] = before[2] - spheres[s][2];
                dist = length3(d);
                if (dist < 1.0e-6f) {
                    d[0] = 0.0f;
                    d[1] = 1.0f;
                    d[2] = 0.0f;
                    dist = 1.0f;
                }
            }
            p[0] = spheres[s][0] + d[0] / dist * radius;
            p[1] = spheres[s][1] + d[1] / dist * radius;
            p[2] = spheres[s][2] + d[2] / dist * radius;
            moved = 1;
        }
        if (anchor != NULL && !((skip_segment >> s) & 1u)) {
            /* The sphere keeps the whole segment out, with the radius of the sphere and the thickness (the radius of a joint that started inside is not used). */
            const float full = spheres[s][3] + SPRING_THICKNESS;
            float q[3], n[3], gap, t;

            t = nearest_on_segment(anchor, p, spheres[s], q);
            n[0] = q[0] - spheres[s][0];
            n[1] = q[1] - spheres[s][1];
            n[2] = q[2] - spheres[s][2];
            gap = length3(n);
            if (gap < full && t >= SPRING_SEGMENT_MIN) {
                if (gap < 1.0e-5f) {
                    /* The segment goes through the middle: push to the side where the end was before the step. */
                    n[0] = before[0] - spheres[s][0];
                    n[1] = before[1] - spheres[s][1];
                    n[2] = before[2] - spheres[s][2];
                    gap = length3(n);
                    if (gap < 1.0e-6f) {
                        n[0] = 0.0f;
                        n[1] = 1.0f;
                        n[2] = 0.0f;
                        gap = 1.0f;
                    }
                    q[0] = spheres[s][0];
                    q[1] = spheres[s][1];
                    q[2] = spheres[s][2];
                    gap = 0.0f;
                    {
                        const float len = length3(n);

                        n[0] /= len;
                        n[1] /= len;
                        n[2] /= len;
                    }
                } else {
                    n[0] /= gap;
                    n[1] /= gap;
                    n[2] /= gap;
                }
                p[0] += n[0] * (full - gap) / t;
                p[1] += n[1] * (full - gap) / t;
                p[2] += n[2] * (full - gap) / t;
                moved = 1;
            }
        }
    }
    if (state->has_floor && p[1] < state->floor + SPRING_THICKNESS) {
        p[1] = state->floor + SPRING_THICKNESS;
        moved = 1;
    }
    return moved;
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

/* The cosine of the largest turn of chain c: the number in the chunk SPLM, or the default when the chunk is not there or says 0. */
static float chain_limit_cos(const CsmView *view, uint32_t c)
{
    float degrees = 0.0f;

    if (view->have_spring_limit && view->spring_limit != NULL) {
        const uint8_t *at = view->spring_limit + 4 + (size_t)c * 4;
        uint32_t bits = (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;

        memcpy(&degrees, &bits, 4);
    }
    if (!(degrees >= MEDIA_SPLM_MIN_DEGREES && degrees <= MEDIA_SPLM_MAX_DEGREES))
        return SPRING_MAX_TURN_COS;
    return cosf(degrees * 3.14159265f / 180.0f);
}

int skin_spring_step(SpringState *state, const SkinSkeleton *skeleton, const CsmView *view, const SkinJoint *pose, float dt, const float *shift,
                     const float down[3], SkinJoint *out)
{
    const uint8_t *at;
    uint32_t chains, c;
    int run = 1, passes = 0, frozen;
    float h, spheres[MEDIA_SPRG_MAX_COLLIDERS][4], sphere_rest[MEDIA_SPRG_MAX_COLLIDERS][3];
    uint32_t sphere_count = 0, scan;
    const uint8_t *tail;

    if (out != pose)
        memcpy(out, pose, (size_t)skeleton->joints * sizeof *out);
    if (!view->have_spring)
        return 0;
    if (!(dt > 0.0f) || !isfinite(dt))
        dt = 0.0f;
    if (dt > SPRING_MAX_STEP)
        dt = SPRING_MAX_STEP;
    /* The chains move in steps of a fixed time, as VRM does, so the result does not depend on the speed of the frames, and two calls in one frame
     * do not move them twice. A frame that holds less time than a step moves no chain: the chain keeps its places and only follows the pivot. */
    if (!state->ready)
        state->accum = 0.0f;
    state->accum += dt;
    /* A frame of exactly one step must run one step. The small tolerance keeps the rounding of the clock from making a frame with no step and then a
     * frame with two, which shakes the chain. */
    while (state->accum >= SPRING_STEP - SPRING_STEP_TOLERANCE && passes < SPRING_MAX_PASSES) {
        state->accum -= SPRING_STEP;
        passes++;
    }
    if (state->accum < 0.0f)
        state->accum = 0.0f;
    if (state->accum >= SPRING_STEP)
        state->accum = 0.0f;
    state->last_passes = passes;
    state->last_inside = 0;
    frozen = passes == 0;
    if (frozen)
        passes = 1;
    h = frozen ? 0.0f : SPRING_STEP;
    at = view->spring + 4;
    chains = word_le(view->spring);
    /* The colliders come after the chains. Each is a sphere that is fixed to a joint: the place of the joint in the pose, and the offset at rest. */
    tail = at;
    for (scan = 0; scan < chains; scan++)
        tail += 20 + (size_t)word_le(tail) * 4;
    sphere_count = word_le(tail);
    if (sphere_count > MEDIA_SPRG_MAX_COLLIDERS)
        sphere_count = 0;
    for (scan = 0; scan < sphere_count; scan++) {
        const uint8_t *entry = tail + 4 + (size_t)scan * 20;
        const uint32_t joint = word_le(entry);
        float rest[3], placed[3];
        int k;

        for (k = 0; k < 3; k++)
            rest[k] = skeleton->rest_t[joint][k] + float_le(entry + 4 + k * 4);
        memcpy(sphere_rest[scan], rest, sizeof rest);
        mat_vec(placed, pose[joint].r, rest);
        for (k = 0; k < 3; k++)
            spheres[scan][k] = placed[k] + pose[joint].t[k];
        spheres[scan][3] = float_le(entry + 16);
    }
    for (c = 0; c < chains; c++) {
        const uint32_t n = word_le(at);
        const float stiffness = (state->tune_mask & 1u) ? state->tune[0] : float_le(at + 4);
        const float drag = (state->tune_mask & 2u) ? state->tune[1] : float_le(at + 8);
        const float gravity = (state->tune_mask & 4u) ? state->tune[2] : float_le(at + 12);
        const uint32_t mask = word_le(at + 16);
        uint32_t ids[MEDIA_SPRG_MAX_JOINTS], i;
        float pivot[3], pivot_from[3], hold[9], saved[MEDIA_SPRG_MAX_JOINTS][3];
        int k, pass, reset = !state->ready;

        for (i = 0; i < n; i++)
            ids[i] = word_le(at + 20 + i * 4);
        at += 20 + (size_t)n * 4;
        /* A model that was checked keeps n at 16 or fewer, but a caller can pass a view that was not. */
        if (n > MEDIA_SPRG_MAX_JOINTS || c >= MEDIA_SPRG_MAX_CHAINS)
            return run;
        mat_vec(pivot, pose[ids[0]].r, skeleton->rest_t[ids[0]]);
        for (k = 0; k < 3; k++)
            pivot[k] += pose[ids[0]].t[k];
        if (!finite3(pivot))
            continue;
        memcpy(pivot_from, pivot, sizeof pivot_from);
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
            else
                memcpy(pivot_from, state->cur[c][0], sizeof pivot_from);
            for (i = 1; i < n && !reset; i++)
                if (!finite3(state->cur[c][i]) || !finite3(state->prev[c][i]))
                    reset = 1;
        }
        if (reset) {
            memcpy(pivot_from, pivot, sizeof pivot_from);
            place_at_rest(state, (int)c, skeleton, ids, n, pose);
            for (i = 0; i < n; i++) {
                uint32_t s;

                state->skip[c][i] = 0;
                state->skip_segment[c][i] = 0;
                for (s = 0; s < sphere_count; s++) {
                    float d[3], q[3];

                    for (k = 0; k < 3; k++)
                        d[k] = state->cur[c][i][k] - spheres[s][k];
                    if (length3(d) < spheres[s][3] + SPRING_THICKNESS)
                        state->skip[c][i] |= 1u << s;
                    if (i > 0) {
                        /* A segment that touches the sphere at rest (hair in the head, a tail in the hips) is left alone by the capsule rule. */
                        nearest_on_segment(state->cur[c][i - 1], state->cur[c][i], spheres[s], q);
                        for (k = 0; k < 3; k++)
                            d[k] = q[k] - spheres[s][k];
                        if (length3(d) < spheres[s][3] + SPRING_THICKNESS)
                            state->skip_segment[c][i] |= 1u << s;
                    }
                }
            }
        }
        /* A frame with no step poses the chain on the pivot that moved, but does not move the chain: its places and speeds stay, so the next step
         * does not see a jump. */
        if (frozen)
            memcpy(saved, state->cur[c], (size_t)n * sizeof saved[0]);
        for (pass = 0; pass < passes; pass++) {
            float place[3];

            memcpy(hold, pose[ids[0]].r, sizeof hold);
            /* A frame that holds several steps moves the pivot a part of its way in each step. If the pivot moved all the way in the first step, the
             * chain would get the speed of the whole move and keep it in the steps after, and it would swing past its place and back (a slow frame
             * looks like a strong wind). */
            for (k = 0; k < 3; k++) {
                place[k] = frozen ? pivot[k] : pivot_from[k] + (pivot[k] - pivot_from[k]) * (float)(pass + 1) / (float)passes;
                state->cur[c][0][k] = place[k];
                state->prev[c][0][k] = place[k];
            }
            for (i = 1; i < n; i++) {
                float segment[3], dir[3], next[3], to[3], align[9], frame[9], length, drop;
                int hit, round;
                float radii[MEDIA_SPRG_MAX_COLLIDERS];

                for (k = 0; k < 3; k++)
                    segment[k] = skeleton->rest_t[ids[i]][k] - skeleton->rest_t[ids[i - 1]][k];
                length = length3(segment);
                if (length < 1.0e-6f) {
                    memcpy(next, state->cur[c][i], sizeof next);
                    memcpy(frame, hold, sizeof frame);
                } else {
                    mat_vec(dir, hold, segment);
                    drop = gravity * h * h;
                    for (k = 0; k < 3; k++)
                        next[k] = state->cur[c][i][k] + (state->cur[c][i][k] - state->prev[c][i][k]) * (h > 0.0f ? 1.0f - drag : 0.0f) +
                                  dir[k] / length * stiffness * h + down[k] * drop;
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
                    for (k = 0; k < 3; k++)
                        dir[k] /= length;
                    {
                        /* The limit of the turn: the direction of the segment keeps within SPRING_MAX_TURN_COS of its rest direction in the frame of the
                         * pivot. If it is beyond, it is put on the edge of that cone, on the plane of the two directions. */
                        float rest_dir[3], along, side[3], side_len;
                        const float limit_cos = chain_limit_cos(view, c);

                        mat_vec(rest_dir, pose[ids[0]].r, segment);
                        for (k = 0; k < 3; k++)
                            rest_dir[k] /= length;
                        along = rest_dir[0] * to[0] + rest_dir[1] * to[1] + rest_dir[2] * to[2];
                        if (along < limit_cos) {
                            for (k = 0; k < 3; k++)
                                side[k] = to[k] - rest_dir[k] * along;
                            side_len = length3(side);
                            if (side_len > 1.0e-6f) {
                                const float sine = sqrtf(1.0f - limit_cos * limit_cos);

                                for (k = 0; k < 3; k++)
                                    to[k] = rest_dir[k] * limit_cos + side[k] / side_len * sine;
                            } else {
                                for (k = 0; k < 3; k++)
                                    to[k] = rest_dir[k];
                            }
                        }
                    }
                    for (k = 0; k < 3; k++)
                        next[k] = state->cur[c][i - 1][k] + to[k] * length;
                    /* A sphere that the joint started inside (hair on the head) keeps it no closer than at rest, with a small margin. The other
                     * spheres keep it out of their surface. */
                    for (scan = 0; scan < sphere_count; scan++) {
                        radii[scan] = spheres[scan][3] + SPRING_THICKNESS;
                        if ((state->skip[c][i] >> scan) & 1u) {
                            float away[3];

                            for (k = 0; k < 3; k++)
                                away[k] = skeleton->rest_t[ids[i]][k] - sphere_rest[scan][k];
                            radii[scan] = length3(away) * SPRING_DEPTH_KEEP;
                            if (radii[scan] < SPRING_DEPTH_MIN)
                                radii[scan] = 0.0f;
                        }
                    }
                    /* A push out of one sphere can push into the next, and the length can pull the joint in again, so the two steps repeat a few times. */
                    hit = 0;
                    for (round = 0; round < SPRING_ROUNDS; round++) {
                        float back[3], reach;

                        if (!collide(state, spheres, radii, mask, sphere_count, next, state->cur[c][i], state->cur[c][i - 1], state->skip_segment[c][i]))
                            break;
                        hit = 1;
                        for (k = 0; k < 3; k++)
                            back[k] = next[k] - state->cur[c][i - 1][k];
                        reach = length3(back);
                        if (reach > 1.0e-6f)
                            for (k = 0; k < 3; k++) {
                                to[k] = back[k] / reach;
                                next[k] = state->cur[c][i - 1][k] + to[k] * length;
                            }
                    }
                    if (hit) {
                        float back[3], reach;

                        if (state->has_floor && next[1] < state->floor + SPRING_THICKNESS) {
                            /* The joint is on the floor and at the length from the joint before it: it slides along the floor. The point is on the circle
                             * of the length at the height of the floor, on the side where the joint was. */
                            const float level = state->floor + SPRING_THICKNESS;
                            const float up = level - state->cur[c][i - 1][1];

                            if (fabsf(up) < length) {
                                const float run_len = sqrtf(length * length - up * up);
                                float hx = next[0] - state->cur[c][i - 1][0], hz = next[2] - state->cur[c][i - 1][2];
                                float hl = sqrtf(hx * hx + hz * hz);

                                if (hl < 1.0e-6f) {
                                    hx = dir[0];
                                    hz = dir[2];
                                    hl = sqrtf(hx * hx + hz * hz);
                                }
                                if (hl < 1.0e-6f) {
                                    hx = 1.0f;
                                    hz = 0.0f;
                                    hl = 1.0f;
                                }
                                next[0] = state->cur[c][i - 1][0] + hx / hl * run_len;
                                next[1] = level;
                                next[2] = state->cur[c][i - 1][2] + hz / hl * run_len;
                            } else {
                                next[1] = level;
                            }
                            for (k = 0; k < 3; k++)
                                back[k] = next[k] - state->cur[c][i - 1][k];
                            reach = length3(back);
                            if (reach > 1.0e-6f)
                                for (k = 0; k < 3; k++)
                                    to[k] = back[k] / reach;
                        }
                    }
                    turn_between(align, dir, to);
                    mat_mul(frame, align, hold);
                }
                if (!frozen)
                    memcpy(state->prev[c][i], state->cur[c][i], sizeof next);
                memcpy(state->cur[c][i], next, sizeof next);
                memcpy(out[ids[i]].r, frame, sizeof frame);
                mat_vec(to, frame, skeleton->rest_t[ids[i]]);
                for (k = 0; k < 3; k++)
                    out[ids[i]].t[k] = next[k] - to[k];
                memcpy(hold, frame, sizeof hold);
            }
        }
        for (i = 1; i < n; i++) {
            uint32_t s;

            for (s = 0; s < sphere_count; s++) {
                float d[3];

                if (!((mask >> s) & 1u) || ((state->skip[c][i] >> s) & 1u))
                    continue;
                for (k = 0; k < 3; k++)
                    d[k] = state->cur[c][i][k] - spheres[s][k];
                if (length3(d) < spheres[s][3] * 0.98f)
                    state->last_inside++;
            }
        }
        if (frozen)
            memcpy(state->cur[c], saved, (size_t)n * sizeof saved[0]);
    }
    state->ready = 1;
    return run;
}
