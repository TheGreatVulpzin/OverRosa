/* Test of the chunks of a building file of version 1010 (src/common/building_chunks.c) and of the building check that reads
 * them (src/common/map_check.c). It needs no game file and no window. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "building_chunks.h"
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
    uint8_t bytes[8192];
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

/* Start a chunk. Return the place of its length. */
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

static void role(Out *o, uint32_t kind, uint32_t rows, const char *label, const char *title)
{
    size_t at = begin(o, "ROLE");

    u32(o, kind);
    u32(o, rows);
    name(o, label);
    text(o, title);
    end(o, at);
}

static void test_role(void)
{
    BuildingChunks chunks;
    Out o;

    memset(&o, 0, sizeof o);
    role(&o, 14, 12, "restaurant", "Burger Joint");
    check("a good role", building_chunks_read(o.bytes, o.size, &chunks) == 0 && chunks.role.present && chunks.role.kind == 14 &&
                             chunks.role.max_rows == 12 && strcmp(chunks.role.label, "restaurant") == 0 &&
                             strcmp(chunks.role.title, "Burger Joint") == 0);
    memset(&o, 0, sizeof o);
    role(&o, 14, 12, "", "");
    check("a role with no label and no title", building_chunks_read(o.bytes, o.size, &chunks) == 0 && chunks.role.present &&
                                                   chunks.role.label[0] == 0);
    memset(&o, 0, sizeof o);
    role(&o, 8, 12, "a", "");
    check("a kind below 9 is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1 && !chunks.role.present);
    memset(&o, 0, sizeof o);
    role(&o, 16, 12, "a", "");
    check("a kind above 15 is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1 && !chunks.role.present);
    memset(&o, 0, sizeof o);
    role(&o, 14, 17, "a", "");
    check("more than 16 rows is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1);
    memset(&o, 0, sizeof o);
    role(&o, 14, 4, "Bad Label", "");
    check("a label with a capital and a space is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1);
    memset(&o, 0, sizeof o);
    role(&o, 14, 4, "a", "this title is longer than forty seven bytes for sure");
    check("a title above 47 bytes is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1);
    {
        size_t at;

        memset(&o, 0, sizeof o);
        at = begin(&o, "ROLE");
        u32(&o, 14);
        end(&o, at);
        check("a cut role is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1 && !chunks.role.present);
        memset(&o, 0, sizeof o);
        role(&o, 14, 4, "a", "");
        o.bytes[8] = 2;
        check("a chunk version that is not known is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1);
    }
}

static void test_anchors_and_meta(void)
{
    BuildingChunks chunks;
    Out o;
    size_t at;
    int i;

    memset(&o, 0, sizeof o);
    at = begin(&o, "ANCH");
    u32(&o, 2);
    name(&o, "counter");
    u8(&o, 1);
    f32(&o, 3.5f);
    f32(&o, 0.0f);
    f32(&o, 2.0f);
    u8(&o, 2);
    name(&o, "door");
    u8(&o, 0);
    f32(&o, 0.0f);
    f32(&o, 0.0f);
    f32(&o, 0.0f);
    u8(&o, 0);
    end(&o, at);
    at = begin(&o, "META");
    u32(&o, 2);
    name(&o, "author");
    text(&o, "Vulpzin");
    name(&o, "tags");
    text(&o, "food,shop");
    end(&o, at);
    check("good anchors and meta", building_chunks_read(o.bytes, o.size, &chunks) == 0 && chunks.anchor_count == 2 &&
                                       chunks.anchors[0].kind == 1 && chunks.anchors[0].pos[0] == 3.5f && chunks.anchors[0].turn == 2 &&
                                       chunks.meta_count == 2 && strcmp(chunks.meta[1].value, "food,shop") == 0);

    memset(&o, 0, sizeof o);
    at = begin(&o, "ANCH");
    u32(&o, 2);
    for (i = 0; i < 2; i++) {
        name(&o, "same");
        u8(&o, 0);
        f32(&o, 1.0f);
        f32(&o, 1.0f);
        f32(&o, 1.0f);
        u8(&o, 0);
    }
    end(&o, at);
    check("a point name twice is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1 && chunks.anchor_count == 0);

    memset(&o, 0, sizeof o);
    at = begin(&o, "ANCH");
    u32(&o, 1);
    name(&o, "far");
    u8(&o, 0);
    f32(&o, 65.0f);
    f32(&o, 0.0f);
    f32(&o, 0.0f);
    u8(&o, 0);
    end(&o, at);
    check("a point outside the range is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1);

    memset(&o, 0, sizeof o);
    at = begin(&o, "ANCH");
    u32(&o, 1);
    name(&o, "nan");
    u8(&o, 0);
    u32(&o, 0x7fc00000u);
    f32(&o, 0.0f);
    f32(&o, 0.0f);
    u8(&o, 0);
    end(&o, at);
    check("a point that is not a number is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1);

    memset(&o, 0, sizeof o);
    at = begin(&o, "ANCH");
    u32(&o, 65);
    end(&o, at);
    check("more than 64 points is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1);

    memset(&o, 0, sizeof o);
    at = begin(&o, "META");
    u32(&o, 2);
    name(&o, "k");
    text(&o, "a");
    name(&o, "k");
    text(&o, "b");
    end(&o, at);
    check("a meta key twice is refused", building_chunks_read(o.bytes, o.size, &chunks) == 1 && chunks.meta_count == 0);

    /* A bad chunk does not stop a good one that follows. An unknown chunk is skipped. */
    memset(&o, 0, sizeof o);
    at = begin(&o, "META");
    u32(&o, 1);
    name(&o, "Bad");
    text(&o, "a");
    end(&o, at);
    role(&o, 13, 2, "clothes", "Clothes");
    at = begin(&o, "FUTR");
    u32(&o, 99);
    end(&o, at);
    check("a bad chunk leaves the others", building_chunks_read(o.bytes, o.size, &chunks) == 1 && chunks.role.present &&
                                               chunks.meta_count == 0);

    check("an empty trailer is no issue", building_chunks_read(o.bytes, 0, &chunks) == 0 && !chunks.role.present);
    memset(&o, 0, sizeof o);
    role(&o, 14, 4, "a", "");
    role(&o, 14, 4, "a", "");
    check("a tag twice refuses the trailer", building_chunks_read(o.bytes, o.size, &chunks) >= 1 && !chunks.role.present);
    for (at = 0; at < o.size; at++)
        building_chunks_read(o.bytes, at, &chunks);
    check("every cut of a trailer is read with no crash", 1);
}

/* A building of 1 by 1 cells and 1 floor, with no name, and its cells and areas: all zero. */
static size_t make_building(Out *o, uint32_t version)
{
    uint32_t cells = 4, cell_bytes = 6 * 4 + 32 + 8 + (version > 9 ? 8 : 0), i;

    memset(o, 0, sizeof *o);
    u32(o, version);
    for (i = 0; i < 64; i++)
        u8(o, 0);
    u32(o, 1);
    u32(o, 1);
    u32(o, 1);
    u32(o, 0);
    u32(o, 0);
    for (i = 0; i < cells * cell_bytes; i++)
        u8(o, 0);
    if (version > 8)
        for (i = 0; i < 16 * 6 * 4; i++)
            u8(o, 0);
    return o->size;
}

static void test_map_check(void)
{
    Out o;
    size_t body;

    body = make_building(&o, 10);
    check("a building of version 10 passes", map_check_building(o.bytes, o.size) == NULL);
    u8(&o, 0xff);
    u8(&o, 0xee);
    check("a version 10 file with bytes after the areas passes, as before", map_check_building(o.bytes, o.size) == NULL);

    body = make_building(&o, 1010);
    check("a building of version 1010 with no chunk passes", map_check_building(o.bytes, o.size) == NULL);
    role(&o, 14, 8, "restaurant", "Burger Joint");
    check("a building of version 1010 with a good role passes", map_check_building(o.bytes, o.size) == NULL);
    make_building(&o, 1010);
    role(&o, 99, 8, "restaurant", "Burger Joint");
    check("a building of version 1010 with a bad role is a problem", map_check_building(o.bytes, o.size) != NULL);
    make_building(&o, 1010);
    u8(&o, 1);
    check("a building of version 1010 with a cut chunk is a problem", map_check_building(o.bytes, o.size) != NULL);
    make_building(&o, 11);
    check("a version 11 is refused", map_check_building(o.bytes, o.size) != NULL);
    (void)body;
}

/* The text with the records of the file. */
static size_t records(Out *o, unsigned version, const char *words)
{
    const size_t at = begin(o, "RECS");
    size_t i;

    o->bytes[at + 4] = (uint8_t)version;
    u32(o, (uint32_t)strlen(words));
    for (i = 0; words[i] != 0; i++)
        u8(o, (unsigned char)words[i]);
    end(o, at);
    return at;
}

static void test_records(void)
{
    static const char lamp[] = "[lamp]\ntype=light\nposition=1, 2, 3\n";
    Out o;
    size_t at, length = 0;
    char *words;

    make_building(&o, 1010);
    at = records(&o, 1, lamp);
    check("a building with records passes", map_check_building(o.bytes, o.size) == NULL);
    words = map_file_records("data/building/bar1.sbb", o.bytes, o.size, &length);
    check("the text of the file", words != NULL && length == sizeof lamp - 1 && memcmp(words, lamp, length) == 0);
    free(words);
    o.bytes[at + 8]++;
    check("a length that is not the one of the chunk", map_check_building(o.bytes, o.size) != NULL);
    words = map_file_records("data/building/bar1.sbb", o.bytes, o.size, &length);
    check("a bad chunk gives an empty text", words != NULL && length == 0);
    free(words);

    make_building(&o, 1010);
    records(&o, 2, lamp);
    check("records of another version are a problem", map_check_building(o.bytes, o.size) != NULL);
    make_building(&o, 10);
    records(&o, 1, lamp);
    words = map_file_records("data/building/bar1.sbb", o.bytes, o.size, &length);
    check("a file of the original game has no records", words != NULL && length == 0);
    free(words);
    check("the files of a map", map_file_is("data/city.sbc") && map_file_is("data/block/a.sbl") && map_file_is("data/building/a.sbb") && !map_file_is("texture/a.png"));
}

int main(void)
{
    test_role();
    test_anchors_and_meta();
    test_map_check();
    test_records();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
