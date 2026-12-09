/* The bench scenario (docs/bench.md): the client joins a game server with the mods of the benchmark tool, waits for
 * the game screen, and then records the frame times for SR_BENCH_SECONDS. It prints one line "BENCH <name> <value>"
 * for each number. The tool reads them from run.log. The scenario checks no picture and no sound: it measures.
 * Included after client_smoke_registry.inc (it uses the registry and the consent helpers). */
#include <stdlib.h>

/* A join with very many files takes minutes: the benchmark measures it, so it waits much longer than the other scenarios. */
enum { BENCH_JOIN_MS = 3000000, BENCH_WARM_MS = 3000, BENCH_DEFAULT_SECONDS = 10, BENCH_MAX_SECONDS = 3600 };

static int bench_compare(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;

    return x < y ? -1 : x > y;
}

/* The average, the 95th and 99th percentile, and the worst value of a list of frame times. */
static void bench_report(const char *name, float *list, unsigned count)
{
    double sum = 0.0;
    unsigned i;

    if (!count) {
        fprintf(stderr, "BENCH %s_frames 0\n", name);
        return;
    }
    for (i = 0; i < count; i++) sum += list[i];
    qsort(list, count, sizeof list[0], bench_compare);
    fprintf(stderr, "BENCH %s_avg_us %.0f\n", name, sum / count);
    fprintf(stderr, "BENCH %s_p95_us %.0f\n", name, list[(unsigned)((count - 1) * 0.95)]);
    fprintf(stderr, "BENCH %s_p99_us %.0f\n", name, list[(unsigned)((count - 1) * 0.99)]);
    fprintf(stderr, "BENCH %s_max_us %.0f\n", name, list[count - 1]);
}

static int bench(void)
{
    const char *target = getenv("SR_SMOKE_JOIN"), *name = getenv("SR_SMOKE_SERVER_NAME"), *text = getenv("SR_BENCH_SECONDS");
    long seconds = text ? atol(text) : BENCH_DEFAULT_SECONDS;
    DWORD click_time, join_ms;
    int kind;

    if (seconds < 1 || seconds > BENCH_MAX_SECONDS) seconds = BENCH_DEFAULT_SECONDS;
    if (!target || !name) return fail("bench needs SR_SMOKE_JOIN and SR_SMOKE_SERVER_NAME");
    if (!consent_open_host(target, name) ||
        !wait_screen(consent_screen, 3, 0, 60000, "consent screen of the game server")) return 0;
    click_time = GetTickCount();
    if (!click("Join")) return 0;
    if (!wait_screen(game_screen, 10, 0, BENCH_JOIN_MS, "joined game for the benchmark")) return 0;
    join_ms = GetTickCount() - click_time;
    fprintf(stderr, "BENCH join_ms %lu\n", (unsigned long)join_ms);
    for (kind = 0; kind < ASSET_KIND_COUNT; kind++)
        fprintf(stderr, "BENCH registered_kind%d %d\n", kind, asset_core_registry(kind)->count);

    /* The first seconds are the load of the new files and the first frames of the world. */
    Sleep(BENCH_WARM_MS);
    bench_frames = 0;
    bench_swap_start = 0;
    InterlockedExchange(&bench_recording, 1);
    Sleep((DWORD)seconds * 1000);
    InterlockedExchange(&bench_recording, 0);
    Sleep(100);
    fprintf(stderr, "BENCH frames %u\n", bench_frames);
    bench_report("work", bench_work, bench_frames);
    bench_report("interval", bench_interval, bench_frames);
    return leave_game(main_screen);
}
