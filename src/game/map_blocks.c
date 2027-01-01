/* The copies of the blocks on the map. See map_blocks.h. */
#include "map_blocks.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "area.h"
#include "mod_names.h"
#include "sr_runtime.h"

#define TURNS 4
#define SIDE 8 /* the sectors of a chunk, and the blocks of a sector, along one axis */
#define CELLS (SIDE * SIDE * SIDE)

/* The copies of all the files side by side. The ones of file i are at first[i] to first[i + 1] - 1. */
static MapBlock *copies;
static int *first;
static int file_count;
static int is_ready;

void map_blocks_clear(void)
{
    free(copies);
    free(first);
    copies = NULL;
    first = NULL;
    file_count = 0;
    is_ready = 0;
}

/* The number of the file of a block word times 4, plus its turns, or -1. area_createsblocks gives the files numbers with no gap, and the corner blocks
 * come right after them. */
static int variant_of(uint32_t word)
{
    const int number = (int)(word & 0xffff) - sr_data_blocklist.file_blocks[0];

    return BLOCK_KIND(word) == BLOCK_SPEC && number >= 0 && number < file_count * TURNS ? number : -1;
}

/* Count the copies, or write them when "next" has the place of the next one of each file. */
static void take(uint32_t word, int x, int y, int z, int *counts, int *next)
{
    const int variant = variant_of(word);
    const AreaBlock *block;
    MapBlock *b;

    if (variant < 0)
        return;
    if (next == NULL) {
        counts[variant / TURNS]++;
        return;
    }
    /* A door can open between the two walks, so a copy must still have room. */
    if (next[variant / TURNS] >= first[variant / TURNS + 1])
        return;
    block = &sr_data_area_block[word & 0xffff];
    b = &copies[next[variant / TURNS]++];
    b->x = x;
    b->y = y;
    b->z = z;
    b->size_x = block->size_x;
    b->size_y = block->size_y;
    b->size_z = block->size_z;
    b->turns = variant % TURNS;
}

static void walk_sector(const BlockSector *sector, int x, int y, int z, int *counts, int *next)
{
    int i;

    for (i = 0; i < CELLS; i++) {
        const int at_x = x + i % SIDE, at_y = y + i / (SIDE * SIDE), at_z = z + i / SIDE % SIDE;

        take(sector->blocks[i], at_x, at_y, at_z, counts, next);
        take(sector->interior[i], at_x, at_y, at_z, counts, next);
    }
}

static void walk(int *counts, int *next)
{
    const Area *area = &g_areas[0];
    const int *index = (const int *)(uintptr_t)area->chunk_index;
    int x, y, z, i;

    for (y = 0; y < area->size_y; y++)
        for (z = 0; z < area->size_z; z++)
            for (x = 0; x < area->size_x; x++) {
                const int chunk = index[(area->size_z * y + z) * area->size_x + x];

                for (i = 0; chunk >= 0 && i < CELLS; i++) {
                    const int sector = area->chunks[chunk].sectors[i];

                    if (sector >= 0 && sector < NUM_SECTORS)
                        walk_sector(&g_sectors[sector], (x * SIDE + i % SIDE) * SIDE, (y * SIDE + i / (SIDE * SIDE)) * SIDE,
                                    (z * SIDE + i / SIDE % SIDE) * SIDE, counts, next);
                }
            }
}

static void read_map(void)
{
    int *next;
    int i, total = 0;

    map_blocks_clear();
    is_ready = 1;
    file_count = (sr_data_blocklist.corner_up[0] - sr_data_blocklist.file_blocks[0]) / TURNS;
    if (!g_areas[0].active || g_areas[0].chunk_index == 0 || file_count <= 0) {
        file_count = 0;
        return;
    }
    first = calloc((size_t)file_count + 1, sizeof *first);
    next = calloc((size_t)file_count + 1, sizeof *next);
    if (first != NULL && next != NULL) {
        walk(next, NULL);
        for (i = 0; i < file_count; i++) {
            first[i] = total;
            total += next[i];
            next[i] = first[i];
        }
        first[file_count] = total;
        copies = malloc((size_t)(total + 1) * sizeof *copies);
    }
    if (copies == NULL) {
        map_blocks_clear();
        is_ready = 1;
    } else {
        walk(NULL, next);
    }
    free(next);
}

const MapBlock *map_blocks_of(const char *name, int *count)
{
    int i;

    *count = 0;
    if (!is_ready)
        read_map();
    for (i = 0; i < file_count; i++)
        if (mod_name_equal(sr_data_area_block[sr_data_blocklist.file_blocks[0] + i * TURNS].name, name)) {
            *count = first[i + 1] - first[i];
            return *count > 0 ? &copies[first[i]] : NULL;
        }
    return NULL;
}
