#include "map_check.h"

#include <stdlib.h>
#include <string.h>

#include "block_chunks.h"
#include "building_chunks.h"
#include "city_chunks.h"

/* A cursor over the bytes of a file. A read past the end sets "bad" and gives 0. */
typedef struct Cursor {
    const uint8_t *data;
    size_t size;
    size_t at;
    int bad;
} Cursor;

static uint32_t take(Cursor *cursor)
{
    uint32_t value;

    if (cursor->bad || cursor->size - cursor->at < 4) {
        cursor->bad = 1;
        return 0;
    }
    value = (uint32_t)cursor->data[cursor->at] | (uint32_t)cursor->data[cursor->at + 1] << 8 |
            (uint32_t)cursor->data[cursor->at + 2] << 16 | (uint32_t)cursor->data[cursor->at + 3] << 24;
    cursor->at += 4;
    return value;
}

static uint16_t take16(Cursor *cursor)
{
    uint16_t value;

    if (cursor->bad || cursor->size - cursor->at < 2) {
        cursor->bad = 1;
        return 0;
    }
    value = (uint16_t)(cursor->data[cursor->at] | cursor->data[cursor->at + 1] << 8);
    cursor->at += 2;
    return value;
}

static const uint8_t *take_bytes(Cursor *cursor, size_t count)
{
    const uint8_t *at;

    if (cursor->bad || cursor->size - cursor->at < count) {
        cursor->bad = 1;
        return NULL;
    }
    at = cursor->data + cursor->at;
    cursor->at += count;
    return at;
}

/* A float is finite when its exponent is not all ones. */
static int finite_bits(uint32_t bits)
{
    return (bits & 0x7f800000u) != 0x7f800000u;
}

#define TOO_LARGE "chunk data too large (max 512 KB)"

static const char *check_records(const uint8_t *trailer, size_t size)
{
    const char *text;
    size_t length;

    return chunk_records(trailer, size, &text, &length) < 0 ? "invalid RECS chunk" : NULL;
}

/* ---- blocks ---- */

enum { BLOCK_MAX_SIZE = 16, BLOCK_MAX_STEPS = 64, BLOCK_SLOTS = 16, BLOCK_MAX_SURFACES = 1024, BLOCK_MAX_BOXES = 1024 };

/* "trailer" gets the place of the chunks, or 0 for a file with no chunks. */
static const char *check_block(const uint8_t *file, size_t size, size_t *trailer)
{
    Cursor cursor = {file, size, 0, 0};
    uint32_t version, count, i, k;

    if (file == NULL)
        return "file is empty";
    version = take(&cursor);
    if (cursor.bad || (version - 1u >= 2u && version != BLOCK_FILE_VERSION_CHUNKS))
        return "unsupported block version, expected 1, 2 or 1002";
    /* The size, then floor, ceiling and four wall values, then the number of surfaces. */
    for (i = 0; i < 3; i++)
        if (take(&cursor) - 1u >= BLOCK_MAX_SIZE)
            return "invalid block size, expected 1 to 16 cells";
    for (i = 0; i < 6; i++)
        take(&cursor);
    count = take(&cursor);
    if (cursor.bad)
        return "unexpected end of file";
    if (count > BLOCK_MAX_SURFACES)
        return "too many surfaces (max 1024)";
    for (i = 0; i < count; i++) {
        uint32_t tu = take(&cursor), nu = take(&cursor), tv = take(&cursor), nv = take(&cursor), slot = take(&cursor);

        take(&cursor);
        if (cursor.bad)
            return "unexpected end of file";
        if (tu - 1u >= 3u || tv - 1u >= 3u || nu - 1u >= BLOCK_MAX_STEPS || nv - 1u >= BLOCK_MAX_STEPS || slot >= BLOCK_SLOTS)
            return "surface has an invalid degree, step count or texture slot";
        for (k = 0; k < 16 * 5; k++)
            if (!finite_bits(take(&cursor)) && !cursor.bad)
                return "invalid number (NaN or infinity)";
        if (cursor.bad)
            return "unexpected end of file";
    }
    if (version > 1) {
        count = take(&cursor);
        if (cursor.bad)
            return "unexpected end of file";
        if (count > BLOCK_MAX_BOXES)
            return "too many boxes (max 1024)";
        for (i = 0; i < count; i++) {
            for (k = 0; k < 24; k++)
                if (!finite_bits(take(&cursor)) && !cursor.bad)
                    return "invalid number (NaN or infinity)";
            for (k = 0; k < 6; k++)
                if (take(&cursor) >= BLOCK_SLOTS && !cursor.bad)
                    return "box has an invalid texture slot";
            take(&cursor);
            if (cursor.bad)
                return "unexpected end of file";
        }
    }
    /* Versions 1 and 2 end with the boxes, and the reader of the game ignores what follows. Version 1002 holds chunks there (slice
     * S5b). A bad chunk is a problem here, and the reader drops that chunk. */
    if (version == BLOCK_FILE_VERSION_CHUNKS) {
        BlockChunks *chunks;
        int issues;

        *trailer = cursor.at;
        if (cursor.size - cursor.at > BLOCK_TRAILER_MAX)
            return TOO_LARGE;
        chunks = malloc(sizeof *chunks);
        if (chunks == NULL)
            return "out of memory";
        issues = block_chunks_read(cursor.data + cursor.at, cursor.size - cursor.at, chunks);
        free(chunks);
        if (issues > 0)
            return "invalid MESH or META chunk";
        return check_records(cursor.data + cursor.at, cursor.size - cursor.at);
    }
    return NULL;
}

/* ---- buildings ---- */

enum { BUILDING_MAX_SIDE = 63, BUILDING_MAX_NAMES = 256, BUILDING_NAME_SIZE = 64, BUILDING_AREAS = 16, AREA_INTS = 6 };

/* A block word is zero, the floor slab, or a block of the list of the file: bit 31 set, bits 29 and 30 clear, two
 * rotation bits at 24, and a list number below the list size. */
static int block_word_ok(uint32_t word, uint32_t num_blocks, uint32_t extra)
{
    if (word == 0 || word == extra)
        return 1;
    return (word & 0xfcfffc00u) == 0x80000000u && (word & 0x3ffu) < num_blocks;
}

/* "trailer" gets the place of the chunks, or 0 for a file with no chunks. */
static const char *check_building(const uint8_t *file, size_t size, size_t *trailer)
{
    Cursor cursor = {file, size, 0, 0};
    uint32_t version, size_x, size_z, floors, num_materials, num_blocks, f, r, c, i;

    if (file == NULL)
        return "file is empty";
    version = take(&cursor);
    if (cursor.bad || (version - 6u > 4u && version != BUILDING_FILE_VERSION_CHUNKS))
        return "unsupported building version, expected 6 to 10 or 1010";
    take_bytes(&cursor, BUILDING_NAME_SIZE);
    size_x = take(&cursor);
    size_z = take(&cursor);
    floors = take(&cursor);
    if (cursor.bad)
        return "unexpected end of file";
    if (size_x > BUILDING_MAX_SIDE || size_z > BUILDING_MAX_SIDE || floors > BUILDING_MAX_SIDE)
        return "building too large (max 63 per axis)";
    num_materials = take(&cursor);
    if (cursor.bad || num_materials > BUILDING_MAX_NAMES)
        return "too many materials (max 256), or unexpected end of file";
    take_bytes(&cursor, (size_t)num_materials * BUILDING_NAME_SIZE);
    num_blocks = take(&cursor);
    if (cursor.bad || num_blocks > BUILDING_MAX_NAMES)
        return "too many blocks (max 256), or unexpected end of file";
    take_bytes(&cursor, (size_t)num_blocks * BUILDING_NAME_SIZE);
    if (cursor.bad)
        return "unexpected end of file";
    for (f = 0; f < floors; f++)
        for (r = 0; r <= size_z; r++)
            for (c = 0; c <= size_x; c++) {
                uint32_t outer = take(&cursor), inner = take(&cursor), bit18 = 0, row, column, bit16, guard = 0;

                if (version > 6)
                    bit18 = take(&cursor);
                row = take(&cursor);
                column = take(&cursor);
                bit16 = take(&cursor);
                for (i = 0; i < 16; i++)
                    take16(&cursor);
                take(&cursor);
                take(&cursor);
                if (version > 9) {
                    guard = take(&cursor);
                    take(&cursor);
                }
                if (cursor.bad)
                    return "unexpected end of file in the cells";
                if (!block_word_ok(outer, num_blocks, 0x40000000u) || !block_word_ok(inner, num_blocks, 0xffffu) ||
                    bit18 >= 16 || row >= 16 || column >= 16 || bit16 >= 2 || guard >= 5)
                    return "cell has an invalid block or value";
            }
    if (version > 8)
        take_bytes(&cursor, (size_t)BUILDING_AREAS * AREA_INTS * 4);
    if (cursor.bad)
        return "unexpected end of file in the areas";
    /* The old versions end with the areas, and the readers of the game ignore what follows. Version 1010 holds chunks there
     * (slice S5b). This check is stricter than the reader: a bad chunk is a problem here, and the reader drops that chunk. */
    if (version == BUILDING_FILE_VERSION_CHUNKS) {
        BuildingChunks chunks;

        *trailer = cursor.at;
        if (cursor.size - cursor.at >= BUILDING_TRAILER_MAX)
            return TOO_LARGE;
        if (building_chunks_read(cursor.data + cursor.at, cursor.size - cursor.at, &chunks) > 0)
            return "invalid ROLE, ANCH or META chunk";
        return check_records(cursor.data + cursor.at, cursor.size - cursor.at);
    }
    return NULL;
}

/* ---- the city ---- */

enum { CITY_INTERSECTION_SIZE = 12, CITY_STREET_SIZE = 52, CITY_STREET_NAME = 32, CITY_TILES = 0x100000,
       CITY_BUILDING_SIZE = 80, CITY_BUILDING_NAME = 64, CITY_MAX_INTERSECTIONS = 1024, CITY_MAX_STREETS = 512,
       CITY_MAX_BUILDINGS = CONTENT_CITY_BUILDINGS };

/* "trailer" gets the place of the chunks, or 0 for a file with no chunks. */
static const char *check_city(const uint8_t *file, size_t size, size_t *trailer)
{
    Cursor cursor = {file, size, 0, 0};
    uint32_t version, num_intersections, num_streets, num_buildings, i;
    const uint8_t *streets, *intersections;

    if (file == NULL)
        return "file is empty";
    version = take(&cursor);
    if (cursor.bad || (version != 6 && version != CITY_FILE_VERSION_CHUNKS))
        return "unsupported city version, expected 6 or 1006";
    num_intersections = take(&cursor);
    if (cursor.bad || num_intersections > CITY_MAX_INTERSECTIONS)
        return "too many intersections (max 1024), or unexpected end of file";
    intersections = take_bytes(&cursor, (size_t)num_intersections * CITY_INTERSECTION_SIZE);
    num_streets = take(&cursor);
    if (cursor.bad || num_streets > CITY_MAX_STREETS)
        return "too many streets (max 512), or unexpected end of file";
    streets = take_bytes(&cursor, (size_t)num_streets * CITY_STREET_SIZE);
    take_bytes(&cursor, CITY_TILES);
    num_buildings = take(&cursor);
    if (cursor.bad || num_buildings > CITY_MAX_BUILDINGS)
        return "too many buildings (max 1024), or unexpected end of file";
    /* Version 6 ends with the buildings. Version 1006 holds chunks after them (slice S5b). */
    if (version == 6 ? (size_t)num_buildings * CITY_BUILDING_SIZE != size - cursor.at
                     : (size_t)num_buildings * CITY_BUILDING_SIZE > size - cursor.at)
        return "file size does not match the item counts";
    for (i = 0; i < num_intersections; i++) {
        Cursor part = {intersections + (size_t)i * CITY_INTERSECTION_SIZE, CITY_INTERSECTION_SIZE, 0, 0};
        uint32_t x = take(&part), z;

        take(&part);
        z = take(&part);
        if (x > CITY_BLOCK_MAX || z > CITY_BLOCK_MAX)
            return "intersection is outside the map";
    }
    for (i = 0; i < num_streets; i++) {
        const uint8_t *street = streets + (size_t)i * CITY_STREET_SIZE;
        Cursor part = {street, CITY_STREET_SIZE, 0, 0};
        uint32_t a = take(&part), b = take(&part);

        if (a >= num_intersections || b >= num_intersections)
            return "street uses an invalid intersection";
        take(&part);
        if (take(&part) > CITY_LANES_MAX || take(&part) > CITY_LANES_MAX)
            return "too many street lanes (max 16 per side)";
        if (memchr(street + 20, 0, CITY_STREET_NAME) == NULL)
            return "street name is not terminated";
    }
    for (i = 0; i < num_buildings; i++) {
        const uint8_t *building = file + cursor.at + (size_t)i * CITY_BUILDING_SIZE;
        Cursor part = {building + CITY_BUILDING_NAME, CITY_BUILDING_SIZE - CITY_BUILDING_NAME, 0, 0};
        uint32_t turns, x = take(&part), z;

        take(&part);
        z = take(&part);
        turns = take(&part);
        if (x > CITY_BLOCK_MAX || z > CITY_BLOCK_MAX)
            return "building is outside the map";
        if (turns > 3)
            return "invalid building rotation, expected 0 to 3";
        if (memchr(building, 0, CITY_BUILDING_NAME) == NULL)
            return "building name is not terminated";
    }
    /* Like the building check, this one is stricter than the reader: a bad chunk is a problem here, and the game drops it. */
    if (version == CITY_FILE_VERSION_CHUNKS) {
        const size_t at = cursor.at + (size_t)num_buildings * CITY_BUILDING_SIZE;
        CityChunks *chunks;
        int issues;

        *trailer = at;
        if (size - at > CITY_TRAILER_MAX)
            return TOO_LARGE;
        chunks = malloc(sizeof *chunks);
        if (chunks == NULL)
            return "out of memory";
        issues = city_chunks_read(file + at, size - at, num_buildings, chunks);
        free(chunks);
        if (issues > 0)
            return "invalid ROLE or META chunk";
        return check_records(file + at, size - at);
    }
    return NULL;
}

/* ---- a file of any kind ---- */

typedef const char *(*CheckFn)(const uint8_t *file, size_t size, size_t *trailer);

static const char *check(CheckFn fn, const uint8_t *file, size_t size)
{
    size_t trailer = 0;

    return fn(file, size, &trailer);
}

const char *map_check_block(const uint8_t *file, size_t size)
{
    return check(check_block, file, size);
}

const char *map_check_building(const uint8_t *file, size_t size)
{
    return check(check_building, file, size);
}

const char *map_check_city(const uint8_t *file, size_t size)
{
    return check(check_city, file, size);
}

/* "end" has small letters. */
static int ends_with(const char *text, const char *end)
{
    for (; *end != 0 && (*text >= 'A' && *text <= 'Z' ? *text + 32 : *text) == *end; text++, end++)
        ;
    return *end == 0;
}

static CheckFn check_of(const char *path)
{
    static const struct {
        const char *end;
        CheckFn fn;
    } kinds[] = {{".sbl", check_block}, {".sbb", check_building}, {".sbc", check_city}};
    const size_t n = strlen(path);
    size_t i;

    for (i = 0; i < sizeof kinds / sizeof kinds[0]; i++)
        if (n > 4 && ends_with(path + n - 4, kinds[i].end))
            return kinds[i].fn;
    return NULL;
}

int map_file_is(const char *path)
{
    return check_of(path) != NULL;
}

char *map_file_records(const char *path, const uint8_t *file, size_t size, size_t *length)
{
    const CheckFn fn = check_of(path);
    const char *text = NULL;
    size_t trailer = 0;
    char *copy;

    *length = 0;
    if (fn == NULL || fn(file, size, &trailer) != NULL || trailer == 0 || chunk_records(file + trailer, size - trailer, &text, length) <= 0)
        *length = 0;
    copy = malloc(*length + 1);
    if (copy == NULL) {
        *length = 0;
        return NULL;
    }
    if (*length > 0)
        memcpy(copy, text, *length);
    copy[*length] = 0;
    return copy;
}
