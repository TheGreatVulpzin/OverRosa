/* The glass that a blast breaks. See blast_glass.h. */
#include "blast_glass.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "area.h"
#include "collide.h"
#include "events.h"
#include "intersect.h"
#include "sr_area_lock.h"
#include "sr_runtime.h"
#include "sr_server.h"
#include "vectors.h"

#define PANES_MAX 32768 /* the city of the game has 16094 */
#define SECTOR_BLOCKS 8
#define SECTOR_CELLS 512
#define MODEL_CELLS 128 /* an interior model has two layers of a sector */
#define HIDE_SHIFT 16
#define HIDEABLE_MAX 10
#define EVENT_RING_SIZE 0x10000

/* The events of a tick. A client that is more than 23 events behind gets no humans and no objects (packobjectpacket), so the glass stops well before
 * that. A client with a very slow line must not hold the glass of all the others, so a tick always breaks some. */
#define EVENTS_BEHIND_MAX 14
#define EVENTS_TICK_MAX 8
#define EVENTS_TICK_LOCAL 64 /* with no client on the network */
#define EVENTS_TICK_MIN 2
#define CHECKS_TICK_MAX 256 /* a pane behind a wall makes no event, but the line to it takes time */

#define WALL_GAP 0.125f       /* the line to a pane ends this far before it, so the pane is not its own wall */
#define BUILDING_IMPULSE 8.0f /* the client moves the middle of a pane with 1/64 of it in each tick */
#define VEHICLE_IMPULSE 40.0f /* a shard that is not next to the hit gets 1/512 of it */
#define HIT_GAP 0.3f          /* the hit on a vehicle is this far in front of the pane, so all its shards get the same part */

typedef struct Pane {
    float due;      /* the tick when the blast comes to it. Also the order */
    int group;      /* the panes of one interior model. They break one after the other, because each break makes the draw build the model again */
    vec3 center;    /* of the blast */
    float range;
    int object;     /* a vehicle, or -1 */
    int area, x, y, z;
    int face;
} Pane;

static Pane panes[PANES_MAX];
static int pane_count, pane_first; /* the panes before pane_first are done */
static float now;

void blast_glass_clear(void)
{
    pane_count = pane_first = 0;
}

int blast_glass_waiting(void)
{
    return pane_count - pane_first;
}

static int compare_panes(const void *left, const void *right)
{
    const float a = ((const Pane *)left)->due, b = ((const Pane *)right)->due;

    if (a != b)
        return a < b ? -1 : 1;
    return ((const Pane *)left)->group - ((const Pane *)right)->group;
}

static void add_pane(const Pane *pane, float distance, float speed)
{
    if (distance > pane->range || pane_count == PANES_MAX)
        return;
    panes[pane_count] = *pane;
    /* A blast that is everywhere at once still breaks the near glass first. */
    panes[pane_count++].due = now + (speed > 0.0f ? distance / speed : distance / 4096.0f);
}

/* ---- the buildings ---- */

/* The place in the world of a place in blocks. */
static vec3 block_place(const Area *a, float x, float y, float z)
{
    vec3 place = {x * a->block_size, y * a->block_size, z * a->block_size};

    projectvector(&place, &place, a->axes);
    addvectors(&place, &place, &a->origin);
    return place;
}

/* The middle of a pane. Return 0 when the block has no such pane, or when it is broken. */
static int building_pane(const Pane *pane, uint32_t word, vec3 *middle)
{
    const Area *a = &g_areas[pane->area];
    const AreaBlock *type = &sr_data_area_block[word & 0xffff];
    const vec3 *corners = (const vec3 *)(uintptr_t)type->verts;
    const int(*faces)[4] = (const int(*)[4])(uintptr_t)type->faces;
    vec3 sum = {0};
    int k;

    if (BLOCK_KIND(word) != BLOCK_SPEC || pane->face >= type->num_hideable || pane->face >= type->num_faces || pane->face >= HIDEABLE_MAX ||
        (word >> HIDE_SHIFT & 1u << pane->face) != 0)
        return 0;
    for (k = 0; k < 4; k++)
        addvectors(&sum, &sum, &corners[faces[pane->face][k]]);
    *middle = block_place(a, (float)pane->x + sum.x * 0.25f, (float)pane->y + sum.y * 0.25f, (float)pane->z + sum.z * 0.25f);
    return 1;
}

/* Give the panes of one group the time of the nearest one. */
static void join_group(int first)
{
    int i;

    for (i = first + 1; i < pane_count; i++)
        if (panes[i].due < panes[first].due)
            panes[first].due = panes[i].due;
    for (i = first + 1; i < pane_count; i++)
        panes[i].due = panes[first].due;
}

static void find_sector_panes(const BlockSector *sector, Pane *pane, float speed)
{
    int cell, first = pane_count;

    for (cell = 0; cell < SECTOR_CELLS; cell++) {
        const uint32_t word = sector->interior[cell];
        vec3 middle;

        if (cell % MODEL_CELLS == 0) {
            join_group(first);
            first = pane_count;
            pane->group++;
        }
        if (BLOCK_KIND(word) != BLOCK_SPEC)
            continue;
        pane->x = sector->pos[0] * SECTOR_BLOCKS + (cell & 7);
        pane->y = sector->pos[1] * SECTOR_BLOCKS + (cell >> 6);
        pane->z = sector->pos[2] * SECTOR_BLOCKS + (cell >> 3 & 7);
        /* The two sides of a pane are two faces, and they break together. */
        for (pane->face = 0; pane->face < sr_data_area_block[word & 0xffff].num_hideable; pane->face += 2)
            if (building_pane(pane, word, &middle))
                add_pane(pane, vectordistance(&pane->center, &middle), speed);
    }
    join_group(first);
}

static void find_building_panes(Pane *pane, float speed)
{
    int i;

    pane->object = -1;
    for (i = 0; i < (int)(sizeof sr_data_area_sector.records / sizeof sr_data_area_sector.records[0]); i++) {
        const BlockSector *sector = &g_sectors[i];
        const Area *a;
        vec3 middle;

        if (sector->used == 0 || sector->area >= NUM_AREAS || !g_areas[sector->area].active)
            continue;
        a = &g_areas[sector->area];
        middle = block_place(a, ((float)sector->pos[0] + 0.5f) * SECTOR_BLOCKS, ((float)sector->pos[1] + 0.5f) * SECTOR_BLOCKS,
                             ((float)sector->pos[2] + 0.5f) * SECTOR_BLOCKS);
        /* 0.87 is half of the diagonal of a cube of side 1. */
        if (vectordistance(&pane->center, &middle) > pane->range + 0.87f * SECTOR_BLOCKS * a->block_size)
            continue;
        pane->area = sector->area;
        find_sector_panes(sector, pane, speed);
    }
}

/* ---- the vehicles ---- */

/* The middle of a window of a vehicle, or 0 when it has no such window or when it is broken. */
static int vehicle_pane(const Pane *pane, vec3 *middle)
{
    const Object *o = &sr_objects[pane->object];
    const ObjectFace *face = &o->faces[pane->face];
    vec3 sum = {0};
    int k;

    if (o->active == 0 || pane->face >= o->num_faces || face->is_window != 1 || face->health < 1 || face->corners < 3 || face->corners > 4)
        return 0;
    for (k = 0; k < face->corners; k++)
        addvectors(&sum, &sum, &o->verts[face->verts[k]].pos);
    scalevector(middle, &sum, 1.0f / (float)face->corners);
    return 1;
}

static void find_vehicle_panes(Pane *pane, float speed)
{
    vec3 middle;

    for (pane->object = 0; pane->object < SR_OBJECT_CAPACITY; pane->object++) {
        const Object *o = &sr_objects[pane->object];

        if (o->active == 0)
            continue;
        for (pane->face = 0; pane->face < o->num_faces; pane->face++)
            if (vehicle_pane(pane, &middle))
                add_pane(pane, vectordistance(&pane->center, &middle), speed);
    }
}

void blast_glass_start(const vec3 *center, float range, float speed)
{
    Pane pane = {0};

    if (!sr_server || range <= 0.0f)
        return;
    /* The done panes give their room back. */
    pane_count -= pane_first;
    memmove(panes, panes + pane_first, (size_t)pane_count * sizeof panes[0]);
    pane_first = 0;
    pane.center = *center;
    pane.range = range;
    /* The vehicles come first: they are few, and a full list must not leave them out. */
    find_vehicle_panes(&pane, speed);
    find_building_panes(&pane, speed);
    qsort(panes, (size_t)pane_count, sizeof panes[0], compare_panes);
}

/* ---- the break ---- */

/* The events that the glass can make in this tick. */
static int event_room(void)
{
    int i, room = sr_data_numofconnections > 0 ? EVENTS_TICK_MAX : EVENTS_TICK_LOCAL;

    for (i = 0; i < sr_data_numofconnections; i++) {
        const int behind = ((int)sr_numofevents - sr_data_connection[i].event_ack) & (EVENT_RING_SIZE - 1);

        if (EVENTS_BEHIND_MAX - behind < room)
            room = EVENTS_BEHIND_MAX - behind;
    }
    return room < EVENTS_TICK_MIN ? EVENTS_TICK_MIN : room;
}

/* Say if the blast is strong enough at a pane. A wall takes half of the way. */
static int blast_reaches(const Pane *pane, const vec3 *middle, vec3 *away)
{
    const float distance = vectordistance(&pane->center, middle);
    vec3 from = pane->center, end;

    subtractvectors(away, middle, &pane->center);
    if (distance < WALL_GAP)
        return 1;
    scalevector(away, away, 1.0f / distance);
    if (distance <= pane->range * 0.5f)
        return 1;
    scaleaddvectors(&end, middle, away, -WALL_GAP);
    return !lineintersectlevel(&from.x, &end.x, 1);
}

/* Break one pane. Return 1 when it made an event. */
static int break_pane(const Pane *pane)
{
    vec3 middle, away, hit, impulse;

    if (pane->object >= 0) {
        if (!vehicle_pane(pane, &middle) || !blast_reaches(pane, &middle, &away))
            return 0;
        scaleaddvectors(&hit, &middle, &away, -HIT_GAP);
        scalevector(&impulse, &away, VEHICLE_IMPULSE);
        createevent_updateobject(pane->object, 0, pane->face, &hit, &impulse);
        sr_objects[pane->object].faces[pane->face].health = 0;
        return 1;
    }
    {
        const uint32_t word = area_interior_getblock((uint32_t)pane->area, pane->x, pane->y, pane->z);

        if (!building_pane(pane, word, &middle) || !blast_reaches(pane, &middle, &away))
            return 0;
        scalevector(&impulse, &away, BUILDING_IMPULSE);
        return area_breakblock((uint32_t)pane->area, pane->x, pane->y, pane->z, word, pane->face, &middle, &impulse);
    }
}

void blast_glass_tick(void)
{
    int room, checks = CHECKS_TICK_MAX;

    now += 1.0f;
    if (pane_first == pane_count) {
        /* A float counts single ticks only up to 16 million, so the count starts again when nothing waits. */
        now = 0.0f;
        return;
    }
    /* Take the lock one time, and not one time for each pane: the draw can hold it for long. */
    if (sr_area_lock_hook != 0)
        sr_area_lock_hook(1);
    room = event_room();
    while (room > 0 && checks-- > 0 && pane_first < pane_count && panes[pane_first].due <= now)
        room -= break_pane(&panes[pane_first++]);
    if (sr_area_lock_hook != 0)
        sr_area_lock_hook(0);
}
