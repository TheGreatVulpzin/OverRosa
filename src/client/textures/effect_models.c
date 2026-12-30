/* The simple models of the effects of the game. They have few flat faces, as the other things of the game do. */
#include "textures/effect_models.h"

#include <math.h>

#include "client.h"
#include "sr_runtime.h"
#include "textures/models.h"
#include "vectors.h"

#define g_temp cl_data_modeltemp

#define SHADE_FLAT (-2)
#define RADIUS 0.5f
#define TURN 6.2831853f
#define RING_SIDES 20
#define RING_CORNERS 4
#define RING_WIDTH 0.05f
#define RING_HEIGHT 0.025f
#define SPLAT_POINTS 18

static void clear(void)
{
    g_temp.num_verts = g_temp.num_tris = g_temp.num_quads = g_temp.num_lines = 0;
}

static int add_vertex(float x, float y, float z)
{
    g_temp.verts[g_temp.num_verts] = (vec3){x, y, z};
    return g_temp.num_verts++;
}

/* Add a flat triangle whose front looks away from "inside". */
static void add_triangle(int a, int b, int c, const vec3 *inside)
{
    vec3 normal, out;

    generatetrinormal(&normal, &g_temp.verts[a], &g_temp.verts[b], &g_temp.verts[c]);
    subtractvectors(&out, &g_temp.verts[a], inside);
    if (dotproduct(&normal, &out) < 0.0f)
        modeltemp_addtri(a, c, b, SHADE_FLAT);
    else
        modeltemp_addtri(a, b, c, SHADE_FLAT);
    /* The corner of a plain texture is white and does not shine. */
    model_settritexcoord(g_temp.num_tris - 1, 0.0f, 0.0f);
}

/* A ball with 20 faces. */
static void create_ball(int model)
{
    static const int faces[20][3] = {
        {0, 1, 2}, {0, 2, 3}, {0, 3, 4}, {0, 4, 5}, {0, 5, 1}, {1, 6, 2}, {2, 7, 3}, {3, 8, 4}, {4, 9, 5}, {5, 10, 1},
        {6, 7, 2}, {7, 8, 3}, {8, 9, 4}, {9, 10, 5}, {10, 6, 1}, {11, 7, 6}, {11, 8, 7}, {11, 9, 8}, {11, 10, 9}, {11, 6, 10},
    };
    static const vec3 middle = {0.0f, 0.0f, 0.0f};
    const float height = RADIUS / sqrtf(5.0f), wide = 2.0f * height;
    int i;

    clear();
    add_vertex(0.0f, RADIUS, 0.0f);
    for (i = 0; i < 10; i++) {
        const float angle = TURN * ((float)(i % 5) + (i < 5 ? 0.0f : 0.5f)) / 5.0f;

        add_vertex(cosf(angle) * wide, i < 5 ? height : -height, sinf(angle) * wide);
    }
    add_vertex(0.0f, -RADIUS, 0.0f);
    for (i = 0; i < 20; i++)
        add_triangle(faces[i][0], faces[i][1], faces[i][2], &middle);
    setupmodel(model, 0);
}

/* A ring that lies flat. A cut through it is a rhombus. */
static void create_ring(int model)
{
    static const float cut[RING_CORNERS][2] = {{1.0f, 0.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f}, {0.0f, -1.0f}};
    const float way = RADIUS - RING_WIDTH;
    int i, k;

    clear();
    for (i = 0; i < RING_SIDES; i++) {
        const float angle = TURN * (float)i / RING_SIDES;

        for (k = 0; k < RING_CORNERS; k++) {
            const float out = way + cut[k][0] * RING_WIDTH;

            add_vertex(cosf(angle) * out, cut[k][1] * RING_HEIGHT, sinf(angle) * out);
        }
    }
    for (i = 0; i < RING_SIDES; i++) {
        const float angle = TURN * ((float)i + 0.5f) / RING_SIDES;
        const vec3 inside = {cosf(angle) * way, 0.0f, sinf(angle) * way};

        for (k = 0; k < RING_CORNERS; k++) {
            const int here = i * RING_CORNERS, next = (i + 1) % RING_SIDES * RING_CORNERS, up = (k + 1) % RING_CORNERS;

            add_triangle(here + k, next + k, next + up, &inside);
            add_triangle(here + k, next + up, here + up, &inside);
        }
    }
    setupmodel(model, 0);
}

/* A flat stain with long and short points. */
static void create_splat(int model)
{
    static const float reach[SPLAT_POINTS] = {1.0f,  0.55f, 0.8f, 0.6f, 0.95f, 0.5f, 0.7f, 0.52f, 0.9f,
                                              0.58f, 0.75f, 0.5f, 1.0f, 0.62f, 0.7f, 0.5f, 0.88f, 0.55f};
    static const vec3 below = {0.0f, -1.0f, 0.0f};
    int i;

    clear();
    add_vertex(0.0f, 0.0f, 0.0f);
    for (i = 0; i < SPLAT_POINTS; i++) {
        const float angle = TURN * (float)i / SPLAT_POINTS;

        add_vertex(cosf(angle) * reach[i] * RADIUS, 0.0f, sinf(angle) * reach[i] * RADIUS);
    }
    for (i = 0; i < SPLAT_POINTS; i++)
        add_triangle(0, 1 + i, 1 + (i + 1) % SPLAT_POINTS, &below);
    setupmodel(model, 0);
}

void create_effect_models(void)
{
    create_ball(sr_data_modellist.sprite[SPRITE_MODEL_BALL]);
    create_ring(sr_data_modellist.sprite[SPRITE_MODEL_RING]);
    create_splat(sr_data_modellist.sprite[SPRITE_MODEL_SPLAT]);
}
