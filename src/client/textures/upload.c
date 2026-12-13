/* The upload of a texture to OpenGL: the filter and wrap parameters, then every level of pixels. */
#include "textures/upload.h"

#include <string.h>

#include "client.h"
#include "sr_runtime.h"
#include "textures/opengl.h"

#define g_textures cl_data_texture

#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_UNSIGNED_BYTE 0x1401
#define GL_EXTENSIONS 0x1f03
#define GL_TEXTURE_MAX_LEVEL 0x813d
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83f1
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83f3

typedef void(__stdcall *CompressedTexImage2D)(uint32_t target, int level, uint32_t format, int width, int height, int border, int size,
                                              const void *data);
void *__stdcall wglGetProcAddress(const char *name);

static CompressedTexImage2D compressed_image;

int texture_s3tc_available(void)
{
    static int known;
    static int available;

    if (!known) {
        const char *list = (const char *)glGetString(GL_EXTENSIONS);
        /* A name that only starts like the one that we look for must not count, so a space or the end must come after it. */
        const char *at = list != NULL ? strstr(list, "GL_EXT_texture_compression_s3tc") : NULL;

        compressed_image = (CompressedTexImage2D)wglGetProcAddress("glCompressedTexImage2D");
        available = at != NULL && (at == list || at[-1] == ' ') && (at[31] == ' ' || at[31] == 0) && compressed_image != NULL;
        known = 1;
    }
    return available;
}

/* The size in bytes of a level of S3TC: blocks of 4 by 4 points, 8 bytes for DXT1 and 16 bytes for DXT5. */
static int compressed_level_size(int width, int height, int internal_format)
{
    return ((width + 3) / 4) * ((height + 3) / 4) * (internal_format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT ? 8 : 16);
}


/* Bind a texture and give OpenGL its parameters and the pixels of each level. A level is half the
 * size of the level before it. */
void __cdecl setuptexture(int texture)
{
    const Texture *record = &g_textures[texture];
    int level;

    glBindTexture(GL_TEXTURE_2D, record->gl_name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, record->wrap_s);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, record->wrap_t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, record->mag_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, record->min_filter);
    if (record->internal_format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT || record->internal_format == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT) {
        /* The levels hold blocks (registry_dds.c). A card with no S3TC never gets such a texture, and a texture with a
         * wrong number of levels is left out, so no call reads past the blocks. */
        if (!texture_s3tc_available() || record->num_levels < 1 || record->num_levels > 13)
            return;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, record->num_levels - 1);
        for (level = 0; level < record->num_levels; ++level) {
            int width = record->width >> level > 0 ? record->width >> level : 1;
            int height = record->height >> level > 0 ? record->height >> level : 1;

            compressed_image(GL_TEXTURE_2D, level, (uint32_t)record->internal_format, width, height, 0,
                             compressed_level_size(width, height, record->internal_format), record->levels[level]);
        }
        return;
    }
    for (level = 0; level < record->num_levels; ++level)
        glTexImage2D(GL_TEXTURE_2D, level, record->internal_format, record->width >> (level & 0x1f),
                     record->height >> (level & 0x1f), 0, (uint32_t)record->format, GL_UNSIGNED_BYTE,
                     record->levels[level]);
}
