/* The fuzzer of the shared file rules (libFuzzer with AddressSanitizer): models, sounds and pictures
 * (src/common/media_check.c) and the map files (src/common/map_check.c). The first byte of the input picks the rule, and the rest is the file. The input goes
 * to the check in a buffer of exactly its size, so a read past the end is an error. A model that passes is read
 * through its view, to prove that every pointer and size of the view stay inside the file. Build and run it with
 * tools\overfuzz.ps1. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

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
    size_t length;

    if (size < 1)
        return 0;
    length = size - 1;
    file = malloc(length == 0 ? 1 : length);
    if (file == NULL)
        return 0;
    memcpy(file, data + 1, length);
    switch (data[0] % 6) {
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
