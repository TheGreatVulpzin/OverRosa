/* The model files of the client (.csm): the mesh of a game model in a file of the model folder.
 *
 * The file starts with the 4 letters CSMo and the version 1. Then come the number of vertices, the
 * floats of a vertex and the number of triangles. Then come the arrays as raw floats and integers:
 * vertex places, vertex normals and vertex tangents, then the triangles, their normals and their
 * neighbors.
 *
 * A file is not trusted. The reader checks the size of the file against the counts, the counts
 * against the size of the model in work, every triangle index against the vertex count and every
 * float for a finite value. A file that fails any check changes nothing.
 */
#include <stdio.h>
#include "textures/model_files.h"

#include <stdint.h>
#include <string.h>

#include "assets.h"
#include "client.h"
#include "media_check.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "textures/model_chunks.h"
#include "textures/prop_clips.h"
#include "textures/models.h"

#define g_temp cl_data_modeltemp
#define g_models cl_data_model

#define CSM_VERSION 1
#define CSM_MAGIC_SIZE 4
#define CSM_FOLDER "model"
#define CSM_PARENT ".."

/* The arrays of the model in work have 8192 entries each. */
#define CSM_MAX_VERTS CONTENT_MODEL_MAX_VERTS
#define CSM_MAX_TRIS CONTENT_MODEL_MAX_TRIS
#define CSM_MODEL_COUNT 1024
#define CSM_HEADER_SIZE 20
#define CSM_VEC_SIZE 12
/* Three arrays of vertices and three arrays of triangles, 12 bytes for each entry. */
#define CSM_MAX_FILE (CSM_HEADER_SIZE + 3 * CSM_VEC_SIZE * (CSM_MAX_VERTS + CSM_MAX_TRIS))
#define CSM_PATH_SIZE 64
#define CSM_SHADE_SMOOTH (-1)

/* Write a game model to a file of the model folder. Nothing is written when the file does not open. */
void __cdecl savemodelcsm(int model, const char *name)
{
    static const char magic[CSM_MAGIC_SIZE] = {'C', 'S', 'M', 'o'};
    const Model *m = &g_models[model];
    int version = CSM_VERSION;
    int changed = os_chdir(CSM_FOLDER);
    char path[0x80];
    void *file;

    strcpy(path, name);
    file = os_fopen(path, "wb");
    if (file != NULL) {
        os_fwrite(magic, 1, CSM_MAGIC_SIZE, file);
        os_fwrite(&version, 4, 1, file);
        os_fwrite(&m->num_verts, 4, 1, file);
        os_fwrite(&m->vertex_floats, 4, 1, file);
        os_fwrite(&m->num_tris, 4, 1, file);
        os_fwrite(m->verts, 4, (size_t)(m->num_verts * 3), file);
        os_fwrite(m->vert_normals, 4, (size_t)(m->num_verts * 3), file);
        os_fwrite(m->vert_tangents, 4, (size_t)(m->num_verts * 3), file);
        os_fwrite(m->tris, 4, (size_t)(m->num_tris * 3), file);
        os_fwrite(m->tri_normals, 4, (size_t)(m->num_tris * 3), file);
        os_fwrite(m->tri_neighbors, 4, (size_t)(m->num_tris * 3), file);
        os_fclose(file);
    }
    if (changed == 0)
        os_chdir(CSM_PARENT);
}

/* A name is letters, digits, underscore, minus and dot. It has no folder part and no two dots. */
static int csm_name_ok(const char *name)
{
    size_t length = strlen(name);
    size_t i;

    if (length == 0 || length >= CSM_PATH_SIZE - sizeof CSM_FOLDER - 1)
        return 0;
    for (i = 0; i < length; i++) {
        unsigned char c = (unsigned char)name[i];
        int plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');

        if (!plain && c != '_' && c != '-' && c != '.')
            return 0;
    }
    return strstr(name, "..") == NULL;
}

static uint32_t csm_word(const uint8_t *bytes)
{
    uint32_t value;

    memcpy(&value, bytes, sizeof value);
    return value;
}

/* Read a model file of the model folder into the model in work and store it as a game model. The
 * result is 1 when the file passes every check, and 0 for every other case. A file that fails a
 * check changes nothing. The normals, the tangents and the neighbors of the triangles are read but
 * the triangles get new neighbors, and all triangles are smooth shaded with zero texture
 * coordinates. */
int __cdecl loadmodelcsm(int model, const char *name)
{
    char path[CSM_PATH_SIZE];

    if (model < 0 || model >= CSM_MODEL_COUNT || name == NULL || !csm_name_ok(name))
        return 0;
    snprintf(path, sizeof path, CSM_FOLDER "/%s", name);
    return loadmodelcsm_file(model, path);
}

int loadmodelcsm_file(int model, const char *path)
{
    static uint8_t buffer[CSM2_MAX_FILE + 1];
    uint32_t verts, tris;
    size_t got;
    CsmView view;
    void *file;

    if (model < 0 || model >= CSM_MODEL_COUNT || path == NULL)
        return 0;
    /* The slot gets a new model, so a clip of the old one does not apply. */
    prop_clips_unregister(model);
    file = asset_open(path);
    if (file == NULL)
        return 0;
    got = os_fread(buffer, 1, sizeof buffer, file);
    os_fclose(file);
    /* Version 2 has chunks and texture coordinates (model_chunks.c). */
    if (got >= 8 && memcmp(buffer, "CSMo", CSM_MAGIC_SIZE) == 0 && csm_word(buffer + 4) == 2)
    {
            const int loaded = csm2_load(model, buffer, got);

            if (loaded)
                prop_clips_register(model, buffer, got);
            return loaded;
        }
    /* The same rules as the host checks before it offers a model (media_check.c). */
    if (media_check_csm(buffer, got, &view) != NULL || view.version != CSM_VERSION)
        return 0;
    verts = view.verts;
    tris = view.tris;
    memcpy(g_temp.verts, view.vert, view.vert_size);
    memcpy(g_temp.vert_normals, view.normal, view.vert_size);
    memcpy(g_temp.vert_tangents, view.tangent, view.vert_size);
    memcpy(g_temp.tris, view.tri, view.tri_size);
    g_temp.num_verts = (int)verts;
    g_temp.num_tris = (int)tris;
    g_temp.num_quads = 0;
    g_temp.num_lines = 0;
    memset(g_temp.tri_texcoords, 0, (size_t)tris * sizeof g_temp.tri_texcoords[0]);
    memset(g_temp.tri_neighbors, 0xff, (size_t)tris * sizeof g_temp.tri_neighbors[0]);
    {
        uint32_t t;

        for (t = 0; t < tris; t++)
            g_temp.tri_shading[t] = CSM_SHADE_SMOOTH;
    }
    setupmodel(model, 0);
    return 1;
}
