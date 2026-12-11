/* The chunks of a block file of version 3 (slice S5b, step 3 of docs/modular.md): the parts of a block that are models of the
 * registry, and the meta pairs. The layout is in docs/modular.md. The code works on memory only and needs no game file. */
#ifndef SR_BLOCK_CHUNKS_H
#define SR_BLOCK_CHUNKS_H

#include <stddef.h>
#include <stdint.h>

#include "building_chunks.h"
#include "chunk_file.h"

#define BLOCK_FILE_VERSION_CHUNKS 3
#define BLOCK_MESH_PARTS_MAX 64
#define BLOCK_MESH_POSITION_RANGE 16.0f
#define BLOCK_MESH_SCALE_MAX 16.0f
#define BLOCK_MESH_COLLISION 1u
#define BLOCK_CHUNK_ISSUES 4
/* The most bytes of the trailer after the boxes. The game reads the file in one buffer of a fixed size. */
#define BLOCK_TRAILER_MAX (32 * 1024)

/* A part of a block: a model of the registry with its texture. The place is in cells of the block. */
typedef struct BlockMeshPart {
    char model[CHUNK_KEY_MAX + 1];
    char texture[CHUNK_KEY_MAX + 1]; /* empty: the model keeps its own texture */
    float pos[3];
    int turn; /* 0 to 3 */
    float scale;
    uint32_t flags; /* BLOCK_MESH_COLLISION */
} BlockMeshPart;

typedef struct BlockChunks {
    int part_count;
    BlockMeshPart parts[BLOCK_MESH_PARTS_MAX];
    int meta_count;
    BuildingMeta meta[BUILDING_META_MAX];
    /* One text for each chunk that was refused. A refused chunk leaves its part empty. */
    int issue_count;
    char issues[BLOCK_CHUNK_ISSUES][96];
} BlockChunks;

/* Read the trailer that follows the boxes of a file of version 3. A framing error refuses the whole trailer. A bad value refuses
 * that chunk only. Every refusal is an issue. Return the number of issues. */
int block_chunks_read(const uint8_t *trailer, size_t size, BlockChunks *out);

#endif /* SR_BLOCK_CHUNKS_H */
