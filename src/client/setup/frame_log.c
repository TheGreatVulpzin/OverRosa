/* An optional log of the time of each frame and of the profiler timers (slice S13). See frame_log.h. */
#include "setup/frame_log.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "client.h"
#include "sr_os.h"
#include "sr_runtime.h"

/* The names of the timers are set by the first frames, so the first line of the file comes after this many frames. */
#define HEADER_FRAME 30

/* The first timer to log: all of them (the lower ones are for the physics, the higher ones for the passes of the frame). */
#define FIRST_TIMER 0

static double timer_ms(const Timer *t)
{
    const uint64_t total = (uint64_t)(uint32_t)t->total_hi << 32 | (uint32_t)t->total_lo;

    return (double)total * sr_data_sysinfo.ms_per_tick;
}

/* With SR_PHYS_HASH=1 the log has a hash of the physical state (particles, humans, items, objects) after each frame. Two builds that run the same
 * script with a fixed seed and a fixed tick clock must give the same column when their physics is the same. */
static uint32_t hash_words(uint32_t h, const void *data, size_t bytes)
{
    const uint32_t *w = (const uint32_t *)data;
    size_t i;

    for (i = 0; i < bytes / 4; i++)
        h = (h ^ w[i]) * 16777619u;
    return h;
}

static uint32_t physics_hash(void)
{
    static int on = -1;
    uint32_t h = 2166136261u;

    if (on < 0) {
        const char *text = getenv("SR_PHYS_HASH");

        on = text != NULL && atoi(text) != 0;
    }
    if (!on)
        return 0;
    h = hash_words(h, &sr_particles[0], sizeof(sr_particles[0]) * (size_t)sr_numofparticles);
    h = hash_words(h, &sr_humans[0], sizeof(sr_humans[0]) * SR_HUMAN_CAPACITY);
    h = hash_words(h, &sr_items[0], sizeof(sr_items[0]) * SR_ITEM_CAPACITY);
    h = hash_words(h, &sr_objects[0], sizeof(sr_objects[0]) * SR_OBJECT_CAPACITY);
    return h;
}

static int log_enabled(void);
static uint32_t ray_hash;

static int ray_steps;

void frame_log_note_rays(int steps)
{
    ray_steps = steps;
    uint32_t h = 2166136261u;
    int i, n = sr_data_area[0].num_sectors;

    if (!log_enabled() || getenv("SR_PHYS_HASH") == NULL)
        return;
    for (i = 0; i < n; i++) {
        h = (h ^ (uint32_t)sr_data_area_sector.records[i].near_camera) * 16777619u;
        h = hash_words(h, sr_data_area_sector.records[i].interior_used, sizeof(sr_data_area_sector.records[i].interior_used));
    }
    ray_hash = h;
}

#define MARKS 3
#define ZONES 28
static int64_t zone_start[ZONES], zone_total[ZONES];
static int enabled = -1;

static int log_enabled(void)
{
    if (enabled < 0) {
        const char *text = getenv("SR_FRAME_LOG");

        enabled = text != NULL && atoi(text) != 0;
    }
    return enabled;
}

void frame_log_zone_begin(int zone)
{
    if (log_enabled() && zone >= 0 && zone < ZONES)
        os_qpc(&zone_start[zone]);
}

void frame_log_zone_end(int zone)
{
    int64_t now = 0;

    if (log_enabled() && zone >= 0 && zone < ZONES) {
        os_qpc(&now);
        zone_total[zone] += now - zone_start[zone];
    }
}
static int64_t marks[MARKS];
static unsigned tick_clock[MARKS];

void frame_log_mark(int point)
{
    if (point >= 0 && point < MARKS)
    {
        os_qpc(&marks[point]);
        tick_clock[point] = sr_data_game.last_tick_ms;
    }
}

void frame_log_end_of_frame(void)
{
    static FILE *file;
    static int64_t last;
    static int frames;
    int64_t now = 0;
    int i;

    if (!log_enabled())
        return;
    os_qpc(&now);
    frames++;
    if (frames == HEADER_FRAME) {
        file = fopen("frame_log.csv", "w");
        if (file == NULL) {
            enabled = 0;
            return;
        }
        fputs("period_ms,work_ms,ticks_ms,ticks_run,tick_ms,finish_ms,swap_ms,z_client,z_host,z_bullets_events,z_sprites,z_effects,z_other,z_ai,z_cycle_recv,z_players,z_physics,z_logic,z_send,z_particles,z_objects,z_cityobjects,z_humans,z_items,z_bonds,z_expire,z_spare,z_bsim,z_bsetup,z_bsetupcopy,z_bsetuphuman,z_bloopcopy,z_bhuman,z_bwheel,z_btest,n_bonds,n_dynamic_bonds,n_particles,phys_hash,ray_hash,ray_steps", file);
        for (i = FIRST_TIMER; i < sr_data_timerlist.numoftimers; i++)
            if (sr_data_timer[i].name[0] != 0)
                fprintf(file, ",%s", sr_data_timer[i].name);
        fputc('\n', file);
    }
    if (file != NULL && frames > HEADER_FRAME) {
        const double to_ms = sr_data_sysinfo.ms_per_tick;

        const double ticks_ms = (double)(marks[1] - marks[0]) * to_ms;
        /* The ticks that ran in the frame (the clock of the ticks moves 16 ms for each), and the mean time of a tick. */
        const int ticks_run = (int)((tick_clock[1] - tick_clock[0]) / 16u);

        fprintf(file, "%.2f,%d,%.2f,%d,%.2f,%.2f,%.2f", (double)(now - last) * to_ms,
                sr_data_debug.frame_ms[(sr_data_debug.frame_ms_index + 31) & 31], ticks_ms, ticks_run, ticks_run > 0 ? ticks_ms / ticks_run : 0.0,
                (double)(marks[2] - marks[1]) * to_ms, (double)(now - marks[2]) * to_ms);
        for (i = 0; i < ZONES; i++) {
            fprintf(file, ",%.2f", (double)zone_total[i] * to_ms);
            zone_total[i] = 0;
        }
        fprintf(file, ",%d,%d,%d,%u,%u,%d", (int)sr_data_numofstaticbonds, (int)sr_data_numofdynamicbonds, (int)sr_numofparticles, (unsigned)physics_hash(),
                (unsigned)ray_hash, ray_steps);
        for (i = FIRST_TIMER; i < sr_data_timerlist.numoftimers; i++)
            if (sr_data_timer[i].name[0] != 0)
                fprintf(file, ",%.2f", timer_ms(&sr_data_timer[i]));
        fputc('\n', file);
        if (frames % 60 == 0)
            fflush(file);
    }
    last = now;
}
