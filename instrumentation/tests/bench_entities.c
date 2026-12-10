/* The cost of the wide tables of items and objects: the time and the size of the state packet that the server builds for one
 * connection, with the tables of the original game and with the tables of the native build. It prints numbers and checks
 * nothing, so it is not in CI (docs/world-limits.md). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "humans.h"
#include "items.h"
#include "objects.h"
#include "player.h"
#include "sr_os.h"
#include "../../src/net/packet.h"
#include "../../src/net/server.h"

void x87_init(void);
extern uintptr_t sr_base;
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

enum { RUNS = 400 };

static double now_us(void)
{
    LARGE_INTEGER f, c;

    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1e6 / (double)f.QuadPart;
}

static void clear_world(void)
{
    int i;

    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        sr_items[i].active = 0;
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        sr_objects[i].active = 0;
}

/* Fill the tables up to the given counts. The items sit in a block around the origin, the objects in a larger one. */
static void fill_world(int items, int objects)
{
    vec3 rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    int i;

    clear_world();
    sr_item_limit = items + 1;
    sr_object_limit = objects;
    for (i = 0; i < items; i++) {
        vec3 pos = {(float)(i % 40) * 0.5f, 10.0f, (float)((i / 40) % 40) * 0.5f};

        createitem(0, &pos, NULL, rot);
    }
    for (i = 0; i < objects; i++) {
        vec3 pos = {(float)(i % 50) * 6.0f, 10.0f, (float)((i / 50) % 50) * 6.0f};

        createobject(0, &pos, NULL, rot, 0);
    }
}

static int compare_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;

    return x < y ? -1 : x > y;
}

static void measure(const char *label, int wide, int items, int objects)
{
    Connection *c = &sr_connections[0];
    BsdSocket *bs = &sr_bsdsocket;
    static double times[RUNS];
    double t0, total = 0.0, worst = 0.0;
    int run, bytes = 0, max_bytes = 0;

    fill_world(items, objects);
    sr_wide_items = wide;
    memset(c, 0, sizeof *c);
    c->player_id = -1;
    c->event_ack = (int)sr_numofevents;
    for (run = 0; run < RUNS; run++) {
        double t;

        bs->send_size = 0;
        bs->send_bit = 0;
        t0 = now_us();
        packobjectpacket(0, -1);
        t = now_us() - t0;
        total += t;
        times[run] = t;
        if (t > worst)
            worst = t;
        bytes = bs->send_size;
        if (bytes > max_bytes)
            max_bytes = bytes;
    }
    qsort(times, RUNS, sizeof times[0], compare_double);
    printf("%-34s items %4d objects %4d: pack median %7.1f us, avg %7.1f us, worst %7.1f us, packet %5d bytes (max %5d)\n",
           label, items, objects, times[RUNS / 2], total / RUNS, worst, bytes, max_bytes);
}

int main(void)
{
    if (!sv_record_memory_init())
        return 1;
    x87_init();
    setupbody();
    sr_server = 1;
    os_srand(1);
    sr_numofconnections = 1;

    measure("original tables, few", 0, 100, 40);
    measure("original tables, full", 0, SR_ITEM_NARROW - 1, SR_OBJECT_NARROW);
    measure("wide peer, same load", 1, SR_ITEM_NARROW - 1, SR_OBJECT_NARROW);
    measure("wide peer, full", 1, SR_ITEM_CAPACITY - 1, SR_OBJECT_CAPACITY);
    return 0;
}
