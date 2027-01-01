/* Models that move by a clip: a rotor, a door, the bolt of a gun.
 *
 * A model file of version 2 with a skeleton, a skin and a clip named "idle" is a moving model. The client keeps what it needs to pose it:
 * the rest vertices, the weights, the triangles and the clip. Each frame it works out one pose from the clock, moves the vertices and writes
 * them into the render vertices of the model, as skin_body.c does for a human. All the users of a model slot show the same pose, which is right for
 * a thing that moves with no state of its own. A moving thing that depends on a state (a door that opens when a player comes near) needs one
 * model for each state and is not here yet. The file is not trusted: csm2_load ran media_check_csm before this code sees it. */
#include "textures/prop_clips.h"

#include <stdlib.h>
#include <string.h>

#include "client.h"
#include "media_check.h"
#include "render/lamp_shadow.h"
#include "skin_clip.h"
#include "sr_runtime.h"
#include "textures/models.h"
#include "vectors.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#define PROP_MAX 16
#define NORMAL_OFFSET 0x14
#define TEXCOORD_OFFSET 0xc

typedef struct Prop {
    int model;
    int clip;
    uint32_t verts, tris;
    SkinSkeleton skeleton;
    CsmView view;           /* only the skeleton and the clip chunk, kept in "chunks" */
    uint8_t *chunks;        /* a copy of the SKEL chunk, then the CLIP chunk */
    uint8_t *skin;
    float *rest_pos, *rest_normal, *out_pos, *out_normal, *texc;
    uint32_t *corner;
    uint8_t *flat;
    SkinJoint pose[MEDIA_SKIN_MAX_JOINTS];
} Prop;

static Prop props[PROP_MAX];
static int prop_count;

static uint32_t word(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static void release(Prop *prop)
{
    free(prop->chunks);
    free(prop->skin);
    free(prop->rest_pos);
    free(prop->rest_normal);
    free(prop->out_pos);
    free(prop->out_normal);
    free(prop->texc);
    free(prop->corner);
    free(prop->flat);
    memset(prop, 0, sizeof *prop);
}

void prop_clips_clear(void)
{
    int i;

    for (i = 0; i < prop_count; i++)
        release(&props[i]);
    prop_count = 0;
}

void prop_clips_unregister(int model)
{
    int i;

    for (i = 0; i < prop_count; i++)
        if (props[i].model == model) {
            release(&props[i]);
            props[i] = props[prop_count - 1];
            memset(&props[prop_count - 1], 0, sizeof props[0]);
            prop_count--;
            return;
        }
}

int prop_clips_count(void)
{
    return prop_count;
}

void prop_clips_register(int model, const uint8_t *file, size_t size)
{
    CsmView view;
    Prop made, *slot = NULL;
    uint32_t t;
    int i, clip;

    if (media_check_csm(file, size, &view) != NULL || view.version != 2 || !view.have_skel || !view.have_skin || !view.have_clip)
        return;
    clip = skin_clip_find(&view, PROP_CLIP_NAME);
    if (clip < 0)
        return;
    for (i = 0; i < prop_count; i++)
        if (props[i].model == model)
            slot = &props[i];
    if (slot == NULL) {
        if (prop_count >= PROP_MAX)
            return;
        slot = &props[prop_count];
    }
    memset(&made, 0, sizeof made);
    made.model = model;
    made.clip = clip;
    made.verts = view.verts;
    made.tris = view.tris;
    made.chunks = malloc(view.skel_size + view.clip_size);
    made.skin = malloc((size_t)view.verts * MEDIA_SKIN_VERTEX_SIZE);
    made.rest_pos = malloc((size_t)view.verts * 12);
    made.rest_normal = malloc((size_t)view.verts * 12);
    made.out_pos = malloc((size_t)view.verts * 12);
    made.out_normal = malloc((size_t)view.verts * 12);
    made.texc = malloc((size_t)view.tris * 24);
    made.corner = malloc((size_t)view.tris * 12);
    made.flat = malloc(view.tris);
    if (made.chunks == NULL || made.skin == NULL || made.rest_pos == NULL || made.rest_normal == NULL || made.out_pos == NULL ||
        made.out_normal == NULL || made.texc == NULL || made.corner == NULL || made.flat == NULL) {
        release(&made);
        return;
    }
    memcpy(made.chunks, view.skel, view.skel_size);
    memcpy(made.chunks + view.skel_size, view.clip, view.clip_size);
    made.view = view;
    made.view.skel = made.chunks;
    made.view.clip = made.chunks + view.skel_size;
    memcpy(made.skin, view.skin, (size_t)view.verts * MEDIA_SKIN_VERTEX_SIZE);
    memcpy(made.rest_pos, view.vert, (size_t)view.verts * 12);
    if (view.have_normal)
        memcpy(made.rest_normal, view.normal, (size_t)view.verts * 12);
    else
        memset(made.rest_normal, 0, (size_t)view.verts * 12);
    if (view.have_texc)
        memcpy(made.texc, view.texc, (size_t)view.tris * 24);
    else
        memset(made.texc, 0, (size_t)view.tris * 24);
    memcpy(made.corner, view.tri, (size_t)view.tris * 12);
    /* Smooth shading needs normals in the file. Without them every triangle is flat. */
    for (t = 0; t < view.tris; t++)
        made.flat[t] = view.have_normal && view.have_shad ? (int32_t)word(view.shad + (size_t)t * 4) == -2 : 1;
    if (skin_skeleton_build(&made.skeleton, &made.view) != NULL) {
        release(&made);
        return;
    }
    if (slot < props + prop_count)
        release(slot);
    else
        prop_count++;
    *slot = made;
}

static void write_model(Prop *prop)
{
    Model *model = &cl_data_model[prop->model];
    const int stride = model->vertex_floats * 4;
    uint8_t *vertices = (uint8_t *)model->render_verts;
    uint32_t t;
    int k;

    if (vertices == NULL)
        return;
    lamp_shadow_model_changed(prop->model);
    for (t = 0; t < prop->tris; t++) {
        uint8_t *triangle = vertices + (size_t)t * 3 * stride;
        const uint32_t *corner = prop->corner + (size_t)t * 3;
        vec3 normal;

        generatetrinormal(&normal, (const vec3 *)(prop->out_pos + (size_t)corner[0] * 3), (const vec3 *)(prop->out_pos + (size_t)corner[1] * 3),
                          (const vec3 *)(prop->out_pos + (size_t)corner[2] * 3));
        model->tri_normals[t] = normal;
        for (k = 0; k < 3; k++) {
            memcpy(triangle + k * stride, prop->out_pos + (size_t)corner[k] * 3, 12);
            memcpy(triangle + k * stride + TEXCOORD_OFFSET, prop->texc + (size_t)t * 6 + (size_t)k * 2, 8);
            if (prop->flat[t])
                memcpy(triangle + k * stride + NORMAL_OFFSET, &normal, 12);
            else
                memcpy(triangle + k * stride + NORMAL_OFFSET, prop->out_normal + (size_t)corner[k] * 3, 12);
        }
    }
    model->num_tris = (int)prop->tris;
}

void prop_clips_update(double seconds)
{
    int i;

    for (i = 0; i < prop_count; i++) {
        Prop *prop = &props[i];

        if (!skin_clip_pose(&prop->skeleton, &prop->view, prop->clip, (float)seconds, 1, prop->pose))
            continue;
        skin_apply(prop->pose, prop->skin, prop->verts, prop->rest_pos, prop->rest_normal, prop->out_pos, prop->out_normal);
        write_model(prop);
    }
}

static double fixed_step;
static unsigned long frame_number;

void prop_clips_fixed_step(double seconds)
{
    fixed_step = seconds > 0.0 ? seconds : 0.0;
}

void prop_clips_new_frame(void)
{
    frame_number++;
}

/* With the ticks in a thread the draw advances frame_number while a tick reads the clock. The loop calls this before it starts the ticks: they
 * then read the number that the frame has after the draw, the same one they read when they ran after the draw. */
static unsigned long tick_frame;
static int tick_frame_latched;

void prop_clips_latch_tick_clock(void)
{
    tick_frame = frame_number + 1;
    tick_frame_latched = 1;
}

/* A test only: SR_TICKS_PER_FRAME=3 makes each frame of the fixed clock run 3 ticks in a burst, as a slow frame of a real run does. */
static unsigned ticks_per_frame(void)
{
    static unsigned count;

    if (count == 0) {
        const char *text = getenv("SR_TICKS_PER_FRAME");
        int value = text != NULL ? atoi(text) : 1;

        count = value >= 1 && value <= 16 ? (unsigned)value : 1u;
    }
    return count;
}

unsigned prop_clips_tick_ms(unsigned real_ms)
{
    /* With a fixed frame time (the smoke client) the game clock is the frame number times the length of a tick, so each frame runs one tick. Else
     * a slow frame holds several ticks, and a capture of every frame shows the game faster than it runs. */
    (void)prop_clips_clock();
    return fixed_step > 0.0 ? (unsigned)((tick_frame_latched ? tick_frame : frame_number) * PROP_CLIPS_TICK_MS * ticks_per_frame()) : real_ms;
}

int prop_clips_is_fixed(void)
{
    return fixed_step > 0.0;
}

double prop_clips_clock(void)
{
#ifdef _WIN32
    /* The first call looks at the variable of the smoke client. */
    static int looked;

    if (!looked) {
        const char *text = getenv("SR_FIXED_FRAME_MS");

        looked = 1;
        if (text != NULL)
            prop_clips_fixed_step(atof(text) / 1000.0);
    }
    if (fixed_step > 0.0)
        return (double)frame_number * fixed_step;
    /* The counter of the system: GetTickCount64 changes only every 15 ms, and a frame can be faster than that. */
    static LARGE_INTEGER frequency;
    static LONGLONG start;
    LARGE_INTEGER now;

    if (frequency.QuadPart == 0)
        QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    /* The time counts from the first call, so a float keeps its small steps for hours (a clip takes the time as a float). */
    if (start == 0)
        start = now.QuadPart;
    return (double)(now.QuadPart - start) / (double)frequency.QuadPart;
#else
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
#endif
}
