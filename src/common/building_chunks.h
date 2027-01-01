/* The chunks of a building file of version 1010 (slice S5b of docs/modular.md): the role (a shop and its label), the named
 * points and the meta pairs. The layout is in docs/modular.md. The code works on memory only and needs no game file. */
#ifndef SR_BUILDING_CHUNKS_H
#define SR_BUILDING_CHUNKS_H

#include <stddef.h>
#include <stdint.h>

#include "chunk_file.h"
#include "content_limits.h"

/* A file with chunks has the version of its body plus this number. The numbers after 6, 10 and 2 belong to the newer versions of Sub Rosa. */
#define MAP_CHUNKS_VERSION 1000
#define BUILDING_FILE_VERSION_CHUNKS (MAP_CHUNKS_VERSION + 10)
#define BUILDING_TRAILER_MAX CONTENT_MAP_TRAILER_BYTES
#define BUILDING_ROLE_KIND_FIRST 9
#define BUILDING_ROLE_KIND_LAST 15
#define BUILDING_ROLE_MAX_ROWS 16
#define BUILDING_ROLE_TITLE_MAX 47
#define BUILDING_ANCHORS_MAX CONTENT_MAP_ANCHORS
#define BUILDING_META_MAX CONTENT_MAP_META
#define BUILDING_META_VALUE_MAX 256
#define BUILDING_ANCHOR_KINDS 4
#define BUILDING_ANCHOR_RANGE 64.0f
#define BUILDING_CHUNK_ISSUES 4

typedef struct BuildingRole {
    int present;
    int kind;
    int max_rows;
    char label[CHUNK_NAME_MAX + 1];
    char title[BUILDING_ROLE_TITLE_MAX + 1];
} BuildingRole;

typedef struct BuildingAnchor {
    char name[CHUNK_NAME_MAX + 1];
    int kind;
    float pos[3];
    int turn;
} BuildingAnchor;

typedef struct BuildingMeta {
    char key[CHUNK_NAME_MAX + 1];
    char value[BUILDING_META_VALUE_MAX + 1];
} BuildingMeta;

typedef struct BuildingChunks {
    BuildingRole role;
    int anchor_count;
    BuildingAnchor anchors[BUILDING_ANCHORS_MAX];
    int meta_count;
    BuildingMeta meta[BUILDING_META_MAX];
    /* One text for each chunk that was refused. A refused chunk leaves its part empty. */
    int issue_count;
    char issues[BUILDING_CHUNK_ISSUES][96];
} BuildingChunks;

/* What the game does with a building file by its name. The number of the team whose base it is (0 to 4), or -1. */
int building_file_team(const char *name);
/* The kind of a building with no role (BuildingRole.kind). BUILDING_ROLE_KIND_FIRST: only walls. */
int building_file_kind(const char *name);
/* The plain word of a kind, such as "guns", or "". The locations of the game name their buildings with it (game_records.c). */
const char *building_kind_word(int kind);

/* Read the trailer that follows the body of a file of version 1010. A framing error (a length past the end, a tag twice)
 * refuses the whole trailer. A bad value refuses that chunk only. Every refusal is an issue. Return the number of issues. */
int building_chunks_read(const uint8_t *trailer, size_t size, BuildingChunks *out);

#endif /* SR_BUILDING_CHUNKS_H */
