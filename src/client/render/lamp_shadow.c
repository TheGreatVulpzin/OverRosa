/* The shadow volumes of a lamp. They have the form of the ones of the sun (shadow.c and sector_shadow.c), but they start at a place.
 *
 * The buildings do not move, so the volumes of their triangles stay in a buffer for each lamp, until a sector changes. The volume of a model
 * that stays at its place is in a second buffer. The volume of a model that moves is new in each frame, as for the sun.
 */
#include "render/lamp_shadow.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "client.h"
#include "gl_slots.h"
#include "render/lists.h"
#include "render/shadow.h"
#include "sr_runtime.h"
#include "textures/opengl.h"
#include "vectors.h"

enum { LAMPS_KEPT = 32, SECTORS = 8192, EXT_BUFFERS = 6, STATIC_DRAW = 0x88e4, DYNAMIC_DRAW = 0x88e8, ENTRY_SHADOW = 1 };
enum { STILL_MODELS = 128, STILL_POINTS = 16384, STILL_FRAMES = 16 };

#define SECTOR_BLOCKS 8
#define PUSH_MOST 128.0f /* a volume ends this many times as far from the lamp as its triangle. One factor for all corners keeps a straight edge straight */
#define FAR_MOST 12000.0f /* m, the end of a volume stays before the far end of the view */
#define CORNER_FAR 48.0f /* m, a corner of a triangle in the range can be this far out of it */
#define MODEL_SIZE 6.0f /* m, the corner of a model that the test of the distance takes can be this far from the others */

#define STILL_MOVE 0.001f /* m, a thing on the ground shakes a little. Its volume stays when it moves less than this */
#define STILL_TURN 0.0005f /* the same for each number of its axes */

/* A model at a place near a lamp. It gets a volume in the buffer after some frames at that place. */
typedef struct StillModel {
    int model;
    unsigned version, used;
    vec3 pos, rot[3];
    int frames;
    int first, count; /* the volume in the buffer, count is 0 for a model that has none yet */
} StillModel;

typedef struct KeptShadow {
    vec3 lamp;
    float range;
    unsigned generation, used;
    uint32_t buffer, still_buffer;
    int count;
    StillModel still[STILL_MODELS];
    int still_points;
    int is_full;
} KeptShadow;

static KeptShadow kept[LAMPS_KEPT];
static unsigned tick;
static vec3 *points;
static int point_count, point_room;
static unsigned versions[SR_MODEL_SLOTS];

void lamp_shadow_model_changed(int model)
{
    if (model >= 0 && model < SR_MODEL_SLOTS)
        versions[model]++;
}

/* How far the volumes of a lamp go, as a factor for the distance of a corner. */
static float push_of(float range)
{
    return fminf(PUSH_MOST, FAR_MOST / (range + CORNER_FAR));
}

static void add_points(const vec3 *corners, const unsigned char *order, int count)
{
    int i;

    if (point_count + count > point_room) {
        const int wanted = point_room == 0 ? 65536 : point_room * 2;
        vec3 *more = realloc(points, (size_t)wanted * sizeof *more);

        if (more == NULL)
            return;
        points = more;
        point_room = wanted;
    }
    for (i = 0; i < count; i++)
        points[point_count++] = corners[order[i]];
}

/* Say if a triangle is out of the cube around the lamp. */
static int is_far(const BlockSector *sector, int t, const vec3 *lamp, float range)
{
    const vec3 *a = &sector->verts[sector->tris[t][0]].pos, *b = &sector->verts[sector->tris[t][1]].pos, *c = &sector->verts[sector->tris[t][2]].pos;

    return fminf(a->x, fminf(b->x, c->x)) > lamp->x + range || fmaxf(a->x, fmaxf(b->x, c->x)) < lamp->x - range ||
           fminf(a->y, fminf(b->y, c->y)) > lamp->y + range || fmaxf(a->y, fmaxf(b->y, c->y)) < lamp->y - range ||
           fminf(a->z, fminf(b->z, c->z)) > lamp->z + range || fmaxf(a->z, fmaxf(b->z, c->z)) < lamp->z - range;
}

static void add_sector(const BlockSector *sector, const vec3 *lamp, float range)
{
    static const unsigned char sides[3][6] = {{1, 0, 3, 1, 3, 4}, {2, 1, 4, 2, 4, 5}, {0, 2, 5, 0, 5, 3}}, caps[6] = {0, 1, 2, 5, 4, 3};
    const float push = push_of(range);
    int t, k;

    for (t = 0; t < sector->num_tris; t++) {
        vec3 corners[6], to;

        if (is_far(sector, t, lamp, range))
            continue;
        subtractvectors(&to, lamp, &sector->verts[sector->tris[t][0]].pos);
        if (!(dotproduct(&sector->tri_normals[t], &to) < 0.0f))
            continue;
        for (k = 0; k < 3; k++) {
            vec3 way;

            subtractvectors(&way, &sector->verts[sector->tris[t][k]].pos, lamp);
            scaleaddvectors(&corners[k], lamp, &way, LAMP_SHADOW_START);
            scaleaddvectors(&corners[k + 3], lamp, &way, push);
        }
        /* An edge has a side when the triangle behind it faces the lamp, or when that triangle has no volume because it is far. */
        for (k = 0; k < 3; k++) {
            const int next = sector->neighbors[t][k];

            subtractvectors(&to, lamp, &sector->verts[sector->tris[t][k]].pos);
            if (dotproduct(&sector->edge_normals[t][k], &to) >= 0.0f || next < 0 || is_far(sector, next, lamp, range))
                add_points(corners, sides[k], 6);
        }
        add_points(corners, caps, 6);
    }
}

static void build(KeptShadow *shadow, const vec3 *lamp, float range)
{
    int s;

    point_count = 0;
    for (s = 0; s < SECTORS; s++) {
        const BlockSector *sector = &sr_data_area_sector.records[s];
        const float size = sector->used ? sr_data_area[sector->area].block_size * SECTOR_BLOCKS : 0.0f;

        if (sector->used && sector->num_tris > 0 && lamp->x + range > (float)sector->pos[0] * size && lamp->x - range < (float)(sector->pos[0] + 1) * size &&
            lamp->y + range > (float)sector->pos[1] * size && lamp->y - range < (float)(sector->pos[1] + 1) * size &&
            lamp->z + range > (float)sector->pos[2] * size && lamp->z - range < (float)(sector->pos[2] + 1) * size)
            add_sector(sector, lamp, range);
    }
    if (shadow->buffer == 0)
        cl_glGenBuffersARB(1, &shadow->buffer);
    cl_glBindBufferARB(GL_ARRAY_BUFFER, shadow->buffer);
    cl_glBufferDataARB(GL_ARRAY_BUFFER, point_count * (int)sizeof(vec3), points, STATIC_DRAW);
    cl_glBindBufferARB(GL_ARRAY_BUFFER, 0);
    shadow->lamp = *lamp;
    shadow->range = range;
    shadow->generation = sector_shadow_generation();
    shadow->count = point_count;
    memset(shadow->still, 0, sizeof shadow->still);
    shadow->still_points = 0;
    shadow->is_full = 0;
}

/* The kept volumes of a lamp. A new lamp takes the place of the one that nobody used for the longest time. */
static KeptShadow *buildings(const vec3 *lamp, float range)
{
    KeptShadow *oldest = &kept[0];
    int i;

    tick++;
    for (i = 0; i < LAMPS_KEPT; i++) {
        KeptShadow *k = &kept[i];

        if (k->buffer != 0 && k->lamp.x == lamp->x && k->lamp.y == lamp->y && k->lamp.z == lamp->z && k->range == range &&
            k->generation == sector_shadow_generation()) {
            k->used = tick;
            return k;
        }
        if (k->used < oldest->used)
            oldest = k;
    }
    build(oldest, lamp, range);
    oldest->used = tick;
    return oldest;
}

static int is_near(const vec3 *a, const vec3 *b, float most)
{
    return fabsf(a->x - b->x) < most && fabsf(a->y - b->y) < most && fabsf(a->z - b->z) < most;
}

static int is_still(const StillModel *still, const FrameEntry *entry)
{
    return still->used != 0 && still->model == entry->model && still->version == versions[entry->model] && is_near(&still->pos, &entry->pos, STILL_MOVE) &&
           is_near(&still->rot[0], &entry->rot[0], STILL_TURN) && is_near(&still->rot[1], &entry->rot[1], STILL_TURN) &&
           is_near(&still->rot[2], &entry->rot[2], STILL_TURN);
}

/* The record of a model at its place. A model with no record takes the one that nobody used for the longest time. The models come in nearly the same order
 * in each frame, so the search starts after the last one that it found. */
static StillModel *find_still(KeptShadow *shadow, const FrameEntry *entry, int *next)
{
    StillModel *oldest = &shadow->still[0];
    int i;

    for (i = 0; i < STILL_MODELS; i++) {
        const int at = (*next + i) % STILL_MODELS;
        StillModel *still = &shadow->still[at];

        if (is_still(still, entry)) {
            *next = at + 1;
            still->frames++;
            still->used = tick;
            return still;
        }
        if (still->used < oldest->used)
            oldest = still;
    }
    memset(oldest, 0, sizeof *oldest);
    oldest->model = entry->model;
    oldest->version = versions[entry->model];
    oldest->used = tick;
    oldest->pos = entry->pos;
    memcpy(oldest->rot, entry->rot, sizeof oldest->rot);
    return oldest;
}

/* Put the volume of a model in the buffer of the lamp, in the axes of the world. A full buffer starts again in the next frame, because
 * this frame can still draw from it. */
static void keep_still(KeptShadow *shadow, StillModel *still, float range)
{
    const int count = model_lamp_volume(still->model, &still->pos, still->rot, &shadow->lamp, push_of(range));
    int i;

    if (count <= 0 || count > STILL_POINTS)
        return;
    if (shadow->still_points + count > STILL_POINTS) {
        shadow->is_full = 1;
        return;
    }
    point_count = 0;
    for (i = 0; i < count; i++) {
        static const unsigned char order[1] = {0};
        const vec3 *from = &cl_data_shadow_list[i];
        vec3 to;

        scaleaddvectors(&to, &still->pos, &still->rot[0], from->x);
        scaleaddvectors(&to, &to, &still->rot[1], from->y);
        scaleaddvectors(&to, &to, &still->rot[2], from->z);
        add_points(&to, order, 1);
    }
    if (point_count != count)
        return;
    if (shadow->still_buffer == 0)
        cl_glGenBuffersARB(1, &shadow->still_buffer);
    cl_glBindBufferARB(GL_ARRAY_BUFFER, shadow->still_buffer);
    /* A new store for a buffer that starts again: the card can still read the old one. */
    if (shadow->still_points == 0)
        cl_glBufferDataARB(GL_ARRAY_BUFFER, STILL_POINTS * (int)sizeof(vec3), NULL, DYNAMIC_DRAW);
    cl_glBufferSubDataARB(GL_ARRAY_BUFFER, shadow->still_points * (int)sizeof(vec3), count * (int)sizeof(vec3), points);
    cl_glBindBufferARB(GL_ARRAY_BUFFER, 0);
    still->first = shadow->still_points;
    still->count = count;
    shadow->still_points += count;
}

/* Draw the volumes of the models that had one in the buffer in this frame. Volumes side by side go in one call. */
static void draw_still(const KeptShadow *shadow)
{
    int i, first = 0, count = 0;

    if (shadow->still_buffer == 0)
        return;
    cl_glBindBufferARB(GL_ARRAY_BUFFER, shadow->still_buffer);
    glVertexPointer(3, GL_FLOAT, sizeof(vec3), 0);
    for (i = 0; i < STILL_MODELS; i++) {
        const StillModel *still = &shadow->still[i];

        if (still->used != tick || still->count == 0)
            continue;
        if (still->first == first + count) {
            count += still->count;
            continue;
        }
        if (count > 0)
            glDrawArrays(GL_TRIANGLES, first, count);
        first = still->first;
        count = still->count;
    }
    if (count > 0)
        glDrawArrays(GL_TRIANGLES, first, count);
    cl_glBindBufferARB(GL_ARRAY_BUFFER, 0);
}

void lamp_shadow_draw(const vec3 *lamp, float range)
{
    KeptShadow *shadow = NULL;
    int i, next = 0;

    if (cl_data_glext[EXT_BUFFERS] != 0) {
        shadow = buildings(lamp, range);
        cl_glBindBufferARB(GL_ARRAY_BUFFER, shadow->buffer);
        glVertexPointer(3, GL_FLOAT, sizeof(vec3), 0);
        glDrawArrays(GL_TRIANGLES, 0, shadow->count);
        cl_glBindBufferARB(GL_ARRAY_BUFFER, 0);
        if (shadow->is_full) {
            for (i = 0; i < STILL_MODELS; i++)
                shadow->still[i].count = 0;
            shadow->still_points = 0;
            shadow->is_full = 0;
        }
    }
    for (i = 0; i < cl_data_frame_model_count; i++) {
        const FrameEntry *entry = &cl_data_frame_models[i];
        const Model *model = &cl_data_model[entry->model];
        const vec3 *corner = (const vec3 *)model->render_verts;
        StillModel *still;
        vec3 to;

        if (!(entry->flags & ENTRY_SHADOW) || model->num_tris == 0)
            continue;
        /* The body of a human has its corners in the world, and the place of its entry is 0. */
        scaleaddvectors(&to, &entry->pos, &entry->rot[0], corner->x);
        scaleaddvectors(&to, &to, &entry->rot[1], corner->y);
        scaleaddvectors(&to, &to, &entry->rot[2], corner->z);
        subtractvectors(&to, &to, lamp);
        if (dotproduct(&to, &to) >= (range + MODEL_SIZE) * (range + MODEL_SIZE))
            continue;
        still = shadow != NULL ? find_still(shadow, entry, &next) : NULL;
        if (still != NULL && still->count == 0 && still->frames >= STILL_FRAMES)
            keep_still(shadow, still, range);
        if (still == NULL || still->count == 0)
            rendermodellampshadow(entry->model, &entry->pos, entry->rot, lamp, push_of(range));
    }
    if (shadow != NULL)
        draw_still(shadow);
}
