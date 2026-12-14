#include "dds_decode.h"

#include "media_check.h"

static void color_565(uint32_t value, uint8_t out[3])
{
    uint32_t r = value >> 11 & 31u, g = value >> 5 & 63u, b = value & 31u;

    out[0] = (uint8_t)(r << 3 | r >> 2);
    out[1] = (uint8_t)(g << 2 | g >> 4);
    out[2] = (uint8_t)(b << 3 | b >> 2);
}

/* The four colors of a color block. A DXT5 block always has four. A DXT1 block has three and a transparent one when the first end point
 * is not larger than the second. */
static void block_palette(const uint8_t *block, int format, uint8_t palette[4][4])
{
    uint32_t c0 = (uint32_t)block[0] | (uint32_t)block[1] << 8, c1 = (uint32_t)block[2] | (uint32_t)block[3] << 8;
    int k, i;

    color_565(c0, palette[0]);
    color_565(c1, palette[1]);
    palette[0][3] = palette[1][3] = 255;
    if (c0 > c1 || format == MEDIA_DDS_DXT5) {
        for (k = 0; k < 3; k++) {
            palette[2][k] = (uint8_t)((2 * palette[0][k] + palette[1][k]) / 3);
            palette[3][k] = (uint8_t)((palette[0][k] + 2 * palette[1][k]) / 3);
        }
        palette[2][3] = palette[3][3] = 255;
    } else {
        for (k = 0; k < 3; k++) {
            palette[2][k] = (uint8_t)((palette[0][k] + palette[1][k]) / 2);
            palette[3][k] = 0;
        }
        palette[2][3] = 255;
        palette[3][3] = 0;
    }
    for (i = 0; i < 4; i++)
        if (palette[i][3] == 0)
            palette[i][0] = palette[i][1] = palette[i][2] = 0;
}

/* The eight alpha values of an alpha block of DXT5. */
static void alpha_palette(const uint8_t *block, uint8_t alpha[8])
{
    int i;

    alpha[0] = block[0];
    alpha[1] = block[1];
    if (alpha[0] > alpha[1]) {
        for (i = 1; i < 7; i++)
            alpha[i + 1] = (uint8_t)(((7 - i) * alpha[0] + i * alpha[1]) / 7);
    } else {
        for (i = 1; i < 5; i++)
            alpha[i + 1] = (uint8_t)(((5 - i) * alpha[0] + i * alpha[1]) / 5);
        alpha[6] = 0;
        alpha[7] = 255;
    }
}

void dds_decode_level(const uint8_t *blocks, uint32_t width, uint32_t height, int format, uint8_t *out)
{
    uint32_t bx, by, blocks_x = (width + 3u) / 4u, blocks_y = (height + 3u) / 4u;
    size_t block_size = format == MEDIA_DDS_DXT1 ? 8u : 16u;

    for (by = 0; by < blocks_y; by++)
        for (bx = 0; bx < blocks_x; bx++) {
            const uint8_t *block = blocks + ((size_t)by * blocks_x + bx) * block_size;
            const uint8_t *color = format == MEDIA_DDS_DXT1 ? block : block + 8;
            uint8_t palette[4][4], alpha[8];
            uint64_t alpha_bits = 0;
            uint32_t color_bits = (uint32_t)color[4] | (uint32_t)color[5] << 8 | (uint32_t)color[6] << 16 | (uint32_t)color[7] << 24;
            int i, k;

            block_palette(color, format, palette);
            if (format == MEDIA_DDS_DXT5) {
                alpha_palette(block, alpha);
                for (i = 0; i < 6; i++)
                    alpha_bits |= (uint64_t)block[2 + i] << (8 * i);
            }
            for (i = 0; i < 16; i++) {
                uint32_t x = bx * 4u + (uint32_t)(i & 3), y = by * 4u + (uint32_t)(i >> 2);
                const uint8_t *color_point = palette[color_bits >> (2 * i) & 3u];
                uint8_t *point;

                if (x >= width || y >= height)
                    continue;
                point = out + ((size_t)y * width + x) * 4;
                for (k = 0; k < 3; k++)
                    point[k] = color_point[k];
                point[3] = format == MEDIA_DDS_DXT5 ? alpha[alpha_bits >> (3 * i) & 7u] : color_point[3];
            }
        }
}

/* Where each row of a block goes: all 4 rows turn over in a full block row, and the h rows of a short level turn over among themselves. */
static unsigned flipped_row(unsigned row, uint32_t height)
{
    if (height >= 4u)
        return 3u - row;
    return row < height ? (unsigned)height - 1u - row : row;
}

static void flip_block(uint8_t *block, uint32_t height, int format)
{
    uint8_t *color = format == MEDIA_DDS_DXT1 ? block : block + 8;
    uint8_t rows[4];
    unsigned r;

    for (r = 0; r < 4; r++)
        rows[r] = color[4 + flipped_row(r, height)];
    for (r = 0; r < 4; r++)
        color[4 + r] = rows[r];
    if (format == MEDIA_DDS_DXT5) {
        uint64_t bits = 0, turned = 0;

        for (r = 0; r < 6; r++)
            bits |= (uint64_t)block[2 + r] << (8 * r);
        for (r = 0; r < 4; r++)
            turned |= (bits >> (12 * flipped_row(r, height)) & 0xfffu) << (12 * r);
        for (r = 0; r < 6; r++)
            block[2 + r] = (uint8_t)(turned >> (8 * r));
    }
}

void dds_flip_level(uint8_t *blocks, uint32_t width, uint32_t height, int format)
{
    uint32_t blocks_x = (width + 3u) / 4u, blocks_y = (height + 3u) / 4u, x, y;
    size_t block_size = format == MEDIA_DDS_DXT1 ? 8u : 16u;

    for (y = 0; y < blocks_y; y++)
        for (x = 0; x < blocks_x; x++)
            flip_block(blocks + ((size_t)y * blocks_x + x) * block_size, height, format);
    /* The rows of blocks trade places: the first with the last, and so on. */
    for (y = 0; y < blocks_y / 2u; y++)
        for (x = 0; x < blocks_x; x++) {
            uint8_t *a = blocks + ((size_t)y * blocks_x + x) * block_size;
            uint8_t *b = blocks + ((size_t)(blocks_y - 1u - y) * blocks_x + x) * block_size;
            size_t i;

            for (i = 0; i < block_size; i++) {
                uint8_t t = a[i];

                a[i] = b[i];
                b[i] = t;
            }
        }
}

