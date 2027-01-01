/* Test of the chunks of a block file of version 1002 (src/common/block_chunks.c) and of the block check that reads them
 * (src/common/map_check.c). It needs no game file and no window. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "block_chunks.h"
#include "map_check.h"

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

typedef struct Out {
    uint8_t bytes[65536];
    size_t size;
} Out;

static void u8(Out *o, unsigned v)
{
    o->bytes[o->size++] = (uint8_t)v;
}

static void u32(Out *o, uint32_t v)
{
    int i;

    for (i = 0; i < 4; i++)
        u8(o, (v >> (8 * i)) & 0xff);
}

static void f32(Out *o, float v)
{
    uint32_t bits;

    memcpy(&bits, &v, 4);
    u32(o, bits);
}

static void name(Out *o, const char *text)
{
    u8(o, (unsigned)strlen(text));
    memcpy(o->bytes + o->size, text, strlen(text));
    o->size += strlen(text);
}

static void text(Out *o, const char *value)
{
    size_t n = strlen(value);

    u8(o, (unsigned)(n & 0xff));
    u8(o, (unsigned)(n >> 8));
    memcpy(o->bytes + o->size, value, n);
    o->size += n;
}

static size_t begin(Out *o, const char *tag)
{
    memcpy(o->bytes + o->size, tag, 4);
    o->size += 4;
    u32(o, 0);
    u32(o, 1);
    return o->size - 8;
}

static void end(Out *o, size_t length_at)
{
    uint32_t length = (uint32_t)(o->size - length_at - 4);

    memcpy(o->bytes + length_at, &length, 4);
}

/* One part. */
static void part(Out *o, const char *model, unsigned slot, float x, float y, float z, unsigned turn, float scale)
{
    name(o, model);
    u8(o, slot);
    f32(o, x);
    f32(o, y);
    f32(o, z);
    u8(o, turn);
    f32(o, scale);
}

static BlockChunks *chunks;

static void test_mesh(void)
{
    static Out o;
    size_t at;
    int i;

    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, 2);
    part(&o, "mymod:lamp", 5, 1.0f, 0.0f, 2.5f, 3, 1.5f);
    part(&o, "lamp", 15, 16.0f, 16.0f, 16.0f, 0, 16.0f);
    end(&o, at);
    check("good parts", block_chunks_read(o.bytes, o.size, chunks) == 0 && chunks->part_count == 2 &&
                            strcmp(chunks->parts[0].model, "mymod:lamp") == 0 && chunks->parts[0].slot == 5 &&
                            chunks->parts[0].turn == 3 && chunks->parts[1].slot == 15 && chunks->parts[1].scale == 16.0f);

    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, 1);
    part(&o, "lamp", 0, 16.5f, 0.0f, 0.0f, 0, 1.0f);
    end(&o, at);
    check("a part outside the block is refused", block_chunks_read(o.bytes, o.size, chunks) == 1 && chunks->part_count == 0);
    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, 1);
    part(&o, "lamp", 0, 1.0f, 0.0f, 0.0f, 4, 1.0f);
    end(&o, at);
    check("a turn of 4 is refused", block_chunks_read(o.bytes, o.size, chunks) == 1);
    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, 1);
    part(&o, "lamp", 0, 1.0f, 0.0f, 0.0f, 0, 0.0f);
    end(&o, at);
    check("a scale of 0 is refused", block_chunks_read(o.bytes, o.size, chunks) == 1);
    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, 1);
    part(&o, "lamp", 0, 1.0f, 0.0f, 0.0f, 0, 16.5f);
    end(&o, at);
    check("a scale above 16 is refused", block_chunks_read(o.bytes, o.size, chunks) == 1);
    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, 1);
    part(&o, "lamp", 16, 1.0f, 0.0f, 0.0f, 0, 1.0f);
    end(&o, at);
    check("a slot of 16 is refused", block_chunks_read(o.bytes, o.size, chunks) == 1);
    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, 1);
    part(&o, "Bad Model", 0, 1.0f, 0.0f, 0.0f, 0, 1.0f);
    end(&o, at);
    check("a bad model key is refused", block_chunks_read(o.bytes, o.size, chunks) == 1);
    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, 1);
    name(&o, "lamp");
    u8(&o, 0);
    u32(&o, 0x7fc00000u);
    f32(&o, 0.0f);
    f32(&o, 0.0f);
    u8(&o, 0);
    f32(&o, 1.0f);
    end(&o, at);
    check("a part that is not a number is refused", block_chunks_read(o.bytes, o.size, chunks) == 1);
    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, BLOCK_MESH_PARTS_MAX + 1);
    end(&o, at);
    check("more than 64 parts is refused", block_chunks_read(o.bytes, o.size, chunks) == 1);
    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, BLOCK_MESH_PARTS_MAX);
    for (i = 0; i < BLOCK_MESH_PARTS_MAX; i++)
        part(&o, "lamp", 0, 1.0f, 0.0f, 0.0f, 0, 1.0f);
    end(&o, at);
    check("64 parts pass", block_chunks_read(o.bytes, o.size, chunks) == 0 && chunks->part_count == BLOCK_MESH_PARTS_MAX);
    memset(&o, 0, sizeof o);
    at = begin(&o, "MESH");
    u32(&o, 1);
    part(&o, "lamp", 0, 1.0f, 0.0f, 0.0f, 0, 1.0f);
    end(&o, at);
    o.size -= 3;
    check("a cut part is refused", block_chunks_read(o.bytes, o.size, chunks) == 1);
}

static void test_meta_and_framing(void)
{
    static Out o;
    size_t at;

    memset(&o, 0, sizeof o);
    at = begin(&o, "META");
    u32(&o, 2);
    name(&o, "author");
    text(&o, "Vulpzin");
    name(&o, "tags");
    text(&o, "lamp");
    end(&o, at);
    check("good meta", block_chunks_read(o.bytes, o.size, chunks) == 0 && chunks->meta_count == 2);
    memset(&o, 0, sizeof o);
    at = begin(&o, "META");
    u32(&o, 2);
    name(&o, "k");
    text(&o, "a");
    name(&o, "k");
    text(&o, "b");
    end(&o, at);
    check("a meta key twice is refused", block_chunks_read(o.bytes, o.size, chunks) == 1 && chunks->meta_count == 0);

    memset(&o, 0, sizeof o);
    at = begin(&o, "META");
    u32(&o, 1);
    name(&o, "Bad");
    text(&o, "a");
    end(&o, at);
    at = begin(&o, "MESH");
    u32(&o, 0);
    end(&o, at);
    at = begin(&o, "FUTR");
    u32(&o, 9);
    end(&o, at);
    check("a bad chunk leaves the others, and an unknown one is skipped", block_chunks_read(o.bytes, o.size, chunks) == 1 &&
                                                                              chunks->meta_count == 0);
    check("an empty trailer is no issue", block_chunks_read(o.bytes, 0, chunks) == 0 && chunks->part_count == 0);
    for (at = 0; at < o.size; at++)
        block_chunks_read(o.bytes, at, chunks);
    check("every cut of a trailer is read with no crash", 1);
}

/* A block of version 1, 2 or 1002 with 1 by 1 by 1 cells, no surface and (from version 2) no box. */
static void make_block(Out *o, uint32_t version)
{
    int i;

    memset(o, 0, sizeof *o);
    u32(o, version);
    for (i = 0; i < 3; i++)
        u32(o, 1);
    for (i = 0; i < 6; i++)
        u32(o, 0);
    u32(o, 0);
    if (version > 1)
        u32(o, 0);
}

static void test_map_check(void)
{
    static Out o;
    size_t at;

    make_block(&o, 2);
    check("a block of version 2 passes", map_check_block(o.bytes, o.size) == NULL);
    u8(&o, 0xff);
    check("a block of version 2 with bytes after the boxes passes, as before", map_check_block(o.bytes, o.size) == NULL);
    make_block(&o, 1002);
    check("a block of version 1002 with no chunk passes", map_check_block(o.bytes, o.size) == NULL);
    at = begin(&o, "MESH");
    u32(&o, 1);
    part(&o, "mymod:lamp", 0, 1.0f, 0.0f, 1.0f, 0, 1.0f);
    end(&o, at);
    check("a block of version 1002 with a good part passes", map_check_block(o.bytes, o.size) == NULL);
    make_block(&o, 1002);
    at = begin(&o, "MESH");
    u32(&o, 1);
    part(&o, "mymod:lamp", 0, 99.0f, 0.0f, 1.0f, 0, 1.0f);
    end(&o, at);
    check("a block of version 1002 with a bad part is a problem", map_check_block(o.bytes, o.size) != NULL);
    make_block(&o, 1002);
    u8(&o, 1);
    check("a block of version 1002 with a cut chunk is a problem", map_check_block(o.bytes, o.size) != NULL);
    make_block(&o, 3);
    check("a version 3 is refused", map_check_block(o.bytes, o.size) != NULL);
}

int main(void)
{
    chunks = malloc(sizeof *chunks);
    if (chunks == NULL)
        return 1;
    test_mesh();
    test_meta_and_framing();
    test_map_check();
    printf("%d checks, %d failed\n", checks, failures);
    free(chunks);
    return failures != 0;
}
