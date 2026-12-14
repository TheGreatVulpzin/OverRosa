/* The grid of tri_adjacency.c must give the same neighbors as the loops of the game that it replaces. The reference loops are copied here
 * from interior_model.c (find_neighbors_slow) and models.c (find_tri_neighbors_slow). */
#include "tri_adjacency.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_TRIS 30000
#define MAX_VERTS (MAX_TRIS * 3)
#define TOLERANCE 1.0e-4f

static int failures, checks;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL: %s\n", name);
    }
}

static unsigned rng_state = 12345u;

static unsigned rng(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state >> 8;
}

static float frand(void)
{
    return (float)(rng() & 0xffff) / 65536.0f;
}

typedef struct Mesh {
    int num_tris;
    int tris[MAX_TRIS * 3];
    float pos[MAX_VERTS * 3];
    int tag[MAX_VERTS];
    int solid[MAX_TRIS];
    float plane[MAX_TRIS];
    float edge_normal[MAX_TRIS * 3];
} Mesh;

static Mesh mesh;

static int same_op(void *context, int a, int b)
{
    const Mesh *m = context;
    int k;

    for (k = 0; k < 3; k++)
        if (!(fabsf(m->pos[a * 3 + k] - m->pos[b * 3 + k]) < TOLERANCE))
            return 0;
    return m->tag[a] == m->tag[b];
}

static int solid_op(void *context, int tri)
{
    return ((const Mesh *)context)->solid[tri];
}

static void paired_op(void *context, int i, int a, int j, int b)
{
    Mesh *m = context;

    m->edge_normal[i * 3 + a] = m->plane[j];
    m->edge_normal[j * 3 + b] = m->plane[i];
}

/* The loops of find_neighbors_slow: a free edge joins every free matching edge of the first later triangle that has one. */
static void reference_interior(Mesh *m, int *neighbors)
{
    int i, j, a, b;

    for (i = 0; i < m->num_tris; i++) {
        const int *ti = m->tris + i * 3;

        if (!m->solid[i])
            continue;
        for (j = i + 1; j < m->num_tris; j++) {
            const int *tj = m->tris + j * 3;

            if (!m->solid[j])
                continue;
            for (a = 0; a < 3; a++) {
                if (neighbors[i * 3 + a] != -1)
                    continue;
                for (b = 0; b < 3; b++)
                    if (neighbors[j * 3 + b] == -1 && same_op(m, ti[a], tj[(b + 1) % 3]) && same_op(m, ti[(a + 1) % 3], tj[b])) {
                        neighbors[i * 3 + a] = j;
                        m->edge_normal[i * 3 + a] = m->plane[j];
                        neighbors[j * 3 + b] = i;
                        m->edge_normal[j * 3 + b] = m->plane[i];
                    }
            }
        }
    }
}

/* The loops of find_tri_neighbors_slow: an edge takes the first match only. */
static void reference_model(Mesh *m, int *neighbors)
{
    int a, b, e, f;

    for (a = 0; a < m->num_tris; a++)
        for (b = a + 1; b < m->num_tris; b++)
            for (e = 0; e < 3; e++)
                for (f = 0; f < 3; f++) {
                    int *side_a = &neighbors[a * 3 + e], *side_b = &neighbors[b * 3 + f];

                    if (*side_a == -1 && *side_b == -1 && same_op(m, m->tris[a * 3 + e], m->tris[b * 3 + (f + 1) % 3]) &&
                        same_op(m, m->tris[a * 3 + (e + 1) % 3], m->tris[b * 3 + f])) {
                        *side_a = b;
                        *side_b = a;
                    }
                }
}

/* A grid of side x side cells, two triangles each, with one vertex for every corner of every triangle. A corner is moved by less than
 * the tolerance (it stays the same vertex) or, now and then, by more (it does not). A few triangles are degenerate or are copies of
 * another triangle, to give edges that match more than once. */
static void make_mesh(Mesh *m, int side, float spread, int degenerate)
{
    int x, y, t = 0, v = 0, k;

    memset(m, 0, sizeof *m);
    for (y = 0; y < side; y++)
        for (x = 0; x < side; x++) {
            float p[4][3] = {{(float)x, 0.0f, (float)y}, {(float)x + 1.0f, 0.0f, (float)y},
                             {(float)x + 1.0f, 0.0f, (float)y + 1.0f}, {(float)x, 0.0f, (float)y + 1.0f}};
            static const int split_a[2][3] = {{0, 1, 2}, {0, 2, 3}};
            static const int split_b[2][3] = {{0, 1, 3}, {1, 2, 3}};
            const int (*split)[3] = (rng() & 1) ? split_a : split_b;
            int half;

            for (half = 0; half < 2 && t < MAX_TRIS; half++, t++)
                for (k = 0; k < 3; k++) {
                    int corner = split[half][k], axis;

                    for (axis = 0; axis < 3; axis++) {
                        float jitter = (frand() - 0.5f) * 2.0f * spread;

                        m->pos[v * 3 + axis] = p[corner][axis] + jitter;
                    }
                    m->tag[v] = (rng() % 7 == 0) ? 1 : 0;
                    m->tris[t * 3 + k] = v++;
                }
        }
    m->num_tris = t;
    for (t = 0; t < m->num_tris; t++) {
        m->solid[t] = (rng() % 9 != 0);
        m->plane[t] = (float)t + 0.5f;
    }
    for (t = 0; degenerate && t < m->num_tris / 40; t++) {
        int from = (int)(rng() % (unsigned)m->num_tris), to = (int)(rng() % (unsigned)m->num_tris);

        if (rng() & 1) {
            /* a copy of another triangle, in the same order or in the other order */
            memcpy(m->pos + (size_t)m->tris[to * 3] * 3, m->pos + (size_t)m->tris[from * 3 + 1] * 3, 3 * sizeof(float));
            memcpy(m->pos + (size_t)m->tris[to * 3 + 1] * 3, m->pos + (size_t)m->tris[from * 3] * 3, 3 * sizeof(float));
            memcpy(m->pos + (size_t)m->tris[to * 3 + 2] * 3, m->pos + (size_t)m->tris[from * 3 + 2] * 3, 3 * sizeof(float));
        } else {
            /* two corners at one place */
            memcpy(m->pos + (size_t)m->tris[to * 3 + 1] * 3, m->pos + (size_t)m->tris[to * 3] * 3, 3 * sizeof(float));
        }
    }
}

static int equal_arrays(const int *a, const int *b, int count)
{
    return memcmp(a, b, (size_t)count * sizeof(int)) == 0;
}

static int neighbors_a[MAX_TRIS * 3], neighbors_b[MAX_TRIS * 3];
static float edge_a[MAX_TRIS * 3];

static void compare(const char *name, int side, float spread, int degenerate)
{
    TriAdjacencyOps interior_ops = {solid_op, same_op, paired_op, 0};
    TriAdjacencyOps model_ops = {NULL, same_op, NULL, 1};
    char text[160];
    int i, joined = 0, result;

    make_mesh(&mesh, side, spread, degenerate);
    /* the interior case, with the edge normals */
    memset(mesh.edge_normal, 0, sizeof mesh.edge_normal);
    for (i = 0; i < mesh.num_tris * 3; i++)
        neighbors_a[i] = neighbors_b[i] = -1;
    reference_interior(&mesh, neighbors_a);
    memcpy(edge_a, mesh.edge_normal, sizeof edge_a);
    memset(mesh.edge_normal, 0, sizeof mesh.edge_normal);
    result = tri_adjacency_find(mesh.num_tris, mesh.tris, mesh.pos, TOLERANCE, neighbors_b, &interior_ops, &mesh);
    snprintf(text, sizeof text, "%s: the grid accepts %d triangles", name, mesh.num_tris);
    check(text, result == 0);
    snprintf(text, sizeof text, "%s: the same neighbors (interior)", name);
    check(text, equal_arrays(neighbors_a, neighbors_b, mesh.num_tris * 3));
    snprintf(text, sizeof text, "%s: the same edge normals (interior)", name);
    check(text, memcmp(edge_a, mesh.edge_normal, (size_t)mesh.num_tris * 3 * sizeof(float)) == 0);
    for (i = 0; i < mesh.num_tris * 3; i++)
        joined += neighbors_b[i] != -1;
    snprintf(text, sizeof text, "%s: the test joins edges (%d of %d)", name, joined, mesh.num_tris * 3);
    check(text, joined > 0 || spread > 0.00005f);
    /* the model case: every triangle takes part and an edge takes the first match only */
    for (i = 0; i < mesh.num_tris * 3; i++)
        neighbors_a[i] = neighbors_b[i] = -1;
    reference_model(&mesh, neighbors_a);
    result = tri_adjacency_find(mesh.num_tris, mesh.tris, mesh.pos, TOLERANCE, neighbors_b, &model_ops, &mesh);
    snprintf(text, sizeof text, "%s: the same neighbors (model)", name);
    check(text, result == 0 && equal_arrays(neighbors_a, neighbors_b, mesh.num_tris * 3));
}


/* The time of the two methods on a mesh of about "side" * "side" * 2 triangles. It prints the times and does not check them. */
static void time_both(int side)
{
    TriAdjacencyOps ops = {solid_op, same_op, paired_op, 0};
    clock_t start;
    double slow, fast;
    int i;

    make_mesh(&mesh, side, 2.0e-5f, 0);
    for (i = 0; i < mesh.num_tris * 3; i++)
        neighbors_a[i] = neighbors_b[i] = -1;
    start = clock();
    reference_interior(&mesh, neighbors_a);
    slow = (double)(clock() - start) / CLOCKS_PER_SEC;
    start = clock();
    tri_adjacency_find(mesh.num_tris, mesh.tris, mesh.pos, TOLERANCE, neighbors_b, &ops, &mesh);
    fast = (double)(clock() - start) / CLOCKS_PER_SEC;
    printf("%d triangles: loops %.3f s, grid %.4f s\n", mesh.num_tris, slow, fast);
    check("the timed meshes give the same neighbors", equal_arrays(neighbors_a, neighbors_b, mesh.num_tris * 3));
}

int main(void)
{
    int run;

    compare("small clean grid", 8, 0.0f, 0);
    compare("grid with jitter below the tolerance", 20, 3.0e-5f, 0);
    compare("grid with jitter near the tolerance", 20, 9.0e-5f, 0);
    compare("grid with jitter above the tolerance", 20, 2.0e-4f, 0);
    compare("grid with degenerate and copied triangles", 20, 2.0e-5f, 1);
    for (run = 0; run < 12; run++) {
        char name[48];

        snprintf(name, sizeof name, "random run %d", run);
        compare(name, 10 + run * 3, (float)(run % 4) * 4.0e-5f, run & 1);
    }
    {
        /* too many triangles: the grid refuses and changes nothing */
        static int tris[(TRI_ADJACENCY_MAX_TRIS + 1) * 3], neighbors[(TRI_ADJACENCY_MAX_TRIS + 1) * 3];
        static float pos[3];
        TriAdjacencyOps ops = {NULL, same_op, NULL, 0};
        int i;

        for (i = 0; i < (TRI_ADJACENCY_MAX_TRIS + 1) * 3; i++)
            neighbors[i] = -1;
        check("too many triangles are refused", tri_adjacency_find(TRI_ADJACENCY_MAX_TRIS + 1, tris, pos, TOLERANCE, neighbors, &ops, &mesh) == -1);
        tris[0] = -1;
        check("a vertex number below 0 is refused", tri_adjacency_find(1, tris, pos, TOLERANCE, neighbors, &ops, &mesh) == -1);
        check("nothing is joined by a refused call", neighbors[0] == -1 && neighbors[1] == -1);
    }
    time_both(64);
    time_both(105);
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
