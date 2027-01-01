/* The chunks of a city file of version 1006 (slice S5b of docs/modular.md): the roles of the placed buildings and the meta pairs. The things, the
 * lights and the spawn points of a map are records (chunk_records). The code works on memory only and needs no game file. */
#ifndef SR_CITY_CHUNKS_H
#define SR_CITY_CHUNKS_H

#include <stddef.h>
#include <stdint.h>

#include "building_chunks.h"
#include "chunk_file.h"
#include "content_limits.h"

/* The limits of the values of a city file. A block position fits the grid of the game (64 chunks of 64 blocks), and a side of
 * a street has at most 16 lanes: the game loops over each block, so a large number would stop it for hours. */
#define CITY_BLOCK_MAX 4095
#define CITY_LANES_MAX 16
#define CITY_FILE_VERSION_CHUNKS (MAP_CHUNKS_VERSION + 6)
#define CITY_ROLES_MAX CONTENT_CITY_ROLES
#define CITY_META_MAX BUILDING_META_MAX
#define CITY_CHUNK_ISSUES 4
/* The most bytes of the trailer after the buildings. The game reads the file in one buffer of a fixed size. */
#define CITY_TRAILER_MAX CONTENT_MAP_TRAILER_BYTES

/* The role of one placed building. It replaces the role of the file of that building. */
typedef struct CityRole {
    uint32_t building; /* the index in the list of buildings of the city */
    int kind;
    int max_rows;
    char label[CHUNK_NAME_MAX + 1];
    char title[BUILDING_ROLE_TITLE_MAX + 1];
} CityRole;

typedef struct CityChunks {
    int role_count;
    CityRole roles[CITY_ROLES_MAX];
    int meta_count;
    BuildingMeta meta[CITY_META_MAX];
    /* One text for each chunk that was refused. A refused chunk leaves its part empty. */
    int issue_count;
    char issues[CITY_CHUNK_ISSUES][96];
} CityChunks;

/* Read the trailer that follows the body of a file of version 1006. "num_buildings" is the number of buildings in the body: a
 * role must point at one of them. A framing error (a length past the end, a tag twice) refuses the whole trailer. A bad value
 * refuses that chunk only. Every refusal is an issue. Return the number of issues. */
int city_chunks_read(const uint8_t *trailer, size_t size, uint32_t num_buildings, CityChunks *out);

/* The role of the placed building with this index, or NULL. */
const CityRole *city_chunks_role(const CityChunks *chunks, uint32_t building);

#endif /* SR_CITY_CHUNKS_H */
