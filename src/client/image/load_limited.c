/* PNG loading for files that come from outside the game folder (a server, a mod).
 *
 * The loader of the game finds the format from the content and accepts six formats. A file from
 * outside is not trusted: it may be any of them, and it may ask for a very large image. This loader
 * takes PNG only and checks the size in the header before the decoder runs.
 */
#include "image/load_limited.h"

#include <limits.h>
#include <string.h>

#include "image/load.h"

enum { PNG_SIGNATURE_SIZE = 8, PNG_HEADER_END = 33, PNG_HEADER_LENGTH = 13, BYTES_PER_PIXEL = 4 };

static const uint8_t png_signature[PNG_SIGNATURE_SIZE] = {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};

static uint32_t read_big_endian(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

uint8_t *load_png_limited(const uint8_t *buffer, size_t length, uint32_t max_side, uint32_t max_bytes,
                          int *x, int *y, int *comp, int requested)
{
    uint32_t width, height;
    uint8_t *pixels;

    if (buffer == NULL || x == NULL || y == NULL || comp == NULL || length < PNG_HEADER_END || length > INT_MAX)
        return NULL;
    if (memcmp(buffer, png_signature, PNG_SIGNATURE_SIZE) != 0)
        return NULL;
    if (read_big_endian(buffer + 8) != PNG_HEADER_LENGTH || memcmp(buffer + 12, "IHDR", 4) != 0)
        return NULL;
    width = read_big_endian(buffer + 16);
    height = read_big_endian(buffer + 20);
    if (width == 0 || height == 0 || width > max_side || height > max_side)
        return NULL;
    if ((uint64_t)width * height * BYTES_PER_PIXEL > max_bytes)
        return NULL;
    pixels = stbi_png_load_from_memory(buffer, (int)length, x, y, comp, requested);
    if (pixels != NULL && ((uint32_t)*x != width || (uint32_t)*y != height)) {
        stbi_image_free(pixels);
        return NULL;
    }
    return pixels;
}
