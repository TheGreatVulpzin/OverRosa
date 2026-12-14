/* A compressed picture of a mod (.dds) in a number of the texture registry.
 *
 * The file is checked as a whole by media_check_dds before anything is read from it: the sides, the number of levels, and that the bytes
 * are exactly the blocks of every level. The texture record then keeps a copy of each level. The pixels are not decoded on the client
 * when the video card has S3TC, so a picture of 2048 by 2048 takes a quarter of the memory in the card and in the game. */
#include "textures/registry_dds.h"

#include <string.h>

#include "assets.h"
#include "client.h"
#include "dds_decode.h"
#include "media_check.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "textures/textures.h"
#include "textures/upload.h"

#define g_textures cl_data_texture

enum {
    GL_RGBA = 0x1908,
    GL_CLAMP_TO_EDGE = 0x812f,
    GL_LINEAR = 0x2601,
    GL_LINEAR_MIPMAP_LINEAR = 0x2703,
    GL_DXT1 = 0x83f1,
    GL_DXT5 = 0x83f3,
    TEXTURE_LEVELS = 16
};

int registry_dds_sniff(const uint8_t *bytes, size_t size)
{
    return size >= 4 && memcmp(bytes, "DDS ", 4) == 0;
}

void registry_dds_release(int texture)
{
    Texture *t = &g_textures[texture];
    int level;

    if (t->internal_format != GL_DXT1 && t->internal_format != GL_DXT5)
        return;
    for (level = 1; level < TEXTURE_LEVELS; level++) {
        os_free(t->levels[level]);
        t->levels[level] = NULL;
    }
}

int registry_dds_load(int texture, const uint8_t *file, size_t size, int wrap)
{
    DdsView view;
    Texture *t;
    unsigned level;
    uint32_t w, h;

    if (texture < 0 || texture >= SR_GL_TEXTURES || media_check_dds(file, size, &view) != NULL)
        return 0;
    t = &g_textures[texture];
    registry_dds_release(texture);
    w = view.width;
    h = view.height;
    if (texture_s3tc_available()) {
        os_free(t->levels[0]);
        t->levels[0] = NULL;
        t->width = (int)view.width;
        t->height = (int)view.height;
        t->num_levels = (int)view.levels;
        t->format = GL_RGBA;
        t->internal_format = view.format == MEDIA_DDS_DXT1 ? GL_DXT1 : GL_DXT5;
        t->min_filter = view.levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR;
        for (level = 0; level < view.levels; level++) {
            t->levels[level] = os_malloc(view.level_size[level]);
            memcpy(t->levels[level], view.level[level], view.level_size[level]);
            dds_flip_level((uint8_t *)t->levels[level], w, h, view.format);
            w = w > 1u ? w >> 1 : 1u;
            h = h > 1u ? h >> 1 : 1u;
        }
    } else {
        /* The card cannot take blocks: decode the first level, as a PNG of the same size would be. */
        size_t bytes = (size_t)view.width * view.height * 4;
        uint8_t *points = os_malloc(bytes);

        uint8_t *first = os_malloc(view.level_size[0]);

        memcpy(first, view.level[0], view.level_size[0]);
        dds_flip_level(first, view.width, view.height, view.format);
        dds_decode_level(first, view.width, view.height, view.format, points);
        os_free(first);
        os_free(t->levels[0]);
        t->levels[0] = (uint32_t *)points;
        t->width = (int)view.width;
        t->height = (int)view.height;
        t->num_levels = 1;
        t->format = GL_RGBA;
        t->internal_format = GL_RGBA;
        t->min_filter = GL_LINEAR;
    }
    t->spare = 0;
    t->wrap_s = wrap;
    t->wrap_t = wrap;
    t->mag_filter = GL_LINEAR;
    setuptexture(texture);
    return 1;
}

int registry_dds_load_file(int texture, const char *path, int wrap)
{
    static uint8_t buffer[MEDIA_DDS_MAX_FILE + 1];
    void *handle = asset_open(path);
    size_t got;

    if (handle == NULL)
        return 0;
    got = os_fread(buffer, 1, sizeof buffer, handle);
    os_fclose(handle);
    return got <= MEDIA_DDS_MAX_FILE && registry_dds_sniff(buffer, got) && registry_dds_load(texture, buffer, got, wrap);
}

