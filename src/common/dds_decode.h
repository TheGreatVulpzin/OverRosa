/* A reader of the blocks of S3TC (DXT1 and DXT5) that gives plain RGBA points. The client uses it when the video card has no S3TC, and the
 * tests and the fuzzer use it to check the encoder of the SDK. It works on memory that media_check_dds accepted. */
#ifndef SR_DDS_DECODE_H
#define SR_DDS_DECODE_H

#include <stddef.h>
#include <stdint.h>

/* Decode one level: "blocks" holds media_dds_level_size(width, height, format) bytes. "out" gets width * height * 4 bytes in the order
 * red, green, blue, alpha, with the first row at the top, as in the file. A DXT1 point that is transparent gets 0 in all four bytes. */
void dds_decode_level(const uint8_t *blocks, uint32_t width, uint32_t height, int format, uint8_t *out);

/* Turn one level upside down in place: the order of the rows of blocks, and the order of the four rows of points inside each block. A DDS
 * file starts with the top row of the picture, and the texture memory of the client starts with the bottom row (the PNG reader of the
 * client does the same), so the client turns each level once when it loads it. The sides must be powers of two, which media_check_dds
 * demands, so a level has a whole number of block rows or fewer than 4 rows in one block row. */
void dds_flip_level(uint8_t *blocks, uint32_t width, uint32_t height, int format);

#endif /* SR_DDS_DECODE_H */
