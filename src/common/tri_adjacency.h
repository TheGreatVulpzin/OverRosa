/* The triangle across each edge of a mesh, found in time linear in the number of triangles.
 *
 * The game compared every triangle with every later triangle (a square number of pairs). Here the corners go into a grid of cells, and
 * an edge looks only at the corners near its end. The answer is the same as the answer of the old loops: for each triangle in order,
 * for each free edge of it in order, the first later triangle with a free edge that is the same edge in the other direction. */
#ifndef SR_TRI_ADJACENCY_H
#define SR_TRI_ADJACENCY_H

#include <stddef.h>

enum { TRI_ADJACENCY_MAX_TRIS = 65536 };

typedef struct TriAdjacencyOps {
    /* 0 when the triangle takes no part: it gets no neighbor and it is nobody's neighbor. */
    int (*solid)(void *context, int tri);
    /* 1 when the vertices a and b are the same vertex. They must be the same only if their places are closer than the tolerance on each axis. */
    int (*same)(void *context, int a, int b);
    /* Called when edge edge_i of triangle tri_i and edge edge_j of triangle tri_j are joined. May be NULL. */
    void (*paired)(void *context, int tri_i, int edge_i, int tri_j, int edge_j);
    /* 1: an edge takes the first match only. 0: when the first match is found, every free edge of that triangle that is the same edge
     * is joined to it (this differs only for a triangle with two edges at the same place). */
    int first_only;
} TriAdjacencyOps;

/* tris: 3 vertex numbers for each triangle. positions: 3 floats for each vertex. neighbors: 3 numbers for each triangle, -1 for an
 * edge with no neighbor; the caller sets them to -1 before. Returns 0, or -1 when the mesh has too many triangles (the caller keeps
 * the old loops for that case) or a vertex number is below 0. */
int tri_adjacency_find(int num_tris, const int *tris, const float *positions, float tolerance, int *neighbors,
                       const TriAdjacencyOps *ops, void *context);

#endif
