/* The model files of version 2.
 *
 * The file starts with the 4 letters CSMo and the number 2. Chunks follow until the end of the
 * file. A chunk is a tag of 4 letters, a length in bytes and the data. All numbers are 4 bytes,
 * low byte first.
 *
 *   VERT  3 floats for each vertex (the place).                       required
 *   TRIS  3 vertex numbers for each triangle.                         required
 *   TEXC  6 floats for each triangle: u and v of its three corners.   optional, default 0
 *   SHAD  1 number for each triangle: -2 flat, -1 smooth, 0 to 2      optional, default flat
 *         the normal of that corner.
 *   NORM  3 floats for each vertex (the normal).                      optional, made from the triangles
 *
 * A chunk with another tag is skipped by its length. A tag may come once. A length that does not
 * fit in the file, a count that does not match the others, a number that is not finite, a vertex
 * number past the vertices and a shading outside -2 to 2 refuse the whole file.
 */
#include "textures/model_chunks.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "client.h"
#include "media_check.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "textures/models.h"

#define g_temp cl_data_modeltemp

#define CSM2_VERSION 2
#define CSM2_HEADER_SIZE 8
#define CSM2_MAX_VERTS CONTENT_MODEL_MAX_VERTS
#define CSM2_MAX_TRIS CONTENT_MODEL_MAX_TRIS
#define CSM2_FLAT (-2)
#define CSM2_SMOOTH (-1)

#define TAG(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)

enum { TAG_VERT = TAG('V', 'E', 'R', 'T'), TAG_TRIS = TAG('T', 'R', 'I', 'S'), TAG_TEXC = TAG('T', 'E', 'X', 'C'),
       TAG_SHAD = TAG('S', 'H', 'A', 'D'), TAG_NORM = TAG('N', 'O', 'R', 'M') };

static uint32_t word(const uint8_t *bytes)
{
    uint32_t value;

    memcpy(&value, bytes, sizeof value);
    return value;
}

/* One normal for each vertex: the sum of the normals of its triangles, as a unit vector. The side is the one of generatetrinormal. */
static void make_vertex_normals(int verts, int tris)
{
    int t, v;

    memset(g_temp.vert_normals, 0, (size_t)verts * sizeof g_temp.vert_normals[0]);
    for (t = 0; t < tris; t++) {
        const vec3 *a = &g_temp.verts[g_temp.tris[t].verts[0]];
        const vec3 *b = &g_temp.verts[g_temp.tris[t].verts[1]];
        const vec3 *c = &g_temp.verts[g_temp.tris[t].verts[2]];
        float ux = b->x - a->x, uy = b->y - a->y, uz = b->z - a->z;
        float vx = c->x - a->x, vy = c->y - a->y, vz = c->z - a->z;
        float nx = vy * uz - vz * uy, ny = vz * ux - vx * uz, nz = vx * uy - vy * ux;
        int k;

        for (k = 0; k < 3; k++) {
            vec3 *n = &g_temp.vert_normals[g_temp.tris[t].verts[k]];

            n->x += nx;
            n->y += ny;
            n->z += nz;
        }
    }
    for (v = 0; v < verts; v++) {
        vec3 *n = &g_temp.vert_normals[v];
        float length = sqrtf(n->x * n->x + n->y * n->y + n->z * n->z);

        if (length > 1e-12f) {
            n->x /= length;
            n->y /= length;
            n->z /= length;
        } else {
            n->x = 0.0f;
            n->y = 1.0f;
            n->z = 0.0f;
        }
    }
}

int csm2_load(int model, const uint8_t *file, size_t size)
{
    CsmView view;
    uint32_t verts, count, t;
    int smooth;

    /* The same rules as the host checks before it offers a model (media_check.c). */
    if (media_check_csm(file, size, &view) != NULL || view.version != CSM2_VERSION)
        return 0;
    verts = view.verts;
    count = view.tris;
    smooth = view.smooth;

    memcpy(g_temp.verts, view.vert, view.vert_size);
    memcpy(g_temp.tris, view.tri, view.tri_size);
    g_temp.num_verts = (int)verts;
    g_temp.num_tris = (int)count;
    g_temp.num_quads = 0;
    g_temp.num_lines = 0;
    if (view.have_texc)
        memcpy(g_temp.tri_texcoords, view.texc, view.texc_size);
    else
        memset(g_temp.tri_texcoords, 0, (size_t)count * sizeof g_temp.tri_texcoords[0]);
    for (t = 0; t < count; t++)
        g_temp.tri_shading[t] = view.have_shad ? (int32_t)word(view.shad + (size_t)t * 4) : CSM2_FLAT;
    if (view.have_normal)
        memcpy(g_temp.vert_normals, view.normal, view.normal_size);
    else if (smooth)
        make_vertex_normals((int)verts, (int)count);
    memset(g_temp.tri_neighbors, 0xff, (size_t)count * sizeof g_temp.tri_neighbors[0]);
    setupmodel(model, 0);
    return 1;
}

static void put_chunk(void *file, uint32_t tag, const void *data, size_t length)
{
    uint32_t header[2];

    header[0] = tag;
    header[1] = (uint32_t)length;
    os_fwrite(header, 4, 2, file);
    os_fwrite(data, 1, length, file);
}

int csm2_save_work(const char *path)
{
    static const char magic[4] = {'C', 'S', 'M', 'o'};
    uint32_t version = CSM2_VERSION;
    int verts = g_temp.num_verts, tris = g_temp.num_tris, t;
    int smooth = 0;
    void *file;

    if (verts <= 0 || verts > CSM2_MAX_VERTS || tris <= 0 || tris > CSM2_MAX_TRIS)
        return 0;
    file = os_fopen(path, "wb");
    if (file == NULL)
        return 0;
    os_fwrite(magic, 1, 4, file);
    os_fwrite(&version, 4, 1, file);
    put_chunk(file, TAG_VERT, g_temp.verts, (size_t)verts * 12);
    put_chunk(file, TAG_TRIS, g_temp.tris, (size_t)tris * 12);
    put_chunk(file, TAG_TEXC, g_temp.tri_texcoords, (size_t)tris * 24);
    put_chunk(file, TAG_SHAD, g_temp.tri_shading, (size_t)tris * 4);
    for (t = 0; t < tris; t++)
        if (g_temp.tri_shading[t] != CSM2_FLAT)
            smooth = 1;
    if (smooth)
        put_chunk(file, TAG_NORM, g_temp.vert_normals, (size_t)verts * 12);
    os_fclose(file);
    return 1;
}
