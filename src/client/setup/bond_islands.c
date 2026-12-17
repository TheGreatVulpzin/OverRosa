/* Islands of bonds, for a solver on more than one thread (slice S13).
 *
 * Each pass of the solver reads velocities and only adds to the changes of the bodies that a bond holds (see bond_units in bonds.c). Two bonds that
 * share no body can run at the same time. If every body is touched by bonds of one thread only, and each thread keeps the bond order, every sum gets
 * its terms in the same order as in the normal loop, so the bits are the same.
 *
 * Each tick this file joins the bonds that share a unit (union find), and shares the islands among CHUNKS chunks by the estimated cost (the largest
 * island first, always into the lightest chunk). The chunk of a bond does not depend on the number of cores. With SR_ISLAND_LOG=path it writes one
 * line for each tick: the number of bonds, the number of islands, the total cost, the cost of the largest island, and the cost of each chunk. That
 * tells how much a split could gain, before any thread exists.
 *
 * With SR_SOLVER_THREADS=n the passes of a tick run on n worker threads and the thread of the tick. The chunks of a pass are taken one by one, in any
 * order, by whichever thread is free, and the thread of the tick waits until all are done. A worker spins for a short time after a pass, because the
 * next pass comes in a few tens of microseconds, and then sleeps on an event. A tick with little work (the total cost under SR_SOLVER_MIN_US for
 * each pass) stays on one thread, where a pass is shorter than a wake up.
 * With SR_SOLVER_REVERSE=1 the chunks run on one thread, from the last to the first. The hash must not change: that proves that no two chunks hold
 * the same body.
 */
#include "setup/bond_islands.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>
#include <float.h>
#include <intrin.h>

#include "bonds.h"
#include "client.h"
#include "sr_runtime.h"

#define MAX_CHUNKS 64
#define KEYS (4u * 65536u)
#define MAX_BONDS 16384

/* The cost of one call of each bond type in nanoseconds, from the profile of the stress scene (docs/modular.md, S13). A type that was not seen in
 * the profile gets a middle value. It decides only how the islands are shared, never the result. */
static const int type_cost[17] = {64, 500, 300, 4200, 20000, 200, 300, 300, 127, 82, 1200, 1400, 300, 500, 1000, 470, 200};

static uint32_t parent[KEYS];
static uint32_t stamp[KEYS];
static uint32_t generation;

static uint32_t find(uint32_t k)
{
    while (parent[k] != k) {
        parent[k] = parent[parent[k]];
        k = parent[k];
    }
    return k;
}

static void touch(uint32_t k)
{
    if (stamp[k] != generation) {
        stamp[k] = generation;
        parent[k] = k;
    }
}

static void join(uint32_t a, uint32_t b)
{
    a = find(a);
    b = find(b);
    if (a == b)
        return;
    /* The lower key becomes the root, so the result does not depend on the order of the calls. */
    if (a < b)
        parent[b] = a;
    else
        parent[a] = b;
}

static uint8_t chunk_of[MAX_BONDS];
static uint32_t root_of[MAX_BONDS];
static int cost_of[MAX_BONDS];

typedef struct {
    uint32_t root;
    long cost;
} Island;

static Island islands[MAX_BONDS];

static int by_cost(const void *x, const void *y)
{
    const Island *a = x, *b = y;

    if (a->cost != b->cost)
        return a->cost > b->cost ? -1 : 1;
    return a->root < b->root ? -1 : a->root > b->root;
}

static FILE *log_file;

#define MAX_WORKERS 15

static int worker_count;
static int chunk_count = 8; /* how many chunks a pass has: 4 for each thread, at least 8 */
static int reverse_chunks;
static long min_pass_ns = 80000;
static long spin_us = 150;
static HANDLE worker_thread[MAX_WORKERS];
static HANDLE worker_wake[MAX_WORKERS];
static volatile LONG worker_asleep[MAX_WORKERS];
static volatile LONG pass_generation, next_chunk, done_chunks, stopping;
static const uint16_t *pass_list;
static int pass_size;
static unsigned fpu_word;
static int threads_this_tick;
static int chunks_ready; /* chunk_of is valid for this tick */
static LARGE_INTEGER qpc_freq;

static void run_chunk(int chunk)
{
    const uint16_t *list = pass_list;
    const int n = pass_size;
    int k;

    for (k = 0; k < n; k++)
        if (chunk_of[list[k]] == chunk)
            bond_solve(list[k]);
}

/* Takes chunks until none is left. The chunk number is taken first and the list is read after it, so a thread that comes late reads the list of the
 * pass that its chunk belongs to. The caller sets the list, then resets the counters, so a claim of an old pass cannot run a new chunk with an old list. */
static void work_chunks(void)
{
    for (;;) {
        const LONG chunk = InterlockedIncrement(&next_chunk) - 1;

        if (chunk >= chunk_count)
            return;
        run_chunk((int)chunk);
        InterlockedIncrement(&done_chunks);
    }
}

static int64_t now_ticks(void)
{
    LARGE_INTEGER t;

    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

static DWORD WINAPI worker_main(LPVOID arg)
{
    const int id = (int)(INT_PTR)arg;
    unsigned now;
    LONG seen = 0;

    _controlfp_s(&now, fpu_word, _MCW_PC | _MCW_RC | _MCW_EM);
    for (;;) {
        const int64_t limit = now_ticks() + (int64_t)spin_us * qpc_freq.QuadPart / 1000000;

        while (pass_generation == seen) {
            if (stopping)
                return 0;
            if (now_ticks() < limit) {
                _mm_pause();
                continue;
            }
            InterlockedExchange(&worker_asleep[id], 1);
            if (pass_generation != seen) {
                InterlockedExchange(&worker_asleep[id], 0);
                break;
            }
            WaitForSingleObject(worker_wake[id], 20);
            InterlockedExchange(&worker_asleep[id], 0);
            if (stopping)
                return 0;
            break;
        }
        seen = pass_generation;
        work_chunks();
    }
}

static void wake_workers(void)
{
    int i;

    for (i = 0; i < worker_count; i++)
        if (worker_asleep[i])
            SetEvent(worker_wake[i]);
}

/* The workers for "auto": the logical processors that this process may use, minus the threads that already work (the thread of the draw and the thread
 * of the ticks, 2 by default; SR_SOLVER_RESERVE sets it, for a server it is 1). A PC with too few processors gets no worker and runs the solver as
 * before. */
static int auto_workers(void)
{
    DWORD_PTR process = 0, system = 0;
    const char *text = getenv("SR_SOLVER_RESERVE");
    const int reserve = text != NULL && text[0] != 0 ? atoi(text) : 2;
    int usable = 0, n;

    if (GetProcessAffinityMask(GetCurrentProcess(), &process, &system))
        for (; process != 0; process >>= 1)
            usable += (int)(process & 1);
    n = usable - reserve;
    return n < 0 ? 0 : n > MAX_WORKERS ? MAX_WORKERS : n;
}

static void start_workers(void)
{
    int i;

    QueryPerformanceFrequency(&qpc_freq);
    _controlfp_s(&fpu_word, 0, 0);
    for (i = 0; i < worker_count; i++) {
        worker_wake[i] = CreateEventA(NULL, FALSE, FALSE, NULL);
        worker_thread[i] = CreateThread(NULL, 1 << 20, worker_main, (LPVOID)(INT_PTR)i, 0, NULL);
        if (worker_thread[i] == NULL) {
            worker_count = i;
            break;
        }
    }
    fprintf(stderr, "bond_islands: the passes run on %d worker threads and the thread of the tick\n", worker_count);
}

static int pass_hook(int pass, const uint16_t *list, int count)
{
    int c, spins;

    (void)pass;
    if (!chunks_ready)
        return 0;
    if (reverse_chunks) {
        pass_list = list;
        pass_size = count;
        for (c = chunk_count - 1; c >= 0; c--)
            run_chunk(c);
        return 1;
    }
    if (!threads_this_tick)
        return 0;
    pass_list = list;
    pass_size = count;
    InterlockedExchange(&done_chunks, 0);
    InterlockedExchange(&next_chunk, 0);
    InterlockedIncrement(&pass_generation);
    wake_workers();
    work_chunks();
    /* A worker that holds a chunk can lose its core to another thread. Then the thread of the tick gives its core away, so the worker can finish. */
    for (spins = 0; done_chunks < chunk_count; spins++) {
        if (spins < 4000)
            _mm_pause();
        else
            SwitchToThread();
    }
    return 1;
}

static void tick_hook(void)
{
    const int count = sr_numofbonds;
    long chunk_cost[MAX_CHUNKS] = {0}, total = 0;
    int n, i, c, islands_n = 0;

    threads_this_tick = 0;
    chunks_ready = 0;
    if (count > MAX_BONDS)
        return;
    generation++;
    for (i = 0; i < count; i++) {
        unsigned keys[4];

        n = bond_units(i, keys);
        cost_of[i] = sr_bonds[i].type >= 0 && sr_bonds[i].type < 17 ? type_cost[sr_bonds[i].type] : 300;
        root_of[i] = 0xffffffffu;
        if (n == 0)
            continue;
        for (c = 0; c < n; c++)
            touch(keys[c]);
        for (c = 1; c < n; c++)
            join(keys[0], keys[c]);
    }
    /* One island for each root, with its cost. A key of a root is found again with find, so the list is sorted by cost below. */
    for (i = 0; i < count; i++) {
        unsigned keys[4];

        if (bond_units(i, keys) == 0)
            continue;
        root_of[i] = find(keys[0]);
    }
    {
        static uint32_t seen_stamp[KEYS];
        static int seen_index[KEYS];
        static uint32_t seen_generation;

        seen_generation++;
        for (i = 0; i < count; i++) {
            const uint32_t r = root_of[i];

            if (r == 0xffffffffu)
                continue;
            if (seen_stamp[r] != seen_generation) {
                seen_stamp[r] = seen_generation;
                seen_index[r] = islands_n;
                islands[islands_n].root = r;
                islands[islands_n].cost = 0;
                islands_n++;
            }
            islands[seen_index[r]].cost += cost_of[i] * 32L;
        }
        qsort(islands, (size_t)islands_n, sizeof(islands[0]), by_cost);
        /* The largest island first, always into the lightest chunk (the lowest number on a tie). */
        for (i = 0; i < islands_n; i++) {
            int best = 0;

            for (c = 1; c < chunk_count; c++)
                if (chunk_cost[c] < chunk_cost[best])
                    best = c;
            chunk_cost[best] += islands[i].cost;
            seen_index[islands[i].root] = best;
            total += islands[i].cost;
        }
        for (i = 0; i < count; i++)
            chunk_of[i] = root_of[i] == 0xffffffffu ? 0 : (uint8_t)seen_index[root_of[i]];
    }
    chunks_ready = 1;
    threads_this_tick = worker_count > 0 && total / 32 >= min_pass_ns;
    if (threads_this_tick)
        wake_workers();
    if (log_file != NULL) {
        fprintf(log_file, "%d,%d,%ld,%ld", count, islands_n, total, islands_n > 0 ? islands[0].cost : 0L);
        for (c = 0; c < chunk_count; c++)
            fprintf(log_file, ",%ld", chunk_cost[c]);
        fputc('\n', log_file);
    }
}

void bond_islands_install(void)
{
    static int done;
    const char *path;

    if (done)
        return;
    done = 1;
    path = getenv("SR_ISLAND_LOG");
    if (path != NULL && path[0] != 0)
        log_file = fopen(path, "w");
    path = getenv("SR_SOLVER_THREADS");
    if (path != NULL && strcmp(path, "auto") == 0)
        worker_count = auto_workers();
    else if (path != NULL && atoi(path) > 0)
        worker_count = atoi(path) > MAX_WORKERS ? MAX_WORKERS : atoi(path);
    chunk_count = 4 * (worker_count + 1);
    if (chunk_count < 8)
        chunk_count = 8;
    if (chunk_count > MAX_CHUNKS)
        chunk_count = MAX_CHUNKS;
    path = getenv("SR_SOLVER_REVERSE");
    reverse_chunks = path != NULL && atoi(path) != 0;
    path = getenv("SR_SOLVER_MIN_US");
    if (path != NULL && path[0] != 0)
        min_pass_ns = atol(path) * 1000L;
    path = getenv("SR_SOLVER_SPIN_US");
    if (path != NULL && path[0] != 0)
        spin_us = atol(path);
    if (log_file == NULL && worker_count == 0 && !reverse_chunks)
        return;
    bond_tick_hook = tick_hook;
    bond_pass_hook = pass_hook;
    if (worker_count > 0)
        start_workers();
}
