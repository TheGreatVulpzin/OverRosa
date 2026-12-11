/* The parts of a block of version 3. See block_parts.h. */
#include "block_parts.h"

#include <math.h>
#include <string.h>

#include "asset_core.h"
#include "assets.h"
#include "files.h"
#include "media_check.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "sr_types.h"

#define g_tempmesh sr_data_tempmesh

#define MESH_VERTS ((int)(sizeof ((TempMesh *)0)->verts / sizeof ((TempMesh *)0)->verts[0]))
#define MESH_TRIS ((int)(sizeof ((TempMesh *)0)->tris / sizeof ((TempMesh *)0)->tris[0]))

static float read_float(const uint8_t *bytes)
{
    float value;

    memcpy(&value, bytes, sizeof value);
    return value;
}

static int32_t read_int(const uint8_t *bytes)
{
    int32_t value;

    memcpy(&value, bytes, sizeof value);
    return value;
}

/* Turn a vector "turns" quarter turns about the Y axis, as area_block_rotatesurface does for a block: x becomes -z and z becomes x. */
static vec3 turn(vec3 v, int turns)
{
    while (turns-- > 0) {
        float x = v.x;

        v.x = -v.z;
        v.z = x;
    }
    return v;
}

static vec3 read_vec(const uint8_t *bytes)
{
    vec3 v;

    v.x = read_float(bytes);
    v.y = read_float(bytes + 4);
    v.z = read_float(bytes + 8);
    return v;
}

static int add_part(const BlockMeshPart *part)
{
    static uint8_t buffer[MEDIA_CSM2_MAX_FILE + 1];
    const AssetRegistry *registry = asset_core_registry(ASSET_KIND_MODEL);
    char path[ASSET_PATH_SIZE];
    CsmView view;
    void *file;
    size_t got;
    int number;
    uint32_t t, c;

    if (registry == NULL || (number = asset_registry_find_key(registry, part->model)) < 0 ||
        asset_core_registry_file(ASSET_KIND_MODEL, number, path, sizeof path) != 1)
        return 0;
    file = asset_open(path);
    if (file == NULL)
        return 0;
    got = os_fread(buffer, 1, sizeof buffer, file);
    os_fclose(file);
    memset(&view, 0, sizeof view);
    if (media_check_csm(buffer, got, &view) != NULL || view.tris == 0)
        return 0;
    /* Each triangle has its own 3 vertices, because the texture coordinates are for each corner of a triangle. */
    if (g_tempmesh.num_verts + 3 * (int)view.tris > MESH_VERTS || g_tempmesh.num_tris + (int)view.tris > MESH_TRIS)
        return 0;
    for (t = 0; t < view.tris; t++) {
        int corner[3], base = g_tempmesh.num_verts, tri = g_tempmesh.num_tris;
        const vec3 along_x = {1.0f, 0.0f, 0.0f};
        vec3 p[3], face, n;
        int ok = 1;

        for (c = 0; c < 3; c++) {
            corner[c] = read_int(view.tri + (size_t)t * 12 + c * 4);
            if (corner[c] < 0 || (uint32_t)corner[c] >= view.verts)
                ok = 0;
        }
        if (!ok)
            continue;
        for (c = 0; c < 3; c++) {
            vec3 v = read_vec(view.vert + (size_t)corner[c] * 12);

            v = turn(v, part->turn);
            p[c].x = v.x * part->scale + part->pos[0];
            p[c].y = v.y * part->scale + part->pos[1];
            p[c].z = v.z * part->scale + part->pos[2];
        }
        face.x = (p[1].y - p[0].y) * (p[2].z - p[0].z) - (p[1].z - p[0].z) * (p[2].y - p[0].y);
        face.y = (p[1].z - p[0].z) * (p[2].x - p[0].x) - (p[1].x - p[0].x) * (p[2].z - p[0].z);
        face.z = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[1].y - p[0].y) * (p[2].x - p[0].x);
        {
            float length = sqrtf(face.x * face.x + face.y * face.y + face.z * face.z);

            if (length > 0.0f) {
                face.x /= length;
                face.y /= length;
                face.z /= length;
            }
        }
        for (c = 0; c < 3; c++) {
            int v = base + (int)c;

            g_tempmesh.verts[v] = p[c];
            /* The meaning of the per vertex vectors of a version 1 file is not settled, so such a part gets the normal of its face.
             * A version 2 file has a NORM chunk: a triangle that is not flat takes the normal of the vertex, which smooths the
             * surface. The tangent is fixed. */
            n = face;
            if (view.have_normal && (!view.have_shad || read_int(view.shad + (size_t)t * 4) != MEDIA_CSM2_FLAT)) {
                vec3 smooth = turn(read_vec(view.normal + (size_t)corner[c] * 12), part->turn);
                float length = sqrtf(smooth.x * smooth.x + smooth.y * smooth.y + smooth.z * smooth.z);

                if (length > 0.0f) {
                    n.x = smooth.x / length;
                    n.y = smooth.y / length;
                    n.z = smooth.z / length;
                }
            }
            g_tempmesh.tangents[v] = turn(along_x, part->turn);
            g_tempmesh.normals[v] = n;
            g_tempmesh.uvs[v].x = view.have_texc ? read_float(view.texc + (size_t)t * 24 + c * 8) : 0.0f;
            g_tempmesh.uvs[v].y = view.have_texc ? read_float(view.texc + (size_t)t * 24 + c * 8 + 4) : 0.0f;
            g_tempmesh.uvs[v].z = 0.0f;
            g_tempmesh.tris[tri].verts[c] = v;
        }
        g_tempmesh.tri_slots[tri] = part->slot;
        g_tempmesh.num_verts += 3;
        g_tempmesh.num_tris++;
    }
    return 1;
}

int block_parts_add(const BlockChunks *chunks)
{
    int i, added = 0;

    for (i = 0; i < chunks->part_count; i++)
        added += add_part(&chunks->parts[i]);
    return added;
}
