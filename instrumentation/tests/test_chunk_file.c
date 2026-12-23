/* Test of the chunk reader (src/common/chunk_file.c). It needs no game file and no window. */
#include <stdio.h>
#include <string.h>

#include "chunk_file.h"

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

/* Append a chunk (tag, length, data) to a buffer. Return the new size. */
static size_t put(uint8_t *buffer, size_t at, const char *tag, const uint8_t *data, uint32_t length)
{
    memcpy(buffer + at, tag, 4);
    buffer[at + 4] = (uint8_t)length;
    buffer[at + 5] = (uint8_t)(length >> 8);
    buffer[at + 6] = (uint8_t)(length >> 16);
    buffer[at + 7] = (uint8_t)(length >> 24);
    if (length > 0)
        memcpy(buffer + at + 8, data, length);
    return at + 8 + length;
}

static void test_split(void)
{
    static const uint8_t role[] = {1, 0, 0, 0, 14, 0, 0, 0};
    static const uint8_t meta[] = {1, 0, 0, 0, 0, 0, 0, 0, 9, 9};
    uint8_t file[128];
    Chunk chunks[CHUNK_MAX];
    const char *why = NULL;
    size_t size = 0, cut;
    int count;

    size = put(file, size, "ROLE", role, sizeof role);
    size = put(file, size, "ZZZZ", meta, sizeof meta);
    count = chunk_split(file, size, chunks, CHUNK_MAX, &why);
    check("two chunks", count == 2);
    check("the tag is found", chunk_find(chunks, count, CHUNK_TAG('R', 'O', 'L', 'E')) != NULL);
    check("an unknown tag stays in the list", chunk_find(chunks, count, CHUNK_TAG('Z', 'Z', 'Z', 'Z')) != NULL);
    check("a tag that is not there gives NULL", chunk_find(chunks, count, CHUNK_TAG('A', 'N', 'C', 'H')) == NULL);
    check("an empty trailer has no chunk", chunk_split(file, 0, chunks, CHUNK_MAX, &why) == 0);

    /* Every cut of a good trailer is either a good prefix of whole chunks or a refusal, and never reads past the end. */
    for (cut = 0; cut <= size; cut++) {
        int n = chunk_split(file, cut, chunks, CHUNK_MAX, &why);

        check("a cut trailer is whole or refused", (cut == 0 && n == 0) || (cut == 8 + sizeof role && n == 1) || (cut == size && n == 2) ||
                                                       n == -1);
    }

    size = put(file, 0, "ROLE", role, sizeof role);
    size = put(file, size, "ROLE", role, sizeof role);
    check("a tag twice is refused", chunk_split(file, size, chunks, CHUNK_MAX, &why) == -1 && why != NULL);
    size = put(file, 0, "ROLE", role, sizeof role);
    file[4] = 200;
    check("a length past the end is refused", chunk_split(file, size, chunks, CHUNK_MAX, &why) == -1);
    size = put(file, 0, "ROLE", role, 3);
    check("a chunk with no version is refused", chunk_split(file, size, chunks, CHUNK_MAX, &why) == -1);
    file[4] = 0xff;
    file[5] = 0xff;
    file[6] = 0xff;
    file[7] = 0xff;
    check("a huge length is refused", chunk_split(file, 16, chunks, CHUNK_MAX, &why) == -1);
    check("a cut header is refused", chunk_split(file, 5, chunks, CHUNK_MAX, &why) == -1);
}

static void test_cursor(void)
{
    static const uint8_t numbers[] = {1, 0, 0, 0, 0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0xc0, 0x7f, 7};
    uint8_t file[128];
    Chunk chunks[CHUNK_MAX];
    ChunkCursor cursor;
    char name[CHUNK_NAME_MAX + 1], text[CHUNK_TEXT_MAX + 1];
    size_t size;

    size = put(file, 0, "TEST", numbers, sizeof numbers);
    chunk_split(file, size, chunks, CHUNK_MAX, NULL);
    chunk_cursor(&cursor, &chunks[0]);
    check("the version", chunk_u32(&cursor) == 1);
    check("a float", chunk_f32(&cursor) == 1.0f && chunk_ok(&cursor));
    chunk_f32(&cursor);
    check("a float that is not a number is refused", !chunk_ok(&cursor));
    check("a read after a failure gives 0", chunk_u32(&cursor) == 0 && !chunk_ok(&cursor));

    {
        static const uint8_t good[] = {1, 0, 0, 0, 5, 'b', 'u', 'r', 'g', '_', 3, 0, 'a', 0xc3, 0xa9};
        static const uint8_t upper[] = {1, 0, 0, 0, 2, 'A', 'b'};
        static const uint8_t space[] = {1, 0, 0, 0, 2, 'a', ' '};
        static const uint8_t empty[] = {1, 0, 0, 0, 0};
        static const uint8_t cut[] = {1, 0, 0, 0, 9, 'a'};
        static const uint8_t control[] = {1, 0, 0, 0, 2, 0, 'a', 1};
        static const uint8_t overlong[] = {1, 0, 0, 0, 2, 0, 0xc0, 0x80};
        static const uint8_t long_text[] = {1, 0, 0, 0, 0x01, 0x01};
        static const uint8_t surrogate[] = {1, 0, 0, 0, 3, 0, 0xed, 0xa0, 0x80};

        size = put(file, 0, "NAME", good, sizeof good);
        chunk_split(file, size, chunks, CHUNK_MAX, NULL);
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_name(&cursor, name, 0);
        check("a name", chunk_ok(&cursor) && strcmp(name, "burg_") == 0);
        chunk_text(&cursor, text, 47);
        check("a text with UTF-8", chunk_ok(&cursor) && strcmp(text, "a\xc3\xa9") == 0);

        size = put(file, 0, "NAME", upper, sizeof upper);
        chunk_split(file, size, chunks, CHUNK_MAX, NULL);
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_name(&cursor, name, 0);
        check("a name with a capital is refused", !chunk_ok(&cursor));

        size = put(file, 0, "NAME", space, sizeof space);
        chunk_split(file, size, chunks, CHUNK_MAX, NULL);
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_name(&cursor, name, 0);
        check("a name with a space is refused", !chunk_ok(&cursor));

        size = put(file, 0, "NAME", empty, sizeof empty);
        chunk_split(file, size, chunks, CHUNK_MAX, NULL);
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_name(&cursor, name, 0);
        check("an empty name is refused when it is needed", !chunk_ok(&cursor));
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_name(&cursor, name, 1);
        check("an empty name is allowed when it is optional", chunk_ok(&cursor) && name[0] == 0);

        size = put(file, 0, "NAME", cut, sizeof cut);
        chunk_split(file, size, chunks, CHUNK_MAX, NULL);
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_name(&cursor, name, 0);
        check("a name that runs past the data is refused", !chunk_ok(&cursor));

        size = put(file, 0, "TEXT", control, sizeof control);
        chunk_split(file, size, chunks, CHUNK_MAX, NULL);
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_text(&cursor, text, 47);
        check("a text with a control character is refused", !chunk_ok(&cursor));

        size = put(file, 0, "TEXT", overlong, sizeof overlong);
        chunk_split(file, size, chunks, CHUNK_MAX, NULL);
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_text(&cursor, text, 47);
        check("an overlong UTF-8 sequence is refused", !chunk_ok(&cursor));

        size = put(file, 0, "TEXT", surrogate, sizeof surrogate);
        chunk_split(file, size, chunks, CHUNK_MAX, NULL);
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_text(&cursor, text, 47);
        check("a surrogate is refused", !chunk_ok(&cursor));

        size = put(file, 0, "TEXT", long_text, sizeof long_text);
        chunk_split(file, size, chunks, CHUNK_MAX, NULL);
        chunk_cursor(&cursor, &chunks[0]);
        chunk_u32(&cursor);
        chunk_text(&cursor, text, 47);
        check("a text above the limit is refused", !chunk_ok(&cursor));
    }
}

/* A record that a later version made longer. The reader takes the bytes that it knows and goes to the next record. */
static void test_record(void)
{
    static const uint8_t data[] = {5, 9, 9, 6, 9, 9, 7};
    Chunk chunk = {0, data, sizeof data};
    ChunkCursor cursor, record;

    chunk_cursor(&cursor, &chunk);
    chunk_record(&cursor, 3, 1, &record);
    check("record: the first one", chunk_u8(&record) == 5 && chunk_ok(&record));
    chunk_record(&cursor, 3, 1, &record);
    check("record: the extra bytes are skipped", chunk_u8(&record) == 6 && chunk_ok(&cursor));
    chunk_u8(&record);
    chunk_u8(&record);
    chunk_u8(&record);
    check("record: a read stays in its record", record.bad && !cursor.bad);
    chunk_record(&cursor, 3, 1, &record);
    check("record: a record past the end is refused", cursor.bad && record.bad && chunk_u8(&record) == 0);
    chunk_cursor(&cursor, &chunk);
    chunk_record(&cursor, 1, 3, &record);
    check("record: a size below the known fields is refused", cursor.bad && record.bad);
}

int main(void)
{
    test_split();
    test_cursor();
    test_record();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
