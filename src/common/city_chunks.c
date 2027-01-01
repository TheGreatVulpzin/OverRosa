/* The chunks of a city file of version 1006. See city_chunks.h. */
#include <stdio.h>
#include <string.h>

#include "city_chunks.h"

#define CHUNK_VERSION 1

static void issue(CityChunks *out, const char *text)
{
    if (out->issue_count < CITY_CHUNK_ISSUES)
        snprintf(out->issues[out->issue_count], sizeof out->issues[0], "%s", text);
    out->issue_count++;
}

static void read_roles(const Chunk *chunk, uint32_t num_buildings, CityChunks *out)
{
    ChunkCursor cursor;
    CityRole *list = out->roles;
    uint32_t count, i, j;

    chunk_cursor(&cursor, chunk);
    if (chunk_u32(&cursor) != CHUNK_VERSION) {
        issue(out, "ROLE: a version that this reader does not know");
        return;
    }
    count = chunk_u32(&cursor);
    if (!chunk_ok(&cursor) || count > CITY_ROLES_MAX) {
        issue(out, "ROLE: more than 1024 roles, or the chunk is cut");
        return;
    }
    for (i = 0; i < count; i++) {
        CityRole *r = &list[i];

        r->building = chunk_u32(&cursor);
        r->kind = (int)chunk_u32(&cursor);
        r->max_rows = (int)chunk_u32(&cursor);
        chunk_name(&cursor, r->label, 1);
        chunk_text(&cursor, r->title, BUILDING_ROLE_TITLE_MAX);
        if (!chunk_ok(&cursor) || r->building >= num_buildings || r->kind < BUILDING_ROLE_KIND_FIRST ||
            r->kind > BUILDING_ROLE_KIND_LAST || r->max_rows < 0 || r->max_rows > BUILDING_ROLE_MAX_ROWS) {
            issue(out, "ROLE: a role has a bad building, kind, row count, label or title, or the chunk is cut");
            return;
        }
        for (j = 0; j < i; j++)
            if (list[j].building == r->building) {
                issue(out, "ROLE: a building has two roles");
                return;
            }
    }
    out->role_count = (int)count;
}

static void read_meta(const Chunk *chunk, CityChunks *out)
{
    ChunkCursor cursor;
    BuildingMeta list[CITY_META_MAX];
    uint32_t count, i, j;

    chunk_cursor(&cursor, chunk);
    if (chunk_u32(&cursor) != CHUNK_VERSION) {
        issue(out, "META: a version that this reader does not know");
        return;
    }
    count = chunk_u32(&cursor);
    if (!chunk_ok(&cursor) || count > CITY_META_MAX) {
        issue(out, "META: more than 32 pairs, or the chunk is cut");
        return;
    }
    for (i = 0; i < count; i++) {
        chunk_name(&cursor, list[i].key, 0);
        chunk_text(&cursor, list[i].value, BUILDING_META_VALUE_MAX);
        if (!chunk_ok(&cursor)) {
            issue(out, "META: a pair has a bad key or text, or the chunk is cut");
            return;
        }
        for (j = 0; j < i; j++)
            if (strcmp(list[j].key, list[i].key) == 0) {
                issue(out, "META: a key comes twice");
                return;
            }
    }
    memcpy(out->meta, list, (size_t)count * sizeof list[0]);
    out->meta_count = (int)count;
}

int city_chunks_read(const uint8_t *trailer, size_t size, uint32_t num_buildings, CityChunks *out)
{
    Chunk chunks[CHUNK_MAX];
    const Chunk *found;
    const char *why = NULL;
    int count;

    memset(out, 0, sizeof *out);
    if (size == 0)
        return 0;
    count = chunk_split(trailer, size, chunks, CHUNK_MAX, &why);
    if (count < 0) {
        char text[96];

        snprintf(text, sizeof text, "the chunks: %s", why != NULL ? why : "bad data");
        issue(out, text);
        return out->issue_count;
    }
    if ((found = chunk_find(chunks, count, CHUNK_TAG('R', 'O', 'L', 'E'))) != NULL)
        read_roles(found, num_buildings, out);
    if ((found = chunk_find(chunks, count, CHUNK_TAG('M', 'E', 'T', 'A'))) != NULL)
        read_meta(found, out);
    return out->issue_count;
}

const CityRole *city_chunks_role(const CityChunks *chunks, uint32_t building)
{
    int i;

    for (i = 0; i < chunks->role_count; i++)
        if (chunks->roles[i].building == building)
            return &chunks->roles[i];
    return NULL;
}
