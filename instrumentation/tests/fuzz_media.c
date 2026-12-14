/* The fuzzer of the shared file rules (libFuzzer with AddressSanitizer): models, sounds and pictures
 * and compressed pictures (src/common/media_check.c) and the map files (src/common/map_check.c). The first byte of the input picks the rule, and the rest is the file. The input goes
 * to the check in a buffer of exactly its size, so a read past the end is an error. A model that passes is read
 * through its view, to prove that every pointer and size of the view stay inside the file. Build and run it with
 * tools\overfuzz.ps1. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/dds_decode.h"
#include "../../src/common/map_check.h"
#include "../../src/common/media_check.h"

static volatile uint32_t sink;

static void touch(const uint8_t *at, size_t size)
{
    size_t i;

    if (at == NULL)
        return;
    for (i = 0; i < size; i++)
        sink += at[i];
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t *file;
    CsmView view;
    DdsView dds;
    size_t length;

    if (size < 1)
        return 0;
    length = size - 1;
    file = malloc(length == 0 ? 1 : length);
    if (file == NULL)
        return 0;
    memcpy(file, data + 1, length);
    switch (data[0] % 7) {
    case 0:
        if (media_check_csm(file, length, &view) == NULL) {
            touch(view.vert, view.vert_size);
            touch(view.tri, view.tri_size);
            touch(view.normal, view.version == 1 ? view.vert_size : view.normal_size);
            touch(view.tangent, view.version == 1 ? view.vert_size : 0);
            touch(view.texc, view.texc_size);
            touch(view.shad, view.shad_size);
            if (view.verts == 0 || view.tris == 0 || view.verts > MEDIA_CSM_MAX_VERTS || view.tris > MEDIA_CSM_MAX_TRIS)
                abort();
        }
        break;
    case 1:
        media_check_wav(file, length);
        break;
    case 2:
        media_check_png(file, length);
        break;
    case 3:
        map_check_block(file, length);
        break;
    case 6:
        /* A file that passes is read through its view and decoded, so every level must lie inside the file and the points must fit the
         * sides. The decoder writes into a buffer of exactly the size of the level, so a write past it is an error too. */
        if (media_check_dds(file, length, &dds) == NULL) {
            unsigned level;
            uint32_t w = dds.width, h = dds.height;

            if (dds.width == 0 || dds.height == 0 || dds.width > MEDIA_PNG_MAX_SIDE || dds.height > MEDIA_PNG_MAX_SIDE || dds.levels == 0 ||
                dds.levels > MEDIA_DDS_MAX_LEVELS)
                abort();
            for (level = 0; level < dds.levels; level++) {
                size_t points = (size_t)w * h * 4;
                uint8_t *out;

                if (dds.level_size[level] != media_dds_level_size(w, h, dds.format) || dds.level[level] < file ||
                    dds.level[level] + dds.level_size[level] > file + length)
                    abort();
                touch(dds.level[level], dds.level_size[level]);
                /* A big level is decoded only for the first levels that fit in 4 MB of points, so the fuzzer stays fast. */
                if (points <= (size_t)4 * 1024 * 1024) {
                    out = malloc(points);
                    if (out == NULL)
                        abort();
                    dds_decode_level(dds.level[level], w, h, dds.format, out);
                    touch(out, points);
                    free(out);
                    /* The client turns a copy of each level, so the copy has exactly the size of the level. */
                    {
                        uint8_t *copy = malloc(dds.level_size[level]);

                        if (copy == NULL)
                            abort();
                        memcpy(copy, dds.level[level], dds.level_size[level]);
                        dds_flip_level(copy, w, h, dds.format);
                        touch(copy, dds.level_size[level]);
                        free(copy);
                    }
                }
                w = w > 1 ? w >> 1 : 1;
                h = h > 1 ? h >> 1 : 1;
            }
        }
        break;
    case 4:
        map_check_building(file, length);
        break;
    default:
        map_check_city(file, length);
        break;
    }
    free(file);
    return 0;
}
