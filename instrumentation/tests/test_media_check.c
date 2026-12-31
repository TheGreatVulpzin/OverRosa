/* Test of the shared rules for models, sounds and pictures (src/common/media_check.c), and of the deep scan of the
 * host catalog that uses them. It builds each file in memory. It needs no game file and no window. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dds_decode.h"
#include "host_catalog.h"
#include "map_check.h"
#include "media_check.h"

static int checks;
static int failures;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

static void put_le(uint8_t *at, uint32_t value)
{
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
    at[2] = (uint8_t)(value >> 16);
    at[3] = (uint8_t)(value >> 24);
}

static void put_be(uint8_t *at, uint32_t value)
{
    at[0] = (uint8_t)(value >> 24);
    at[1] = (uint8_t)(value >> 16);
    at[2] = (uint8_t)(value >> 8);
    at[3] = (uint8_t)value;
}

static void put_f32(uint8_t *at, float value)
{
    uint32_t bits;

    memcpy(&bits, &value, 4);
    put_le(at, bits);
}

/* ---- models ---- */

#define MODEL_MAX 300000
#define MAP_MAX (1024 * 1024 + 4096)

typedef struct Buffer {
    uint8_t bytes[MODEL_MAX];
    size_t size;
} Buffer;

/* A model of version 1 with "verts" vertices and "tris" triangles. */
static void make_csm1(Buffer *buffer, uint32_t verts, uint32_t tris)
{
    size_t size = 20 + (size_t)36 * (verts + tris), i;

    memset(buffer, 0, sizeof *buffer);
    memcpy(buffer->bytes, "CSMo", 4);
    put_le(buffer->bytes + 4, 1);
    put_le(buffer->bytes + 8, verts);
    put_le(buffer->bytes + 16, tris);
    for (i = 0; i < (size_t)verts * 9; i++)
        put_f32(buffer->bytes + 20 + i * 4, (float)i);
    for (i = 0; i < (size_t)tris * 3; i++)
        put_le(buffer->bytes + 20 + (size_t)verts * 36 + i * 4, (uint32_t)(i % verts));
    buffer->size = size;
}

static size_t add_chunk(Buffer *buffer, size_t at, const char *tag, uint32_t length)
{
    memcpy(buffer->bytes + at, tag, 4);
    put_le(buffer->bytes + at + 4, length);
    return at + 8;
}

/* A model of version 2: three vertices, one triangle, optional chunks. */
static void make_csm2(Buffer *buffer, int texc, int shad, int norm)
{
    size_t at = 8, i;

    memset(buffer, 0, sizeof *buffer);
    memcpy(buffer->bytes, "CSMo", 4);
    put_le(buffer->bytes + 4, 2);
    at = add_chunk(buffer, at, "VERT", 36);
    for (i = 0; i < 9; i++)
        put_f32(buffer->bytes + at + i * 4, (float)i);
    at += 36;
    at = add_chunk(buffer, at, "TRIS", 12);
    put_le(buffer->bytes + at, 0);
    put_le(buffer->bytes + at + 4, 1);
    put_le(buffer->bytes + at + 8, 2);
    at += 12;
    if (texc) {
        at = add_chunk(buffer, at, "TEXC", 24);
        at += 24;
    }
    if (shad) {
        at = add_chunk(buffer, at, "SHAD", 4);
        put_le(buffer->bytes + at, (uint32_t)-2);
        at += 4;
    }
    if (norm) {
        at = add_chunk(buffer, at, "NORM", 36);
        at += 36;
    }
    buffer->size = at;
}

static void test_models(void)
{
    static Buffer m;
    CsmView view;

    make_csm1(&m, 3, 1);
    check("csm1: good", media_check_csm(m.bytes, m.size, &view) == NULL && view.version == 1 && view.verts == 3 && view.tris == 1);
    make_csm1(&m, 3, 1);
    check("csm1: short by one byte", media_check_csm(m.bytes, m.size - 1, NULL) != NULL);
    check("csm1: long by one byte", media_check_csm(m.bytes, m.size + 1, NULL) != NULL);
    make_csm1(&m, 3, 1);
    put_le(m.bytes + 8, 0);
    check("csm1: no vertex", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm1(&m, 3, 1);
    put_le(m.bytes + 8, 0xffffffffu);
    check("csm1: huge vertex count", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm1(&m, 3, 1);
    put_le(m.bytes + 20, 0x7f800000u);
    check("csm1: infinity", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm1(&m, 3, 1);
    put_le(m.bytes + 20, 0x7fc00000u);
    check("csm1: not a number", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm1(&m, 3, 1);
    put_le(m.bytes + 20 + 3 * 36, 3);
    check("csm1: triangle past the vertices", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm1(&m, 3, 8192);
    check("csm1: 8192 triangles are the most", media_check_csm(m.bytes, m.size, NULL) == NULL);
    make_csm1(&m, 3, 8193);
    check("csm1: 8193 triangles are too many", media_check_csm(m.bytes, m.size, NULL) != NULL);
    check("csm: empty", media_check_csm(m.bytes, 0, NULL) != NULL);
    check("csm: null", media_check_csm(NULL, 100, NULL) != NULL);
    m.bytes[0] = 'X';
    check("csm: wrong tag", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm1(&m, 3, 1);
    put_le(m.bytes + 4, 3);
    check("csm: version 3", media_check_csm(m.bytes, m.size, NULL) != NULL);

    make_csm2(&m, 0, 0, 0);
    check("csm2: good", media_check_csm(m.bytes, m.size, &view) == NULL && view.version == 2 && view.verts == 3 && !view.smooth);
    make_csm2(&m, 1, 1, 1);
    check("csm2: all chunks", media_check_csm(m.bytes, m.size, &view) == NULL && view.have_texc && view.have_shad && view.have_normal);
    make_csm2(&m, 0, 1, 0);
    put_le(m.bytes + m.size - 4, 1);
    check("csm2: smooth shading", media_check_csm(m.bytes, m.size, &view) == NULL && view.smooth);
    make_csm2(&m, 0, 1, 0);
    put_le(m.bytes + m.size - 4, 7);
    check("csm2: shading out of range", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm2(&m, 0, 0, 0);
    check("csm2: cut chunk", media_check_csm(m.bytes, m.size - 5, NULL) != NULL);
    make_csm2(&m, 0, 0, 0);
    put_le(m.bytes + 12, 0x7fffffffu);
    check("csm2: chunk longer than the file", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm2(&m, 0, 0, 0);
    memcpy(m.bytes + 8 + 8 + 36, "VERT", 4);
    check("csm2: chunk twice", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm2(&m, 0, 0, 0);
    memcpy(m.bytes + 8 + 8 + 36, "XXXX", 4);
    check("csm2: no TRIS chunk", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm2(&m, 0, 0, 0);
    put_le(m.bytes + m.size - 4, 3);
    check("csm2: triangle past the vertices", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm2(&m, 1, 0, 0);
    put_le(m.bytes + m.size - 28 + 4, 0);
    check("csm2: TEXC with a wrong size", media_check_csm(m.bytes, m.size - 4, NULL) != NULL);
}

/* ---- sounds ---- */

static void make_wav(Buffer *buffer, int channels, int rate, int bits, uint32_t data_length)
{
    size_t at = 12;

    memset(buffer, 0, sizeof *buffer);
    memcpy(buffer->bytes, "RIFF", 4);
    memcpy(buffer->bytes + 8, "WAVE", 4);
    memcpy(buffer->bytes + at, "fmt ", 4);
    put_le(buffer->bytes + at + 4, 16);
    buffer->bytes[at + 8] = 1;
    buffer->bytes[at + 10] = (uint8_t)channels;
    put_le(buffer->bytes + at + 12, (uint32_t)rate);
    buffer->bytes[at + 22] = (uint8_t)bits;
    at += 24;
    memcpy(buffer->bytes + at, "data", 4);
    put_le(buffer->bytes + at + 4, data_length);
    buffer->size = at + 8 + data_length;
    put_le(buffer->bytes + 4, (uint32_t)buffer->size - 8);
}

static void test_sounds(void)
{
    static Buffer w;

    make_wav(&w, 1, 22050, 16, 200);
    check("wav: good", media_check_wav(w.bytes, w.size) == NULL);
    make_wav(&w, 1, 8000, 8, 100);
    check("wav: good 8 bit", media_check_wav(w.bytes, w.size) == NULL);
    make_wav(&w, 2, 22050, 16, 200);
    check("wav: stereo", media_check_wav(w.bytes, w.size) == NULL && media_check_sound(w.bytes, w.size) == NULL);
    make_wav(&w, 3, 22050, 16, 240);
    check("wav: three channels", media_check_wav(w.bytes, w.size) != NULL);
    make_wav(&w, 1, 3999, 16, 200);
    check("wav: rate too low", media_check_wav(w.bytes, w.size) != NULL);
    make_wav(&w, 1, 96001, 16, 200);
    check("wav: rate too high", media_check_wav(w.bytes, w.size) != NULL);
    make_wav(&w, 1, 22050, 24, 200);
    check("wav: 24 bit", media_check_wav(w.bytes, w.size) != NULL);
    make_wav(&w, 1, 22050, 16, 0);
    check("wav: no samples", media_check_wav(w.bytes, w.size) != NULL);
    make_wav(&w, 1, 22050, 16, 200);
    check("wav: data cut", media_check_wav(w.bytes, w.size - 1) != NULL);
    make_wav(&w, 1, 22050, 16, 200);
    w.bytes[20] = 3;
    check("wav: float format", media_check_wav(w.bytes, w.size) != NULL);
    make_wav(&w, 1, 22050, 16, 200);
    memcpy(w.bytes + 36, "junk", 4);
    check("wav: no data chunk", media_check_wav(w.bytes, w.size) != NULL);
    check("wav: too short for a header", media_check_wav(w.bytes, 8) != NULL);
    check("wav: rule for one hour", media_wav_rules_ok(8000, 1, 1, 8000 * 3600) && !media_wav_rules_ok(8000, 1, 1, 8000 * 3600 + 1) && media_wav_rules_ok(8000, 1, 2, 8000 * 3600 + 1));
}

/* Add one page with one packet. */
static void ogg_page_add(Buffer *buffer, int flags, uint32_t granule, uint32_t number, const void *packet, size_t size)
{
    uint8_t *at = buffer->bytes + buffer->size;

    memcpy(at, "OggS", 4);
    at[5] = (uint8_t)flags;
    put_le(at + 6, granule);
    put_le(at + 14, 77);
    put_le(at + 18, number);
    at[26] = 1;
    at[27] = (uint8_t)size;
    memcpy(at + 28, packet, size);
    buffer->size += 28 + size;
}

static void make_ogg(Buffer *buffer, int channels, uint32_t rate, uint32_t frames)
{
    uint8_t head[30] = {1, 'v', 'o', 'r', 'b', 'i', 's'};

    memset(buffer, 0, sizeof *buffer);
    head[11] = (uint8_t)channels;
    put_le(head + 12, rate);
    head[28] = 0xb8;
    head[29] = 1;
    ogg_page_add(buffer, 2, 0, 0, head, sizeof head);
    ogg_page_add(buffer, 0, 0, 1, "tags", 4);
    ogg_page_add(buffer, 4, frames, 2, "sound", 5);
}

static void test_ogg(void)
{
    static Buffer o;
    enum { FIRST = 58, SECOND = 90 }; /* where the second and the third page start */
    MediaOgg found;
    size_t i, bad = 0;

    make_ogg(&o, 2, 48000, 96000);
    check("ogg: good", media_check_ogg(o.bytes, o.size, &found) == NULL && found.channels == 2 && found.rate == 48000 && found.frames == 96000);
    check("ogg: the check of a sound knows it", media_check_sound(o.bytes, o.size) == NULL && media_check_wav(o.bytes, o.size) != NULL);
    for (i = 0; i < o.size; i++)
        bad += media_check_ogg(o.bytes, i, NULL) == NULL && i != SECOND;
    check("ogg: a file that is cut", bad == 0);
    o.bytes[o.size] = 'x';
    check("ogg: data after the last page", media_check_ogg(o.bytes, o.size + 1, NULL) != NULL);
    make_ogg(&o, 3, 48000, 96000);
    check("ogg: three channels", media_check_ogg(o.bytes, o.size, NULL) != NULL);
    make_ogg(&o, 1, 3999, 96000);
    check("ogg: rate too low", media_check_ogg(o.bytes, o.size, NULL) != NULL);
    make_ogg(&o, 1, 8000, 8000 * 3600);
    check("ogg: one hour", media_check_ogg(o.bytes, o.size, NULL) == NULL);
    make_ogg(&o, 1, 8000, 8000 * 3600 + 1);
    check("ogg: more than one hour", media_check_ogg(o.bytes, o.size, NULL) != NULL);
    make_ogg(&o, 1, 8000, 0);
    check("ogg: no samples", media_check_ogg(o.bytes, o.size, NULL) != NULL);
    make_ogg(&o, 1, 8000, 8000);
    o.bytes[28] = 'O';
    check("ogg: another codec", strstr(media_check_ogg(o.bytes, o.size, NULL), "expected Vorbis") != NULL);
    make_ogg(&o, 1, 8000, 8000);
    o.bytes[SECOND + 18] = 3;
    check("ogg: a page is missing", media_check_ogg(o.bytes, o.size, NULL) != NULL);
    make_ogg(&o, 1, 8000, 8000);
    o.bytes[FIRST + 14] = 1;
    check("ogg: two streams", media_check_ogg(o.bytes, o.size, NULL) != NULL);
    make_ogg(&o, 1, 8000, 8000);
    put_le(o.bytes + FIRST + 6, 9000);
    check("ogg: a page that goes back", media_check_ogg(o.bytes, o.size, NULL) != NULL);
}

/* ---- pictures ---- */

static uint32_t crc_of(const uint8_t *bytes, size_t count)
{
    uint32_t c = 0xffffffffu;
    size_t i;
    int k;

    for (i = 0; i < count; i++) {
        c ^= bytes[i];
        for (k = 0; k < 8; k++)
            c = (c & 1u) ? 0xedb88320u ^ (c >> 1) : c >> 1;
    }
    return c ^ 0xffffffffu;
}

static size_t png_chunk(Buffer *buffer, size_t at, const char *type, const uint8_t *data, uint32_t length)
{
    put_be(buffer->bytes + at, length);
    memcpy(buffer->bytes + at + 4, type, 4);
    if (length > 0)
        memcpy(buffer->bytes + at + 8, data, length);
    put_be(buffer->bytes + at + 8 + length, crc_of(buffer->bytes + at + 4, 4 + (size_t)length));
    return at + 12 + length;
}

static void make_png(Buffer *buffer, uint32_t width, uint32_t height, int depth, int color, int palette, int data)
{
    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    uint8_t header[13];
    uint8_t colors[6] = {1, 2, 3, 4, 5, 6};
    uint8_t pixels[4] = {0x78, 0x01, 0, 0};
    size_t at = 8;

    memset(buffer, 0, sizeof *buffer);
    memcpy(buffer->bytes, signature, 8);
    put_be(header, width);
    put_be(header + 4, height);
    header[8] = (uint8_t)depth;
    header[9] = (uint8_t)color;
    header[10] = header[11] = header[12] = 0;
    at = png_chunk(buffer, at, "IHDR", header, 13);
    if (palette)
        at = png_chunk(buffer, at, "PLTE", colors, 6);
    if (data)
        at = png_chunk(buffer, at, "IDAT", pixels, 4);
    at = png_chunk(buffer, at, "IEND", NULL, 0);
    buffer->size = at;
}

static void test_pictures(void)
{
    static Buffer p;

    make_png(&p, 16, 16, 8, 6, 0, 1);
    check("png: good", media_check_png(p.bytes, p.size) == NULL);
    make_png(&p, 16, 16, 8, 3, 1, 1);
    check("png: good indexed", media_check_png(p.bytes, p.size) == NULL);
    make_png(&p, 16, 16, 8, 3, 0, 1);
    check("png: indexed without palette", media_check_png(p.bytes, p.size) != NULL);
    make_png(&p, 4096, 4096, 8, 2, 0, 1);
    check("png: 4096 by 4096", media_check_png(p.bytes, p.size) == NULL);
    make_png(&p, 4097, 16, 8, 2, 0, 1);
    check("png: too wide", media_check_png(p.bytes, p.size) != NULL);
    make_png(&p, 16, 0, 8, 2, 0, 1);
    check("png: no height", media_check_png(p.bytes, p.size) != NULL);
    make_png(&p, 0xffffffffu, 0xffffffffu, 8, 2, 0, 1);
    check("png: huge", media_check_png(p.bytes, p.size) != NULL);
    make_png(&p, 16, 16, 16, 2, 0, 1);
    check("png: 16 bit", media_check_png(p.bytes, p.size) != NULL);
    make_png(&p, 16, 16, 8, 5, 0, 1);
    check("png: color type 5", media_check_png(p.bytes, p.size) != NULL);
    make_png(&p, 16, 16, 8, 2, 0, 0);
    check("png: no data", media_check_png(p.bytes, p.size) != NULL);
    make_png(&p, 16, 16, 8, 2, 0, 1);
    p.bytes[20] ^= 1;
    check("png: wrong checksum", media_check_png(p.bytes, p.size) != NULL);
    make_png(&p, 16, 16, 8, 2, 0, 1);
    check("png: cut", media_check_png(p.bytes, p.size - 3) != NULL);
    make_png(&p, 16, 16, 8, 2, 0, 1);
    check("png: bytes after the end", (p.bytes[p.size] = 0, media_check_png(p.bytes, p.size + 1)) != NULL);
    make_png(&p, 16, 16, 8, 2, 0, 1);
    p.bytes[8] = 0xff;
    check("png: chunk longer than the file", media_check_png(p.bytes, p.size) != NULL);
    check("png: not a png", media_check_png((const uint8_t *)"GIF89a......................................", 40) != NULL);
}

/* ---- compressed pictures ---- */

/* A DDS file in memory: the header, and zero bytes for the blocks of "levels" levels. */
static uint8_t *make_dds(size_t *size, uint32_t width, uint32_t height, uint32_t levels, const char *fourcc)
{
    uint32_t w = width, h = height, level;
    int format = fourcc[3] == '1' ? MEDIA_DDS_DXT1 : MEDIA_DDS_DXT5;
    size_t total = MEDIA_DDS_HEADER_SIZE;
    uint8_t *file;

    for (level = 0; level < levels; level++) {
        total += media_dds_level_size(w, h, format);
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    file = calloc(total + 1, 1);
    if (file == NULL)
        exit(2);
    memcpy(file, "DDS ", 4);
    put_le(file + 4, 124);
    put_le(file + 8, 0x1007u | (levels > 1 ? 0x20000u : 0u) | 0x80000u);
    put_le(file + 12, height);
    put_le(file + 16, width);
    put_le(file + 28, levels);
    put_le(file + 76, 32);
    put_le(file + 80, 4);
    memcpy(file + 84, fourcc, 4);
    put_le(file + 108, 0x1000u | (levels > 1 ? 0x400008u : 0u));
    *size = total;
    return file;
}

static void test_dds(void)
{
    size_t size;
    uint8_t *file;
    DdsView view;

    file = make_dds(&size, 64, 32, 1, "DXT5");
    check("dds: good", media_check_dds(file, size, &view) == NULL && view.width == 64 && view.height == 32 && view.levels == 1 &&
                           view.format == MEDIA_DDS_DXT5 && view.level_size[0] == 16 * 8 * 16 && view.level[0] == file + 128);
    check("dds: cut", media_check_dds(file, size - 1, NULL) != NULL);
    check("dds: bytes after the last level", media_check_dds(file, size + 1, NULL) != NULL);
    check("dds: shorter than the header", media_check_dds(file, 127, NULL) != NULL);
    check("dds: empty", media_check_dds(file, 0, NULL) != NULL);
    file[0] = 'X';
    check("dds: wrong signature", media_check_dds(file, size, NULL) != NULL);
    free(file);

    file = make_dds(&size, 64, 64, 7, "DXT1");
    check("dds: good chain", media_check_dds(file, size, &view) == NULL && view.levels == 7 && view.format == MEDIA_DDS_DXT1 &&
                                 view.level_size[0] == 16 * 16 * 8 && view.level_size[6] == 8);
    put_le(file + 28, 8);
    check("dds: more levels than the sides allow", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 28, 0);
    check("dds: zero levels", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 28, 6);
    check("dds: a level count that leaves bytes", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 28, 0xffffffffu);
    check("dds: huge level count", media_check_dds(file, size, NULL) != NULL);
    free(file);

    file = make_dds(&size, 5, 3, 3, "DXT5");
    check("dds: sides that are not a power of two", media_check_dds(file, size, NULL) != NULL);
    free(file);
    file = make_dds(&size, 2, 1, 2, "DXT5");
    check("dds: sides below 4", media_check_dds(file, size, &view) == NULL && view.level_size[0] == 16 && view.level_size[1] == 16);
    free(file);

    file = make_dds(&size, 1, 1, 1, "DXT1");
    check("dds: 1 by 1", media_check_dds(file, size, NULL) == NULL);
    free(file);

    file = make_dds(&size, 4096, 4096, 1, "DXT1");
    check("dds: 4096 by 4096", media_check_dds(file, size, NULL) == NULL);
    free(file);
    file = make_dds(&size, 4096, 4096, 13, "DXT1");
    check("dds: 4096 by 4096 with all levels", media_check_dds(file, size, &view) == NULL && view.levels == 13);
    free(file);

    file = make_dds(&size, 16, 16, 1, "DXT5");
    put_le(file + 16, 4097);
    check("dds: too wide", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 16, 0);
    check("dds: no width", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 16, 16);
    put_le(file + 12, 0xffffffffu);
    check("dds: huge height", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 12, 16);
    memcpy(file + 84, "DXT3", 4);
    check("dds: DXT3", media_check_dds(file, size, NULL) != NULL);
    memcpy(file + 84, "DX10", 4);
    check("dds: extra header", media_check_dds(file, size, NULL) != NULL);
    memcpy(file + 84, "DXT5", 4);
    put_le(file + 80, 0x40);
    check("dds: not a four character format", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 80, 4);
    put_le(file + 112, 0xfe00u);
    check("dds: cube map", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 112, 0);
    put_le(file + 8, 0x1007u | 0x800000u);
    check("dds: volume flag", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 8, 0x7u);
    check("dds: no pixel format flag", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 8, 0x1007u | 0x80000u);
    put_le(file + 4, 100);
    check("dds: wrong header size", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 4, 124);
    put_le(file + 76, 24);
    check("dds: wrong pixel format size", media_check_dds(file, size, NULL) != NULL);
    put_le(file + 76, 32);
    check("dds: good again", media_check_dds(file, size, NULL) == NULL);
    free(file);
}

/* The picture of a small made file: the points that decode_level gives for blocks of a pattern, turned over by rows. */
static void test_dds_flip(void)
{
    static const uint32_t sizes[][2] = {{4, 4}, {8, 8}, {16, 4}, {4, 16}, {2, 2}, {1, 1}, {2, 1}, {1, 2}, {8, 2}, {32, 32}};
    int format, i;

    for (format = 0; format < 2; format++)
        for (i = 0; i < (int)(sizeof sizes / sizeof sizes[0]); i++) {
            uint32_t w = sizes[i][0], h = sizes[i][1], x, y;
            int fmt = format == 0 ? MEDIA_DDS_DXT1 : MEDIA_DDS_DXT5;
            size_t length = media_dds_level_size(w, h, fmt), k;
            uint8_t *blocks = malloc(length), *turned = malloc(length), *plain = malloc((size_t)w * h * 4), *after = malloc((size_t)w * h * 4);
            int same = 1;

            if (blocks == NULL || turned == NULL || plain == NULL || after == NULL)
                exit(2);
            for (k = 0; k < length; k++)
                blocks[k] = (uint8_t)(k * 37u + 11u + (uint32_t)i * 5u);
            memcpy(turned, blocks, length);
            dds_flip_level(turned, w, h, fmt);
            dds_decode_level(blocks, w, h, fmt, plain);
            dds_decode_level(turned, w, h, fmt, after);
            for (y = 0; y < h; y++)
                for (x = 0; x < w; x++)
                    if (memcmp(plain + ((size_t)y * w + x) * 4, after + ((size_t)(h - 1 - y) * w + x) * 4, 4) != 0)
                        same = 0;
            check("dds flip: the points are turned over by rows", same);
            dds_flip_level(turned, w, h, fmt);
            check("dds flip: twice gives the file back", memcmp(turned, blocks, length) == 0 || h < 4);
            free(blocks);
            free(turned);
            free(plain);
            free(after);
        }
}

static void test_dds_decode(void)
{
    /* One DXT1 block: red (0xf800) and blue (0x001f), then 2 bits for each point: 0, 1, 2, 3, ... */
    static const uint8_t dxt1[8] = {0x00, 0xf8, 0x1f, 0x00, 0xe4, 0xe4, 0xe4, 0xe4};
    /* One DXT5 block: alpha 255 and 0, indices 0 for all points, then red and red with indices 0. */
    static const uint8_t dxt5[16] = {255, 0, 0, 0, 0, 0, 0, 0, 0x00, 0xf8, 0x00, 0xf8, 0, 0, 0, 0};
    /* The three color mode with a transparent point: the first end point is not above the second. */
    static const uint8_t dxt1_clear[8] = {0x1f, 0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff};
    uint8_t out[4 * 4 * 4];

    dds_decode_level(dxt1, 4, 4, MEDIA_DDS_DXT1, out);
    check("dds decode: first end point", out[0] == 255 && out[1] == 0 && out[2] == 0 && out[3] == 255);
    check("dds decode: second end point", out[4] == 0 && out[5] == 0 && out[6] == 255 && out[7] == 255);
    check("dds decode: two thirds", out[8] == 170 && out[10] == 85);
    check("dds decode: one third", out[12] == 85 && out[14] == 170);
    dds_decode_level(dxt5, 4, 4, MEDIA_DDS_DXT5, out);
    check("dds decode: alpha end point", out[3] == 255 && out[0] == 255 && out[1] == 0);
    dds_decode_level(dxt1_clear, 4, 4, MEDIA_DDS_DXT1, out);
    check("dds decode: transparent point", out[3] == 0 && out[0] == 0 && out[1] == 0 && out[2] == 0);
    memset(out, 0xab, sizeof out);
    dds_decode_level(dxt1, 2, 3, MEDIA_DDS_DXT1, out);
    check("dds decode: a side that is not a multiple of 4 writes nothing past it", out[2 * 3 * 4] == 0xab && out[2 * 3 * 4 + 7] == 0xab);
}


/* ---- map files ---- */

typedef struct MapBuffer {
    uint8_t bytes[MAP_MAX];
    size_t size;
} MapBuffer;

static MapBuffer map;

static void map_int(size_t at, uint32_t value)
{
    put_le(map.bytes + at, value);
}

/* A block of version 2 with one surface and one box. */
static void make_sbl(int version)
{
    size_t at = 0, i;

    memset(&map, 0, sizeof map);
    map_int(at, (uint32_t)version);
    at += 4;
    map_int(at, 2); map_int(at + 4, 2); map_int(at + 8, 2);       /* size */
    at += 12 + 24;                                                  /* floor, ceiling, walls */
    map_int(at, 1);                                                 /* one surface */
    at += 4;
    map_int(at, 3); map_int(at + 4, 4); map_int(at + 8, 3); map_int(at + 12, 4); map_int(at + 16, 5);
    at += 24;
    for (i = 0; i < 80; i++)
        put_f32(map.bytes + at + i * 4, (float)i);
    at += 320;
    if (version > 1) {
        map_int(at, 1);
        at += 4;
        for (i = 0; i < 24; i++)
            put_f32(map.bytes + at + i * 4, (float)i);
        at += 96 + 24 + 4;
    }
    map.size = at;
}

/* A building of the given version with an empty 2 by 2 by 1 plan: (2+1)*(2+1) cells and one block name. */
static void make_sbb(int version)
{
    size_t at = 0, cell, cells = 9;

    memset(&map, 0, sizeof map);
    map_int(at, (uint32_t)version);
    at += 4 + 64;
    map_int(at, 2); map_int(at + 4, 2); map_int(at + 8, 1);
    at += 12;
    map_int(at, 1);                                                 /* one material */
    at += 4 + 64;
    map_int(at, 1);                                                 /* one block */
    at += 4 + 64;
    for (cell = 0; cell < cells; cell++) {
        at += 8;                                                     /* outer, inner */
        if (version > 6)
            at += 4;
        at += 12 + 32 + 8;
        if (version > 9)
            at += 8;
    }
    if (version > 8)
        at += 16 * 24;
    map.size = at;
}

/* The offset of the first cell of the building that make_sbb makes. */
#define SBB_FIRST_CELL (4 + 64 + 12 + 4 + 64 + 4 + 64)

/* A city with 2 intersections, 1 street, 1 building. */
static void make_sbc(void)
{
    size_t at = 0;

    memset(&map, 0, sizeof map);
    map_int(at, 6);
    at += 4;
    map_int(at, 2);
    at += 4 + 24;
    map_int(at, 1);
    at += 4;
    map_int(at + 4, 1);                                              /* a = 0, b = 1 */
    memcpy(map.bytes + at + 20, "Main", 4);
    at += 52;
    at += 0x100000;
    map_int(at, 1);
    at += 4;
    memcpy(map.bytes + at, "bank1", 5);
    map_int(at + 64 + 12, 2);                                        /* turns */
    at += 80;
    map.size = at;
}

static void test_maps(void)
{
    make_sbl(2);
    check("sbl: good", map_check_block(map.bytes, map.size) == NULL);
    make_sbl(1);
    check("sbl: good version 1", map_check_block(map.bytes, map.size) == NULL);
    make_sbl(2);
    check("sbl: cut", map_check_block(map.bytes, map.size - 1) != NULL);
    make_sbl(2);
    map_int(0, 4);
    check("sbl: version 4", map_check_block(map.bytes, map.size) != NULL);
    make_sbl(2);
    map_int(4, 17);
    check("sbl: size 17", map_check_block(map.bytes, map.size) != NULL);
    make_sbl(2);
    map_int(4, 0);
    check("sbl: size 0", map_check_block(map.bytes, map.size) != NULL);
    make_sbl(2);
    map_int(4 + 36, 1025);
    check("sbl: 1025 surfaces", map_check_block(map.bytes, map.size) != NULL);
    make_sbl(2);
    map_int(4 + 40 + 16, 16);
    check("sbl: texture slot 16", map_check_block(map.bytes, map.size) != NULL);
    make_sbl(2);
    map_int(4 + 40, 4);
    check("sbl: degree 4", map_check_block(map.bytes, map.size) != NULL);
    make_sbl(2);
    map_int(4 + 40 + 24, 0x7f800000u);
    check("sbl: infinity", map_check_block(map.bytes, map.size) != NULL);
    make_sbl(2);
    map_int(map.size - 124 - 4, 1025);
    check("sbl: 1025 boxes", map_check_block(map.bytes, map.size) != NULL);
    make_sbl(2);
    map_int(map.size - 8, 16);
    check("sbl: box slot 16", map_check_block(map.bytes, map.size) != NULL);

    make_sbb(10);
    check("sbb: good version 10", map_check_building(map.bytes, map.size) == NULL);
    make_sbb(6);
    check("sbb: good version 6", map_check_building(map.bytes, map.size) == NULL);
    make_sbb(10);
    check("sbb: cut", map_check_building(map.bytes, map.size - 1) != NULL);
    make_sbb(10);
    map_int(0, 12);
    check("sbb: version 12", map_check_building(map.bytes, map.size) != NULL);
    make_sbb(10);
    map_int(4 + 64, 64);
    check("sbb: size 64", map_check_building(map.bytes, map.size) != NULL);
    make_sbb(10);
    map_int(4 + 64 + 12, 257);
    check("sbb: 257 materials", map_check_building(map.bytes, map.size) != NULL);
    make_sbb(10);
    map_int(SBB_FIRST_CELL, 0x80000000u);
    check("sbb: block word of block 0", map_check_building(map.bytes, map.size) == NULL);
    make_sbb(10);
    map_int(SBB_FIRST_CELL, 0x80000001u);
    check("sbb: block word past the list", map_check_building(map.bytes, map.size) != NULL);
    make_sbb(10);
    map_int(SBB_FIRST_CELL, 0x20000000u);
    check("sbb: block word with a bad bit", map_check_building(map.bytes, map.size) != NULL);
    make_sbb(10);
    map_int(SBB_FIRST_CELL + 4 + 4, 16);
    check("sbb: value out of range", map_check_building(map.bytes, map.size) != NULL);
    make_sbb(10);
    map_int(SBB_FIRST_CELL + 64, 5);
    check("sbb: guard direction 5", map_check_building(map.bytes, map.size) != NULL);

    make_sbc();
    check("sbc: good", map_check_city(map.bytes, map.size) == NULL);
    make_sbc();
    check("sbc: cut", map_check_city(map.bytes, map.size - 1) != NULL);
    make_sbc();
    check("sbc: long", map_check_city(map.bytes, map.size + 1) != NULL);
    make_sbc();
    map_int(0, 5);
    check("sbc: version 5", map_check_city(map.bytes, map.size) != NULL);
    make_sbc();
    map_int(4, 1025);
    check("sbc: 1025 intersections", map_check_city(map.bytes, map.size) != NULL);
    make_sbc();
    map_int(4 + 4 + 24 + 4 + 4, 2);
    check("sbc: street to an intersection that is missing", map_check_city(map.bytes, map.size) != NULL);
    make_sbc();
    memset(map.bytes + 4 + 4 + 24 + 4 + 20, 'x', 32);
    check("sbc: street name with no end", map_check_city(map.bytes, map.size) != NULL);
    make_sbc();
    map_int(map.size - 80 + 64 + 12, 4);
    check("sbc: building turned 4 times", map_check_city(map.bytes, map.size) != NULL);
    make_sbc();
    memset(map.bytes + map.size - 80, 'x', 64);
    check("sbc: building name with no end", map_check_city(map.bytes, map.size) != NULL);
    make_sbc();
    map_int(8, 4095);
    check("sbc: an intersection at the edge of the map", map_check_city(map.bytes, map.size) == NULL);
    map_int(8, 4096);
    check("sbc: an intersection outside the map", map_check_city(map.bytes, map.size) != NULL);
    map_int(8, 0xffffffffu);
    check("sbc: an intersection before the map", map_check_city(map.bytes, map.size) != NULL);
    make_sbc();
    map_int(4 + 4 + 24 + 4 + 12, 16);
    check("sbc: a street of 16 lanes", map_check_city(map.bytes, map.size) == NULL);
    map_int(4 + 4 + 24 + 4 + 12, 17);
    check("sbc: a street of 17 lanes", map_check_city(map.bytes, map.size) != NULL);
    make_sbc();
    map_int(4 + 4 + 24 + 4 + 16, 0x7fffffffu);
    check("sbc: a street with lanes that never end", map_check_city(map.bytes, map.size) != NULL);
    make_sbc();
    map_int(map.size - 80 + 64 + 8, 4096);
    check("sbc: a building outside the map", map_check_city(map.bytes, map.size) != NULL);
    check("sbc: null", map_check_city(NULL, 10) != NULL);
}

/* ---- the deep scan of the catalog ---- */

#define DISK_MAX 16

typedef struct DiskFile {
    char path[96];
    Buffer data;
} DiskFile;

static DiskFile disk[DISK_MAX];
static int disk_count;

static void disk_add(const char *path, const Buffer *data)
{
    snprintf(disk[disk_count].path, sizeof disk[disk_count].path, "%s", path);
    disk[disk_count].data = *data;
    disk_count++;
}

static void disk_text(const char *path, const char *text)
{
    static Buffer data;

    memset(&data, 0, sizeof data);
    memcpy(data.bytes, text, strlen(text));
    data.size = strlen(text);
    disk_add(path, &data);
}

static void fake_list(void *context, const char *folder, void (*visit)(void *user, const char *name, int is_folder), void *user)
{
    size_t length = strlen(folder);
    char seen[DISK_MAX][64];
    int seen_count = 0, i, j;

    (void)context;
    for (i = 0; i < disk_count; i++) {
        const char *rest;
        char name[64];
        size_t n;
        int is_folder, known = 0;

        if (strncmp(disk[i].path, folder, length) != 0 || disk[i].path[length] != '/')
            continue;
        rest = disk[i].path + length + 1;
        n = strcspn(rest, "/");
        if (n == 0 || n >= sizeof name)
            continue;
        memcpy(name, rest, n);
        name[n] = 0;
        is_folder = rest[n] == '/';
        for (j = 0; j < seen_count; j++)
            if (strcmp(seen[j], name) == 0)
                known = 1;
        if (!known) {
            strcpy(seen[seen_count++], name);
            visit(user, name, is_folder);
        }
    }
}

static unsigned char *fake_read(void *context, const char *path, size_t max, size_t *size)
{
    int i;

    (void)context;
    for (i = 0; i < disk_count; i++)
        if (strcmp(disk[i].path, path) == 0) {
            unsigned char *copy;

            if (disk[i].data.size > max)
                return NULL;
            copy = malloc(disk[i].data.size + 1);
            memcpy(copy, disk[i].data.bytes, disk[i].data.size);
            *size = disk[i].data.size;
            return copy;
        }
    return NULL;
}

static const HostFs fake_fs = {NULL, fake_list, fake_read};

static void test_catalog(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    static Buffer good_png, bad_png, good_wav, good_csm, bad_csm;
    int i, found = 0;

    make_png(&good_png, 16, 16, 8, 6, 0, 1);
    make_png(&bad_png, 16, 16, 16, 6, 0, 1);
    make_wav(&good_wav, 1, 22050, 16, 200);
    make_csm1(&good_csm, 3, 1);
    make_csm1(&bad_csm, 3, 1);
    put_le(bad_csm.bytes + 20, 0x7f800000u);
    disk_count = 0;
    disk_text("mods/good/mod.ini", "id=good\nname=Good\nversion=1\nformat=2\n");
    disk_add("mods/good/texture/a.png", &good_png);
    disk_add("mods/good/sound/a.wav", &good_wav);
    disk_add("mods/good/model/a.csm", &good_csm);
    disk_text("mods/bad/mod.ini", "id=bad\nname=Bad\nversion=1\nformat=2\n");
    disk_add("mods/bad/texture/a.png", &bad_png);
    disk_add("mods/bad/model/a.csm", &bad_csm);
    disk_add("mods/bad/sound/a.wav", &good_wav);

    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    check("shallow: the bad files pass the shallow check", catalog.mod_count == 2 && catalog.issue_count == 0);
    host_catalog_free(&catalog);

    host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 1, NULL);
    check("deep: only the good mod stays, with 3 files",
          catalog.mod_count == 1 && strcmp(catalog.mods[0].id, "good") == 0 && catalog.mods[0].file_count == 3);
    for (i = 0; i < catalog.issue_count; i++)
        found += strstr(catalog.issues[i], "bad: texture/a.png: ") != NULL || strstr(catalog.issues[i], "bad: model/a.csm: ") != NULL;
    check("deep: the issue names the mod and the file", found == 1);
    host_catalog_free(&catalog);

    check("problem: a map file is checked", host_content_problem("data/city.sbc", (const unsigned char *)"x", 1) != NULL);
    check("problem: a bad picture", host_content_problem("texture/a.png", bad_png.bytes, bad_png.size) != NULL);
}

/* ---- skin and clips (S5c) ---- */

/* One joint of a SKEL chunk: parent, bone, position, and a quaternion (x, y, z, w). */
static void put_joint(uint8_t *at, int32_t parent, uint32_t bone, float qx, float qy, float qz, float qw)
{
    put_le(at, (uint32_t)parent);
    put_le(at + 4, bone);
    put_f32(at + 8, 0.0f);
    put_f32(at + 12, 1.0f);
    put_f32(at + 16, 0.0f);
    put_f32(at + 20, qx);
    put_f32(at + 24, qy);
    put_f32(at + 28, qz);
    put_f32(at + 32, qw);
}

/* A model of version 2 with 3 vertices and 2 joints (a root for bone 0 and a child for bone 1), a SKIN chunk, and a CLIP chunk with
 * one clip "walk" of 1 second that has one track (the joint 1) with 2 rotation keys and 1 position key. Offsets are kept in the
 * variables so that a test changes one number. */
typedef struct SkinModel {
    size_t skel, skin, clip;
} SkinModel;

static SkinModel make_skinned(Buffer *m, int with_clip)
{
    SkinModel at;
    size_t p, i;
    uint8_t *clip;

    make_csm2(m, 0, 0, 0);
    p = m->size;
    p = add_chunk(m, p, "SKEL", 4 + 2 * 36);
    at.skel = p;
    put_le(m->bytes + p, 2);
    put_joint(m->bytes + p + 4, -1, 0, 0.0f, 0.0f, 0.0f, 1.0f);
    put_joint(m->bytes + p + 40, 0, 1, 0.0f, 0.0f, 0.0f, 1.0f);
    p += 4 + 72;
    p = add_chunk(m, p, "SKIN", 24);
    at.skin = p;
    for (i = 0; i < 3; i++) {
        m->bytes[p + i * 8] = 0;
        m->bytes[p + i * 8 + 1] = 1;
        m->bytes[p + i * 8 + 4] = 200;
        m->bytes[p + i * 8 + 5] = 55;
    }
    p += 24;
    at.clip = 0;
    if (with_clip) {
        const size_t size = 4 + 16 + 8 + 12 + 2 * 20 + 16;

        p = add_chunk(m, p, "CLIP", (uint32_t)size);
        at.clip = p;
        clip = m->bytes + p;
        put_le(clip, 1);
        memcpy(clip + 4, "walk", 4);
        put_f32(clip + 20, 1.0f);
        put_le(clip + 24, 1);
        put_le(clip + 28, 1);
        put_le(clip + 32, 2);
        put_le(clip + 36, 1);
        put_f32(clip + 40, 0.0f);
        put_f32(clip + 56, 1.0f);
        put_f32(clip + 60, 0.5f);
        put_f32(clip + 76, 1.0f);
        put_f32(clip + 80, 0.5f);
        put_f32(clip + 84, 0.5f);
        put_f32(clip + 88, 0.0f);
        put_f32(clip + 92, 0.0f);
        p += size;
    }
    m->size = p;
    return at;
}

/* A clip with one track for each of 256 joints. A reader that keeps the used joints in 64 bits refuses it, because the joint 64
 * takes the bit of the joint 32. */
static void test_tracks_of_256_joints(void)
{
    static Buffer m;
    size_t p, clip, track;
    int i;

    make_csm2(&m, 0, 0, 0);
    p = add_chunk(&m, m.size, "SKEL", 4 + 256 * 36);
    put_le(m.bytes + p, 256);
    for (i = 0; i < 256; i++)
        put_joint(m.bytes + p + 4 + 36 * i, i - 1, i == 0 ? 0 : 0xffffffffu, 0.0f, 0.0f, 0.0f, 1.0f);
    p += 4 + 256 * 36;
    p = add_chunk(&m, p, "SKIN", 24);
    for (i = 0; i < 3; i++) {
        memset(m.bytes + p + i * 8, 0, 8);
        m.bytes[p + i * 8 + 4] = 255;
    }
    p += 24;
    clip = add_chunk(&m, p, "CLIP", 4 + 16 + 8 + 256 * 12);
    memset(m.bytes + clip, 0, 4 + 16 + 8 + 256 * 12);
    put_le(m.bytes + clip, 1);
    memcpy(m.bytes + clip + 4, "walk", 4);
    put_f32(m.bytes + clip + 20, 1.0f);
    put_le(m.bytes + clip + 24, 256);
    track = clip + 28;
    for (i = 0; i < 256; i++)
        put_le(m.bytes + track + 12 * i, (uint32_t)i);
    m.size = track + 256 * 12;
    check("clip: a track for each of 256 joints", media_check_csm(m.bytes, m.size, NULL) == NULL);
    put_le(m.bytes + track + 12 * 200, 199);
    check("clip: two tracks for the joint 199", media_check_csm(m.bytes, m.size, NULL) != NULL);
}

/* The chunk HITS: 15 floats, each from 0.05 to 0.75. */
static void test_hits(void)
{
    static Buffer m;
    CsmView view;
    float radii[15];
    size_t at;
    int k;

    make_csm2(&m, 0, 0, 0);
    at = add_chunk(&m, m.size, "HITS", 60);
    for (k = 0; k < 15; k++)
        put_f32(m.bytes + at + 4 * k, 0.1f + 0.01f * (float)k);
    m.size = at + 60;
    check("hits: good", media_check_csm(m.bytes, m.size, &view) == NULL && view.have_hits && view.hits == m.bytes + at);
    check("hits: the reader", media_csm_hits(m.bytes, m.size, radii) == 1 && radii[0] == 0.1f && radii[14] == 0.1f + 0.01f * 14.0f);
    put_f32(m.bytes + at + 8, MEDIA_HITS_MIN);
    put_f32(m.bytes + at + 12, MEDIA_HITS_MAX);
    check("hits: the limits are good", media_check_csm(m.bytes, m.size, NULL) == NULL);
    put_f32(m.bytes + at + 8, 0.049f);
    check("hits: under the limit", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_f32(m.bytes + at + 8, 0.76f);
    check("hits: over the limit", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 8, 0x7fc00000u);
    check("hits: not a number", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 8, 0x7f800000u);
    check("hits: infinity", media_check_csm(m.bytes, m.size, NULL) != NULL);
    check("hits: the reader refuses a bad file", media_csm_hits(m.bytes, m.size, radii) == 0);
    make_csm2(&m, 0, 0, 0);
    at = add_chunk(&m, m.size, "HITS", 56);
    m.size = at + 56;
    check("hits: a wrong size", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm2(&m, 0, 0, 0);
    check("hits: a model with no HITS chunk", media_check_csm(m.bytes, m.size, &view) == NULL && !view.have_hits && media_csm_hits(m.bytes, m.size, radii) == 0);
}

/* The chunk SPRG: chains of joints and colliders. Four joints: 0 root (bone 0), 1 child of 0 (no bone), 2 child of 1 (no bone), 3 child of 0 (no bone).
 * The chain is 0, 1, 2. After it: "colliders" spheres on joint 0 (the first one is good). Return the offset of the chunk body. */
static size_t make_spring_model(Buffer *m, uint32_t chains_count, uint32_t colliders)
{
    size_t p, i, at, size = 4 + 20 + 12 + 4 + (size_t)colliders * 20;

    make_csm2(m, 0, 0, 0);
    p = m->size;
    p = add_chunk(m, p, "SKEL", 4 + 4 * 36);
    put_le(m->bytes + p, 4);
    put_joint(m->bytes + p + 4, -1, 0, 0.0f, 0.0f, 0.0f, 1.0f);
    put_joint(m->bytes + p + 40, 0, 0xffffffffu, 0.0f, 0.0f, 0.0f, 1.0f);
    put_joint(m->bytes + p + 76, 1, 0xffffffffu, 0.0f, 0.0f, 0.0f, 1.0f);
    put_joint(m->bytes + p + 112, 0, 0xffffffffu, 0.0f, 0.0f, 0.0f, 1.0f);
    p += 4 + 144;
    p = add_chunk(m, p, "SKIN", 24);
    for (i = 0; i < 3; i++) {
        m->bytes[p + i * 8] = 0;
        m->bytes[p + i * 8 + 1] = 1;
        m->bytes[p + i * 8 + 4] = 200;
        m->bytes[p + i * 8 + 5] = 55;
    }
    p += 24;
    at = add_chunk(m, p, "SPRG", (uint32_t)size);
    memset(m->bytes + at, 0, size);
    put_le(m->bytes + at, chains_count);
    put_le(m->bytes + at + 4, 3);
    put_f32(m->bytes + at + 8, 1.0f);
    put_f32(m->bytes + at + 12, 0.2f);
    put_f32(m->bytes + at + 16, 9.8f);
    put_le(m->bytes + at + 20, colliders > 0 ? 1u : 0u);
    put_le(m->bytes + at + 24, 0);
    put_le(m->bytes + at + 28, 1);
    put_le(m->bytes + at + 32, 2);
    put_le(m->bytes + at + 36, colliders);
    for (i = 0; i < colliders; i++) {
        put_le(m->bytes + at + 40 + i * 20, 0);
        put_f32(m->bytes + at + 44 + i * 20, 0.1f);
        put_f32(m->bytes + at + 48 + i * 20, 0.0f);
        put_f32(m->bytes + at + 52 + i * 20, 0.0f);
        put_f32(m->bytes + at + 56 + i * 20, 0.2f);
    }
    m->size = at + size;
    return at;
}

static void test_spring(void)
{
    static Buffer m;
    CsmView view;
    size_t at = make_spring_model(&m, 1, 1);

    check("spring: good", media_check_csm(m.bytes, m.size, &view) == NULL && view.have_spring && view.springs == 1 && view.spring == m.bytes + at);
    make_spring_model(&m, 1, 0);
    check("spring: good with no collider", media_check_csm(m.bytes, m.size, NULL) == NULL);
    make_spring_model(&m, 0, 1);
    check("spring: no chain", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_spring_model(&m, 65, 1);
    check("spring: 65 chains", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_spring_model(&m, 1, 1);
    put_le(m.bytes + at + 4, 1);
    check("spring: a chain of 1 joint", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 4, 17);
    check("spring: a chain of 17 joints", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 4, 3);
    put_f32(m.bytes + at + 8, 4.5f);
    check("spring: stiffness over 4", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_f32(m.bytes + at + 8, 1.0f);
    put_f32(m.bytes + at + 12, 1.5f);
    check("spring: drag over 1", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_f32(m.bytes + at + 12, 0.2f);
    put_f32(m.bytes + at + 16, -1.0f);
    check("spring: a negative gravity", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 16, 0x7fc00000u);
    check("spring: gravity that is not a number", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_f32(m.bytes + at + 16, 9.8f);
    put_le(m.bytes + at + 32, 3);
    check("spring: a joint that is not a child of the one before", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 32, 9);
    check("spring: a joint that does not exist", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 32, 2);
    put_le(m.bytes + at + 24, 1);
    check("spring: the pivot is also a joint that moves", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 24, 0);
    check("spring: restored", media_check_csm(m.bytes, m.size, NULL) == NULL);
    put_le(m.bytes + at + 20, 2);
    check("spring: a chain uses a collider that does not exist", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 20, 1);
    put_le(m.bytes + at + 40, 9);
    check("spring: a collider on a joint that does not exist", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 40, 0);
    put_f32(m.bytes + at + 44, 9.0f);
    check("spring: an offset that is out of range", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_f32(m.bytes + at + 44, 0.1f);
    put_f32(m.bytes + at + 56, 0.0f);
    check("spring: a radius of 0", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_f32(m.bytes + at + 56, 2.0f);
    check("spring: a radius over 1", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 56, 0x7fc00000u);
    check("spring: a radius that is not a number", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_f32(m.bytes + at + 56, 0.2f);
    put_le(m.bytes + at + 36, 33);
    check("spring: 33 colliders", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 36, 2);
    check("spring: the colliders are cut", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at + 36, 0);
    check("spring: bytes after the last collider", media_check_csm(m.bytes, m.size, NULL) != NULL);
    /* A bone on a joint that moves: joint 1 gets bone 3. */
    at = make_spring_model(&m, 1, 1);
    {
        size_t skel = 8;

        while (memcmp(m.bytes + skel, "SKEL", 4) != 0)
            skel++;
        put_le(m.bytes + skel + 8 + 4 + 36 + 4, 3);
        check("spring: a joint that moves has a bone", media_check_csm(m.bytes, m.size, NULL) != NULL);
    }
    at = make_spring_model(&m, 1, 1);
    m.size -= 4;
    put_le(m.bytes + at - 4, 4 + 20 + 12 + 4 + 16);
    check("spring: the last collider is cut", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_spring_model(&m, 2, 1);
    check("spring: a second chain that is not there", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_skinned(&m, 0);
    check("spring: a model with no SPRG chunk", media_check_csm(m.bytes, m.size, &view) == NULL && !view.have_spring && view.spring == NULL);
}

/* The chunk HIDE of a model with one triangle: "count" masks, and the byte of the triangle. "cut" takes bytes from the end. */
static void make_hide(Buffer *m, uint32_t count, uint32_t mask, uint8_t cover, size_t cut)
{
    const size_t size = 4 + (size_t)count * 4 + 1 - cut;
    size_t at;
    uint32_t k;

    make_csm2(m, 0, 0, 0);
    at = add_chunk(m, m->size, "HIDE", (uint32_t)size);
    put_le(m->bytes + at, count);
    for (k = 0; k < count; k++)
        put_le(m->bytes + at + 4 + (size_t)k * 4, mask);
    m->bytes[at + 4 + (size_t)count * 4] = cover;
    m->size = at + size;
}

static void test_hide(void)
{
    static Buffer m;
    CsmView view;
    size_t at;

    make_hide(&m, 2, 0x80000001u, 2, 0);
    check("hide: good", media_check_csm(m.bytes, m.size, &view) == NULL && view.have_hide && view.hide_count == 2 && view.hide != NULL &&
                            view.hide[0] == 2 && view.hide_masks[4] == 1 && view.hide_masks[7] == 0x80);
    make_hide(&m, 1, 4, 0, 0);
    check("hide: 0 is always drawn", media_check_csm(m.bytes, m.size, &view) == NULL && view.hide[0] == 0);
    make_hide(&m, 1, 4, 2, 0);
    check("hide: a mask that does not exist", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_hide(&m, 1, 0, 1, 0);
    check("hide: a mask with no part", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_hide(&m, 0, 0, 0, 0);
    check("hide: no mask", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_hide(&m, 255, 1, 255, 0);
    check("hide: 255 masks", media_check_csm(m.bytes, m.size, NULL) == NULL);
    make_hide(&m, 256, 1, 255, 0);
    check("hide: 256 masks", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_hide(&m, 1, 1, 1, 1);
    check("hide: a byte too few", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm2(&m, 0, 0, 0);
    at = add_chunk(&m, m.size, "HIDE", 1);
    m.bytes[at] = 1;
    m.size = at + 1;
    check("hide: the layout of before", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_hide(&m, 1, 1, 1, 0);
    put_le(m.bytes + m.size - 9, 0x40000001u);
    check("hide: a count that overflows", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm2(&m, 0, 0, 0);
    check("hide: a model with no HIDE chunk", media_check_csm(m.bytes, m.size, &view) == NULL && !view.have_hide && view.hide == NULL);
}

static void test_skin(void)
{
    static Buffer m;
    CsmView view;
    SkinModel at;
    uint8_t keep[4];

    at = make_skinned(&m, 1);
    check("skin: good", media_check_csm(m.bytes, m.size, &view) == NULL && view.have_skel && view.have_skin && view.have_clip &&
                            view.joints == 2 && view.clips == 1 && view.bone_mask == 3u);
    make_skinned(&m, 0);
    check("skin: no clip is fine", media_check_csm(m.bytes, m.size, &view) == NULL && !view.have_clip && view.clips == 0);
    make_csm2(&m, 0, 0, 0);
    check("skin: a model with no skin has no skeleton", media_check_csm(m.bytes, m.size, &view) == NULL && !view.have_skel && view.bone_mask == 0);

    /* A SKIN or CLIP chunk with no SKEL chunk: the tag of SKEL is turned into an unknown tag, which a reader skips. */
    make_skinned(&m, 1);
    memcpy(m.bytes + at.skel - 8, "XKEL", 4);
    check("skin: SKIN with no SKEL", media_check_csm(m.bytes, m.size, NULL) != NULL);

    at = make_skinned(&m, 1);
    put_le(m.bytes + at.skel, 0);
    check("skin: no joint", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at.skel, 257);
    check("skin: 257 joints", media_check_csm(m.bytes, m.size, NULL) != NULL);

    /* The size: the vertices of the test model are 6 apart on each axis. The limit is 8. */
    at = make_skinned(&m, 1);
    {
        size_t vert_at = 0;

        while (memcmp(m.bytes + vert_at, "VERT", 4) != 0)
            vert_at++;
        vert_at += 8;
        put_f32(m.bytes + vert_at, -2.0f);
        check("skin: an extent of 8 is good", media_check_csm(m.bytes, m.size, NULL) == NULL);
        put_f32(m.bytes + vert_at, -2.5f);
        check("skin: an extent over 8 is refused", media_check_csm(m.bytes, m.size, NULL) != NULL);
    }
    at = make_skinned(&m, 1);
    put_le(m.bytes + at.skel + 40, 1);
    check("skin: a joint is its own parent", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_le(m.bytes + at.skel + 4, 0);
    check("skin: the first joint has a parent", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_le(m.bytes + at.skel + 44, 0);
    check("skin: two joints on one bone", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at.skel + 44, 15);
    check("skin: bone 15", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at.skel + 44, 0xffffffffu);
    check("skin: a joint with no bone", media_check_csm(m.bytes, m.size, &view) == NULL && view.bone_mask == 1u);
    at = make_skinned(&m, 1);
    put_f32(m.bytes + at.skel + 4 + 20, 0.5f);
    put_f32(m.bytes + at.skel + 4 + 32, 0.5f);
    check("skin: a rotation that is not a unit quaternion", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_le(m.bytes + at.skel + 4 + 12, 0x7fc00000u);
    check("skin: a position that is not a number", media_check_csm(m.bytes, m.size, NULL) != NULL);

    at = make_skinned(&m, 1);
    m.bytes[at.skin + 4] = 199;
    check("skin: weights sum to 254", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    m.bytes[at.skin + 9] = 2;
    check("skin: a joint that does not exist", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_le(m.bytes + at.skin - 4, 16);
    check("skin: the SKIN chunk has a wrong size", media_check_csm(m.bytes, m.size, NULL) != NULL);

    at = make_skinned(&m, 1);
    memcpy(keep, m.bytes + at.clip + 4, 4);
    memcpy(m.bytes + at.clip + 4, "Walk", 4);
    check("skin: a capital letter in a name", media_check_csm(m.bytes, m.size, NULL) != NULL);
    memset(m.bytes + at.clip + 4, 0, 4);
    check("skin: a clip with no name", media_check_csm(m.bytes, m.size, NULL) != NULL);
    memcpy(m.bytes + at.clip + 4, keep, 4);
    m.bytes[at.clip + 4 + 6] = 'x';
    check("skin: bytes after the end of a name", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_f32(m.bytes + at.clip + 20, 0.0f);
    check("skin: a clip of zero length", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_f32(m.bytes + at.clip + 20, 61.0f);
    check("skin: a clip over 60 seconds", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_f32(m.bytes + at.clip + 20, 0.4f);
    check("skin: a key after the end of the clip", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_f32(m.bytes + at.clip + 60, 0.0f);
    check("skin: times that do not rise", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_le(m.bytes + at.clip + 28, 2);
    check("skin: a track for a joint that does not exist", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_le(m.bytes + at.clip + 32, 257);
    check("skin: 257 keys", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_f32(m.bytes + at.clip + 76, 2.0f);
    check("skin: a key that is not a unit quaternion", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_le(m.bytes + at.clip, 2);
    check("skin: a clip count that is too big for the chunk", media_check_csm(m.bytes, m.size, NULL) != NULL);
    put_le(m.bytes + at.clip, 17);
    check("skin: 17 clips", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    m.bytes[m.size] = 0;
    put_le(m.bytes + at.clip - 4, (uint32_t)(m.size + 1 - at.clip));
    m.size++;
    check("skin: bytes after the last clip", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_f32(m.bytes + at.skel + 4 + 8, 2000.0f);
    check("skin: a joint 2000 units from the origin", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    put_f32(m.bytes + 8 + 8, 5000.0f);
    check("skin: a vertex 5000 units from the origin", media_check_csm(m.bytes, m.size, NULL) != NULL);
    make_csm2(&m, 0, 0, 0);
    put_f32(m.bytes + 8 + 8, 5000.0f);
    check("skin: a model with no skeleton keeps its old rule", media_check_csm(m.bytes, m.size, NULL) == NULL);
    at = make_skinned(&m, 1);
    put_f32(m.bytes + at.clip + 84, 3000.0f);
    check("skin: a position key 3000 units from the origin", media_check_csm(m.bytes, m.size, NULL) != NULL);
    at = make_skinned(&m, 1);
    check("skin: a cut file", media_check_csm(m.bytes, m.size - 3, NULL) != NULL);
}

int main(void)
{
    test_models();
    test_skin();
    test_hide();
    test_tracks_of_256_joints();
    test_hits();
    test_spring();
    test_sounds();
    test_ogg();
    test_pictures();
    test_dds();
    test_dds_decode();
    test_dds_flip();
    test_maps();
    test_catalog();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
