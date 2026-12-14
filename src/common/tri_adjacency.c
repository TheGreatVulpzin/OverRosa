/* See tri_adjacency.h. */
#include "tri_adjacency.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

enum { TABLE_BITS = 19, TABLE_SIZE = 1 << TABLE_BITS };

/* The corners of the solid triangles, in chains by cell. A corner is 3 * triangle + corner of the triangle. The head of a chain holds
 * the corner plus 1, so 0 is an empty cell. */
static int head[TABLE_SIZE];
static int chain[TRI_ADJACENCY_MAX_TRIS * 3];

/* The cell of a place. The cell is twice the tolerance, so two places that are closer than the tolerance on each axis are in the same
 * cell or in cells that touch, with a wide margin for the rounding of the division. */
static void cell_of(const float *place, float size, int cell[3])
{
    int k;

    for (k = 0; k < 3; k++) {
        float scaled = floorf(place[k] / size);

        /* A place far outside the world goes to the edge cell. The test below still decides, so this only costs speed. */
        if (!(scaled > -1.0e9f))
            scaled = -1.0e9f;
        if (!(scaled < 1.0e9f))
            scaled = 1.0e9f;
        cell[k] = (int)scaled;
    }
}

static uint32_t slot_of(int x, int y, int z)
{
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;

    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h & (TABLE_SIZE - 1);
}

int tri_adjacency_find(int num_tris, const int *tris, const float *positions, float tolerance, int *neighbors,
                       const TriAdjacencyOps *ops, void *context)
{
    const float size = tolerance * 2.0f;
    int i, a, c;

    if (num_tris < 0 || num_tris > TRI_ADJACENCY_MAX_TRIS || tolerance <= 0.0f)
        return -1;
    for (c = 0; c < num_tris * 3; c++)
        if (tris[c] < 0)
            return -1;
    memset(head, 0, sizeof head);
    for (i = 0; i < num_tris; i++) {
        if (ops->solid != NULL && !ops->solid(context, i))
            continue;
        for (c = 0; c < 3; c++) {
            int cell[3], corner = i * 3 + c;
            uint32_t slot;

            cell_of(positions + (size_t)tris[corner] * 3, size, cell);
            slot = slot_of(cell[0], cell[1], cell[2]);
            chain[corner] = head[slot];
            head[slot] = corner + 1;
        }
    }
    for (i = 0; i < num_tris; i++) {
        if (ops->solid != NULL && !ops->solid(context, i))
            continue;
        for (a = 0; a < 3; a++) {
            const int va = tris[i * 3 + a], vb = tris[i * 3 + (a + 1) % 3];
            int cell[3], dx, dy, dz, best = -1, b;

            if (neighbors[i * 3 + a] != -1)
                continue;
            /* The edge a -> b of triangle i matches an edge b' -> a' of triangle j when corner b' of j is the same as vb and corner a' is the
             * same as va. So the corners of j to look at are those near vb. */
            cell_of(positions + (size_t)vb * 3, size, cell);
            for (dx = -1; dx <= 1; dx++)
                for (dy = -1; dy <= 1; dy++)
                    for (dz = -1; dz <= 1; dz++) {
                        int at = head[slot_of(cell[0] + dx, cell[1] + dy, cell[2] + dz)];

                        while (at != 0) {
                            int corner = at - 1, j = corner / 3, edge = corner % 3;

                            at = chain[corner];
                            if (j <= i || (best != -1 && j >= best) || neighbors[corner] != -1)
                                continue;
                            if (ops->same(context, vb, tris[corner]) && ops->same(context, va, tris[j * 3 + (edge + 1) % 3]))
                                best = j;
                        }
                    }
            if (best == -1)
                continue;
            /* The old loops did not stop at the first edge of the triangle: every free edge of it that matches is joined, one after the
             * other. This keeps that. */
            for (b = 0; b < 3; b++) {
                if (neighbors[best * 3 + b] == -1 && ops->same(context, va, tris[best * 3 + (b + 1) % 3]) &&
                    ops->same(context, vb, tris[best * 3 + b])) {
                    neighbors[i * 3 + a] = best;
                    neighbors[best * 3 + b] = i;
                    if (ops->paired != NULL)
                        ops->paired(context, i, a, best, b);
                    if (ops->first_only)
                        break;
                }
            }
        }
    }
    return 0;
}
