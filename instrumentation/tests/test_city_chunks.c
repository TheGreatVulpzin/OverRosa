/* Test of the chunks of a city file of version 7 (src/common/city_chunks.c), of the key reader of the chunk file and of the
 * city check that reads them (src/common/map_check.c). It needs no game file and no window. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "city_chunks.h"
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
    uint8_t *bytes;
    size_t size;
} Out;

#define OUT_MAX (1u << 21)

static void out_init(Out *o)
{
    if (o->bytes == NULL)
        o->bytes = malloc(OUT_MAX);
    memset(o->bytes, 0, OUT_MAX);
    o->size = 0;
}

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

/* A name or a key: a byte of length and the bytes. */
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

static void role(Out *o, uint32_t building, uint32_t kind, uint32_t rows, const char *label, const char *title)
{
    size_t at = begin(o, "ROLE");

    u32(o, 1);
    u32(o, building);
    u32(o, kind);
    u32(o, rows);
    name(o, label);
    text(o, title);
    end(o, at);
}

static void place(Out *o, const char *key, float x, float y, float z, float heading, uint32_t state)
{
    name(o, key);
    f32(o, x);
    f32(o, y);
    f32(o, z);
    f32(o, heading);
    u32(o, state);
}

static void spawn(Out *o, const char *label, unsigned kind, float x, float y, float z, float heading)
{
    name(o, label);
    u8(o, kind);
    f32(o, x);
    f32(o, y);
    f32(o, z);
    f32(o, heading);
}

static void test_key(void)
{
    static const struct {
        const char *key;
        int ok;
    } cases[] = {
        {"crate", 1},         {"mymod:crate", 1}, {"my_mod2:crate_3", 1}, {":crate", 0},     {"mod:", 0},
        {"a:b:c", 0},         {"Crate", 1},       {"my-mod:crate", 1},    {"mod crate", 0},  {"mod::x", 0},
        {"smoke.reg:bell", 1}, {".a:b", 0},       {"a.:b", 0},            {"a..b:c", 0},     {"a:b.", 0},
        {"", 0},
    };
    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        uint8_t data[80];
        Chunk chunk;
        ChunkCursor cursor;
        char key[CHUNK_KEY_MAX + 1];
        size_t n = strlen(cases[i].key);

        data[0] = (uint8_t)n;
        memcpy(data + 1, cases[i].key, n);
        chunk.tag = 0;
        chunk.data = data;
        chunk.length = n + 1;
        chunk_cursor(&cursor, &chunk);
        chunk_key(&cursor, key);
        check(cases[i].key, chunk_ok(&cursor) == cases[i].ok);
    }
    {
        uint8_t data[80];
        Chunk chunk;
        ChunkCursor cursor;
        char key[CHUNK_KEY_MAX + 1];

        memset(data, 'a', sizeof data);
        data[0] = 64;
        chunk.tag = 0;
        chunk.data = data;
        chunk.length = 65;
        chunk_cursor(&cursor, &chunk);
        chunk_key(&cursor, key);
        check("a key of 64 bytes is refused", !chunk_ok(&cursor));
        data[0] = 63;
        chunk_cursor(&cursor, &chunk);
        chunk_key(&cursor, key);
        check("a key of 63 bytes passes", chunk_ok(&cursor));
        data[0] = 10;
        chunk.length = 5;
        chunk_cursor(&cursor, &chunk);
        chunk_key(&cursor, key);
        check("a cut key is refused", !chunk_ok(&cursor));
    }
}

static CityChunks *chunks;

static void test_roles(void)
{
    Out o = {0};

    out_init(&o);
    {
        size_t at = begin(&o, "ROLE");

        u32(&o, 2);
        u32(&o, 3);
        u32(&o, 14);
        u32(&o, 8);
        name(&o, "restaurant");
        text(&o, "Burger Joint");
        u32(&o, 0);
        u32(&o, 9);
        u32(&o, 0);
        name(&o, "");
        text(&o, "");
        end(&o, at);
    }
    check("good roles", city_chunks_read(o.bytes, o.size, 5, chunks) == 0 && chunks->role_count == 2 &&
                            chunks->roles[0].building == 3 && chunks->roles[0].kind == 14 && chunks->roles[0].max_rows == 8 &&
                            strcmp(chunks->roles[0].label, "restaurant") == 0 && chunks->roles[1].kind == 9);
    check("a role for a building past the list is refused", city_chunks_read(o.bytes, o.size, 3, chunks) == 1 && chunks->role_count == 0);
    out_init(&o);
    role(&o, 1, 8, 4, "a", "");
    check("a kind below 9 is refused", city_chunks_read(o.bytes, o.size, 5, chunks) == 1 && chunks->role_count == 0);
    out_init(&o);
    role(&o, 1, 16, 4, "a", "");
    check("a kind above 15 is refused", city_chunks_read(o.bytes, o.size, 5, chunks) == 1);
    out_init(&o);
    role(&o, 1, 14, 17, "a", "");
    check("more than 16 rows is refused", city_chunks_read(o.bytes, o.size, 5, chunks) == 1);
    out_init(&o);
    role(&o, 1, 14, 4, "Bad Label", "");
    check("a bad label is refused", city_chunks_read(o.bytes, o.size, 5, chunks) == 1);
    {
        size_t at;

        out_init(&o);
        at = begin(&o, "ROLE");
        u32(&o, 2);
        for (int i = 0; i < 2; i++) {
            u32(&o, 1);
            u32(&o, 14);
            u32(&o, 4);
            name(&o, "a");
            text(&o, "");
        }
        end(&o, at);
        check("two roles for one building are refused", city_chunks_read(o.bytes, o.size, 5, chunks) == 1 && chunks->role_count == 0);
        out_init(&o);
        at = begin(&o, "ROLE");
        u32(&o, CITY_ROLES_MAX + 1);
        end(&o, at);
        check("more than 1024 roles is refused", city_chunks_read(o.bytes, o.size, 5000, chunks) == 1);
    }
}

static void test_places_and_spawns(void)
{
    Out o = {0};
    size_t at;
    int i;

    out_init(&o);
    at = begin(&o, "PLCE");
    u32(&o, 2);
    place(&o, "crate", 100.0f, 6.0f, 200.0f, 1.5f, 0);
    place(&o, "mymod:barrel", 0.0f, 0.0f, 2048.0f, -3.0f, 7);
    end(&o, at);
    at = begin(&o, "SPWN");
    u32(&o, 3);
    spawn(&o, "start", 0, 10.0f, 6.0f, 20.0f, 0.0f);
    spawn(&o, "start", 0, 11.0f, 6.0f, 20.0f, 0.0f);
    spawn(&o, "taxi", 1, 50.0f, 6.0f, 60.0f, 3.14f);
    end(&o, at);
    check("good places and spawns", city_chunks_read(o.bytes, o.size, 0, chunks) == 0 && chunks->place_count == 2 &&
                                        strcmp(chunks->places[1].key, "mymod:barrel") == 0 && chunks->places[1].state == 7 &&
                                        chunks->spawn_count == 3 && chunks->spawns[2].kind == 1);
    check("spawn points by name", city_chunks_spawn_count(chunks, "start") == 2 && city_chunks_spawn_count(chunks, "none") == 0 &&
                                      city_chunks_spawn(chunks, "start", 1)->pos[0] == 11.0f &&
                                      city_chunks_spawn(chunks, "start", 2) == NULL && city_chunks_spawn(chunks, "taxi", 0)->kind == 1);

    out_init(&o);
    at = begin(&o, "PLCE");
    u32(&o, 1);
    place(&o, "crate", 2049.0f, 0.0f, 0.0f, 0.0f, 0);
    end(&o, at);
    check("a place outside the map is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1 && chunks->place_count == 0);
    out_init(&o);
    at = begin(&o, "PLCE");
    u32(&o, 1);
    place(&o, "crate", -1.0f, 0.0f, 0.0f, 0.0f, 0);
    end(&o, at);
    check("a negative place is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1);
    out_init(&o);
    at = begin(&o, "PLCE");
    u32(&o, 1);
    place(&o, "crate", 1.0f, 0.0f, 0.0f, 101.0f, 0);
    end(&o, at);
    check("a turn above 100 is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1);
    out_init(&o);
    at = begin(&o, "PLCE");
    u32(&o, 1);
    name(&o, "crate");
    u32(&o, 0x7fc00000u);
    f32(&o, 0.0f);
    f32(&o, 0.0f);
    f32(&o, 0.0f);
    u32(&o, 0);
    end(&o, at);
    check("a place that is not a number is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1);
    out_init(&o);
    at = begin(&o, "PLCE");
    u32(&o, 1);
    place(&o, "Bad Key", 1.0f, 0.0f, 0.0f, 0.0f, 0);
    end(&o, at);
    check("a bad key is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1);
    out_init(&o);
    at = begin(&o, "PLCE");
    u32(&o, CITY_PLACES_MAX + 1);
    end(&o, at);
    check("more than 1024 objects is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1);
    out_init(&o);
    at = begin(&o, "PLCE");
    u32(&o, CITY_PLACES_MAX);
    for (i = 0; i < CITY_PLACES_MAX; i++)
        place(&o, "crate", (float)i, 0.0f, 0.0f, 0.0f, 0);
    end(&o, at);
    check("1024 objects pass", city_chunks_read(o.bytes, o.size, 0, chunks) == 0 && chunks->place_count == CITY_PLACES_MAX);

    out_init(&o);
    at = begin(&o, "SPWN");
    u32(&o, 1);
    spawn(&o, "x", 3, 1.0f, 0.0f, 0.0f, 0.0f);
    end(&o, at);
    check("a spawn kind above 2 is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1 && chunks->spawn_count == 0);
    out_init(&o);
    at = begin(&o, "SPWN");
    u32(&o, 1);
    spawn(&o, "", 0, 1.0f, 0.0f, 0.0f, 0.0f);
    end(&o, at);
    check("a spawn with no name is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1);
    out_init(&o);
    at = begin(&o, "SPWN");
    u32(&o, 1);
    spawn(&o, "x", 0, 1.0f, 3000.0f, 0.0f, 0.0f);
    end(&o, at);
    check("a spawn outside the map is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1);
    out_init(&o);
    at = begin(&o, "SPWN");
    u32(&o, CITY_SPAWNS_MAX + 1);
    end(&o, at);
    check("more than 1024 spawns is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1);
}

static void test_meta_and_framing(void)
{
    Out o = {0};
    size_t at;

    out_init(&o);
    at = begin(&o, "META");
    u32(&o, 3);
    name(&o, "name");
    text(&o, "Test City");
    name(&o, "sky");
    text(&o, "clear");
    name(&o, "hour");
    text(&o, "12");
    end(&o, at);
    check("good meta", city_chunks_read(o.bytes, o.size, 0, chunks) == 0 && chunks->meta_count == 3 &&
                           strcmp(chunks->meta[0].value, "Test City") == 0);
    out_init(&o);
    at = begin(&o, "META");
    u32(&o, 2);
    name(&o, "k");
    text(&o, "a");
    name(&o, "k");
    text(&o, "b");
    end(&o, at);
    check("a meta key twice is refused", city_chunks_read(o.bytes, o.size, 0, chunks) == 1 && chunks->meta_count == 0);

    /* A bad chunk leaves the others, and an unknown chunk is skipped. */
    out_init(&o);
    at = begin(&o, "META");
    u32(&o, 1);
    name(&o, "Bad");
    text(&o, "a");
    end(&o, at);
    role(&o, 0, 13, 2, "clothes", "Clothes");
    at = begin(&o, "FUTR");
    u32(&o, 99);
    end(&o, at);
    check("a bad chunk leaves the others", city_chunks_read(o.bytes, o.size, 1, chunks) == 1 && chunks->role_count == 1 &&
                                               chunks->meta_count == 0);

    out_init(&o);
    check("an empty trailer is no issue", city_chunks_read(o.bytes, 0, 0, chunks) == 0 && chunks->role_count == 0);
    role(&o, 0, 14, 4, "a", "");
    role(&o, 0, 14, 4, "a", "");
    check("a tag twice refuses the trailer", city_chunks_read(o.bytes, o.size, 1, chunks) >= 1 && chunks->role_count == 0);
    for (at = 0; at < o.size; at++)
        city_chunks_read(o.bytes, at, 1, chunks);
    check("every cut of a trailer is read with no crash", 1);
}

/* A city of version 6 or 7 with "buildings" buildings, no intersection and no street. The tile map is all zero. */
static size_t make_city(Out *o, uint32_t version, uint32_t buildings)
{
    uint32_t i;

    out_init(o);
    u32(o, version);
    u32(o, 0);
    u32(o, 0);
    for (i = 0; i < 0x100000; i++)
        u8(o, 0);
    u32(o, buildings);
    for (i = 0; i < buildings * 80; i++)
        u8(o, i % 80 == 0 ? 'a' : 0);
    return o->size;
}

static void test_map_check(void)
{
    Out o = {0};

    make_city(&o, 6, 2);
    check("a city of version 6 passes", map_check_city(o.bytes, o.size) == NULL);
    u8(&o, 1);
    check("a city of version 6 with extra bytes is refused, as before", map_check_city(o.bytes, o.size) != NULL);

    make_city(&o, 7, 2);
    check("a city of version 7 with no chunk passes", map_check_city(o.bytes, o.size) == NULL);
    role(&o, 1, 14, 8, "restaurant", "Burger Joint");
    check("a city of version 7 with a good role passes", map_check_city(o.bytes, o.size) == NULL);
    make_city(&o, 7, 2);
    role(&o, 2, 14, 8, "restaurant", "Burger Joint");
    check("a role for a building that does not exist is a problem", map_check_city(o.bytes, o.size) != NULL);
    make_city(&o, 7, 2);
    u8(&o, 1);
    check("a city of version 7 with a cut chunk is a problem", map_check_city(o.bytes, o.size) != NULL);
    make_city(&o, 8, 2);
    check("a version 8 is refused", map_check_city(o.bytes, o.size) != NULL);
    make_city(&o, 7, 2);
    o.size -= 1;
    check("a city of version 7 with a cut building is refused", map_check_city(o.bytes, o.size) != NULL);
}

int main(void)
{
    chunks = malloc(sizeof *chunks);
    if (chunks == NULL)
        return 1;
    test_key();
    test_roles();
    test_places_and_spawns();
    test_meta_and_framing();
    test_map_check();
    printf("%d checks, %d failed\n", checks, failures);
    free(chunks);
    return failures != 0;
}
