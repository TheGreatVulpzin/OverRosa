/* The skinned body of the humans (slice S5c).
 *
 * A body is a set of model files of version 2 that hold a skeleton and a skin (media_check.c). The game gives each human 15 bones. The rule of
 * src/common/skin_pose.c turns those bones into one matrix for each joint of the file, and the skin moves the vertices. Each human has its own
 * copy of the models (CONTENT_SKIN_HUMANS of them), because the render vertices of a model belong to one pose. The files are not trusted:
 * csm2_load and skin_rig_build read them only after media_check_csm passed.
 *
 * The first version reads one body for all humans, from the files that the name points to. The choice of the body by the server comes with S5d. */
#include "textures/skin_body.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_ids.h"
#include "client.h"
#include "content_limits.h"
#include "media_check.h"
#include "skin_pose.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "textures/loaders.h"
#include "textures/model_chunks.h"
#include "textures/models.h"
#include "vectors.h"

#define NORMAL_OFFSET 0x14
#define GL_CLAMP_TO_EDGE_VALUE 0x812f
#define GL_LINEAR_VALUE 0x2601

typedef struct Part {
    uint32_t verts, tris;
    float *rest_pos, *rest_normal;
    uint8_t *skin;
    uint32_t *corner;   /* the vertex of each corner of each triangle */
    uint8_t *flat;      /* 1 when the triangle has flat shading */
    uint8_t *file;
    size_t file_size;
} Part;

static struct {
    int tried;
    int parts;
    SkinRig rig;
    Part part[CONTENT_SKIN_PARTS];
    uint8_t ready[CONTENT_SKIN_HUMANS];
} g;

static float g_out_pos[MEDIA_CSM_MAX_VERTS * 3], g_out_normal[MEDIA_CSM_MAX_VERTS * 3];

static uint32_t word(const uint8_t *bytes)
{
    uint32_t value;

    memcpy(&value, bytes, sizeof value);
    return value;
}

static uint8_t *read_file(const char *path, size_t *size)
{
    static uint8_t buffer[CSM2_MAX_FILE + 1];
    void *handle = asset_open(path);
    size_t got;
    uint8_t *copy;

    if (handle == NULL)
        return NULL;
    got = os_fread(buffer, 1, sizeof buffer, handle);
    os_fclose(handle);
    if (got == 0 || got > CSM2_MAX_FILE)
        return NULL;
    copy = malloc(got);
    if (copy == NULL)
        return NULL;
    memcpy(copy, buffer, got);
    *size = got;
    return copy;
}

/* One normal for each vertex from the triangles, for a file with no NORM chunk. */
static void make_normals(Part *part, const CsmView *view)
{
    uint32_t t, v;

    memset(part->rest_normal, 0, (size_t)part->verts * 12);
    for (t = 0; t < part->tris; t++) {
        const uint32_t *c = part->corner + (size_t)t * 3;
        const float *a = part->rest_pos + (size_t)c[0] * 3, *b = part->rest_pos + (size_t)c[1] * 3, *d = part->rest_pos + (size_t)c[2] * 3;
        const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = d[0] - a[0], vy = d[1] - a[1], vz = d[2] - a[2];
        const float n[3] = {uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx};
        int k;

        for (k = 0; k < 3; k++) {
            part->rest_normal[(size_t)c[k] * 3] += n[0];
            part->rest_normal[(size_t)c[k] * 3 + 1] += n[1];
            part->rest_normal[(size_t)c[k] * 3 + 2] += n[2];
        }
    }
    for (v = 0; v < part->verts; v++) {
        float *n = part->rest_normal + (size_t)v * 3;
        const float length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);

        if (length > 1e-12f) {
            n[0] /= length;
            n[1] /= length;
            n[2] /= length;
        } else {
            n[0] = 0.0f;
            n[1] = 1.0f;
            n[2] = 0.0f;
        }
    }
    (void)view;
}

static int load_part(Part *part, const char *model_path)
{
    CsmView view;
    uint32_t t;

    part->file = read_file(model_path, &part->file_size);
    if (part->file == NULL)
        return 0;
    if (media_check_csm(part->file, part->file_size, &view) != NULL || view.version != 2 || !view.have_skel || !view.have_skin)
        return 0;
    part->verts = view.verts;
    part->tris = view.tris;
    part->rest_pos = malloc((size_t)view.verts * 12);
    part->rest_normal = malloc((size_t)view.verts * 12);
    part->skin = malloc((size_t)view.verts * MEDIA_SKIN_VERTEX_SIZE);
    part->corner = malloc((size_t)view.tris * 12);
    part->flat = malloc(view.tris);
    if (part->rest_pos == NULL || part->rest_normal == NULL || part->skin == NULL || part->corner == NULL || part->flat == NULL)
        return 0;
    memcpy(part->rest_pos, view.vert, (size_t)view.verts * 12);
    memcpy(part->skin, view.skin, (size_t)view.verts * MEDIA_SKIN_VERTEX_SIZE);
    memcpy(part->corner, view.tri, (size_t)view.tris * 12);
    for (t = 0; t < view.tris; t++)
        part->flat[t] = view.have_shad ? (int32_t)word(view.shad + (size_t)t * 4) == -2 : 1;
    if (view.have_normal)
        memcpy(part->rest_normal, view.normal, (size_t)view.verts * 12);
    else
        make_normals(part, &view);
    return 1;
}

int skin_body_load(const char *name)
{
    char path[256];
    int p;

    if (g.tried || name == NULL || name[0] == 0)
        return g.parts;
    g.tried = 1;
    for (p = 0; p < CONTENT_SKIN_PARTS; p++) {
        CsmView view;
        Part *part = &g.part[p];

        snprintf(path, sizeof path, "model/%s_%d.csm", name, p);
        if (!load_part(part, path)) {
            if (part->file != NULL && p == 0) {
                g.parts = 0;
                return 0;
            }
            break;
        }
        if (p == 0) {
            if (media_check_csm(part->file, part->file_size, &view) != NULL || skin_rig_build(&g.rig, &view) != NULL) {
                g.parts = 0;
                return 0;
            }
        }
        snprintf(path, sizeof path, "data/texture/%s_%d.png", name, p);
        if (!loadtexture2(CONTENT_TEXTURE_SKIN_FIRST + p, path, 0, GL_CLAMP_TO_EDGE_VALUE, GL_CLAMP_TO_EDGE_VALUE, GL_LINEAR_VALUE, GL_LINEAR_VALUE)) {
            g.parts = 0;
            return 0;
        }
        g.parts = p + 1;
    }
    return g.parts;
}

int skin_body_parts(void)
{
    return g.parts;
}

int skin_body_model(int human, int part)
{
    return CONTENT_MODEL_SKIN_FIRST + human * CONTENT_SKIN_PARTS + part;
}

int skin_body_texture(int part)
{
    return CONTENT_TEXTURE_SKIN_FIRST + part;
}

/* Make the models of one human the first time: the same triangles and texture coordinates as the file, drawn with the render vertices that
 * this module rewrites every frame. */
static int prepare_human(int human)
{
    int p;

    for (p = 0; p < g.parts; p++)
        if (!csm2_load(skin_body_model(human, p), g.part[p].file, g.part[p].file_size))
            return 0;
    g.ready[human] = 1;
    return 1;
}

static void write_part(Model *model, const Part *part)
{
    const int stride = model->vertex_floats * 4;
    uint8_t *vertices = (uint8_t *)model->render_verts;
    uint32_t t;
    int k;

    for (t = 0; t < part->tris; t++) {
        uint8_t *triangle = vertices + (size_t)t * 3 * stride;
        vec3 normal;

        generatetrinormal(&normal, (const vec3 *)(g_out_pos + (size_t)part->corner[t * 3] * 3),
                          (const vec3 *)(g_out_pos + (size_t)part->corner[t * 3 + 1] * 3),
                          (const vec3 *)(g_out_pos + (size_t)part->corner[t * 3 + 2] * 3));
        model->tri_normals[t] = normal;
        for (k = 0; k < 3; k++) {
            const uint32_t v = part->corner[t * 3 + k];

            memcpy(triangle + k * stride, g_out_pos + (size_t)v * 3, 12);
            if (part->flat[t])
                memcpy(triangle + k * stride + NORMAL_OFFSET, &normal, 12);
            else
                memcpy(triangle + k * stride + NORMAL_OFFSET, g_out_normal + (size_t)v * 3, 12);
        }
    }
}

int skin_body_pose(int human, const Human *state)
{
    float turn[MEDIA_SKIN_BONES][9];
    SkinJoint joints[MEDIA_SKIN_MAX_JOINTS];
    float hips[3];
    int b, p, c, r;

    if (g.parts == 0 || human < 0 || human >= CONTENT_SKIN_HUMANS)
        return 0;
    if (!g.ready[human] && !prepare_human(human))
        return 0;
    for (b = 0; b < MEDIA_SKIN_BONES; b++)
        for (c = 0; c < 3; c++) {
            const vec3 *axis = &state->bones[b].rot[c];

            turn[b][0 * 3 + c] = axis->x;
            turn[b][1 * 3 + c] = axis->y;
            turn[b][2 * 3 + c] = axis->z;
        }
    (void)r;
    hips[0] = state->bones[0].pos.x;
    hips[1] = state->bones[0].pos.y;
    hips[2] = state->bones[0].pos.z;
    skin_rig_pose(&g.rig, turn, hips, joints);
    for (p = 0; p < g.parts; p++) {
        skin_apply(joints, g.part[p].skin, g.part[p].verts, g.part[p].rest_pos, g.part[p].rest_normal, g_out_pos, g_out_normal);
        write_part(&cl_data_model[skin_body_model(human, p)], &g.part[p]);
    }
    return 1;
}
