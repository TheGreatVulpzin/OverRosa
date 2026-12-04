/* Make every OpenGL object again after the context changes: the shader programs, the frame
 * textures and the textures that have pixels.
 */
#include "render/gl_reload.h"

#include "asset_registry.h"
#include "client.h"
#include "render/frame_textures.h"
#include "render/programs.h"
#include "sr_runtime.h"
#include "textures/upload.h"

/* The textures of the base are below 0x400. The pictures of the mods (the texture registry) go up to
 * ASSET_TEXTURE_END, the end of the OpenGL names. Those entries are empty when no mod uses them. */
#define TEXTURE_COUNT ASSET_TEXTURE_END

/* Rebuild the shader programs and the textures. A texture with a width of 0 is empty and is skipped. */
void __cdecl reloadopengl(void)
{
    int texture;

    setupprogramobjects();
    setupframetextures();
    for (texture = 0; texture < TEXTURE_COUNT; texture++)
        if (((ImageTexture *)cl_data_texture)[texture].width != 0)
            setuptexture(texture);
}
