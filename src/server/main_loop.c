/* The main function and the main loop of the dedicated server.
 *
 * sr_getpaths sets up the folders, the timers and the settings, then calls
 * sr_dedicatedserverloop. The loop runs one tick every 16 ms. In the hook
 * build, own_main=1 in subvulpes.ini replaces the two game functions with these.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SR_STANDALONE
#include "hook.h"
#endif
#include "block_mesh.h"
#include "bonds.h"
#include "bullets.h"
#include "events.h"
#include "humans.h"
#include "items.h"
#include "level.h"
#include "logic.h"
#include "objects.h"
#include "options.h"
#include "particles.h"
#include "player.h"
#include "props.h"
#include "random.h"
#include "system.h"
#include "profiler.h"
#include "server.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "sr_server.h"

#ifndef SR_STANDALONE
#include "loop_calls.h"
#endif

#ifdef SR_STANDALONE
int sv_stop_requested(void);
#endif

#ifdef SR_OVERROSA_HOST
#include "overrosa_server.h"
#endif

/* ------------------------------------------------------------ globals */

#define g_sysinfo sr_data_sysinfo
#define g_debug sr_data_debug
#define g_debugit sr_data_debugit
#define g_dedicated sr_data_dedicated /* 1 once the server is set up */
#define g_numofstaticbonds sr_data_numofstaticbonds

/* The pointers that the game uses to read and write its files. */
#define game_fread_ptr (*((void * *)&sr_data_file_read))
#define game_fwrite_ptr (*((void * *)&sr_data_file_write))
/* The WSADATA record that WSAStartup fills. */
#define wsadata ((void *)(uintptr_t)sr_data_wsadata)

/* ------------------------------------------------------------ main loop */

static int simulating(int state)
{
    return state == 0 || state == 1 || state == 2;
}

/* One server tick (16 ms). */
static void tick(void)
{
    int i, state;

    if (sr_game.state == 2) {
        for (i = 0; i < 256; i++) {
            if (sr_players[i].active != 0 && sr_players[i].is_bot != 0)
                playerai(i);
        }
    }
    servercycle();
    serverrecv();

    nametimer(g_timerlist.physicssim, "physicssim");
    starttimer(g_timerlist.physicssim);
    playersimulation();
    if (simulating(sr_game.state)) {
        g_numofstaticbonds = sr_numofbonds;
        particlesimulation();
        objectsimulation();
        humansimulation();
        itemsimulation();
        bondsimulation2();
        props_tick();
        itemlogic();
        itemtimetolive();
        objecttimetolive();
        particletimetolive();
        bondtimetolive();
    }
    logicsimulation();
    stoptimer(g_timerlist.physicssim);

    /* Every 64 ticks the physics time goes to the log text, and to the log file when the
     * debug flag is on. */
    if ((sr_game.ticks & 0x3f) == 0) {
        sprintf(g_debug.log_text, "physics:%d", g_timer[g_timerlist.physicssim].ms);
        if (g_debugit != 0) {
            g_debug.log_file = os_fopen(g_debug.log_path, "rb+");
            if (g_debug.log_file) {
                os_fseek(g_debug.log_file, 0, 2);
                os_fprintf(g_debug.log_file, "%s\r\n", g_debug.log_text);
                os_fclose(g_debug.log_file);
            }
        }
    }
    serversend();
    sr_game.ticks++;
    if (simulating(sr_game.state))
        bulletsimulation();
    /* The state is read before eventsimulation, which can change it. */
    state = sr_game.state;
    eventsimulation();
    if (simulating(state))
        bullettimetolive();
}

/* The time of the ticks since the last status line, in microseconds. The benchmark tool reads it
 * (docs/bench.md), so it can measure the cost of a table size or a count of files. */
static double g_tick_sum_us, g_tick_max_us;
static int g_tick_count;

static double clock_us(void)
{
    LARGE_INTEGER count, frequency;

    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return count.QuadPart * 1e6 / frequency.QuadPart;
}

/* The period of the status line. SV_STATUS_MS shortens it for a short test run. */
static uint32_t status_period_ms(void)
{
    const char *text = getenv("SV_STATUS_MS");
    long value = text ? atol(text) : 0;

    return value >= 1000 && value <= 600000 ? (uint32_t)value : 60000;
}

/* Sets the server up from the settings, then runs the ticks. */
void __cdecl sr_dedicatedserverloop(void)
{
    uint32_t next, now, status_ms, period_ms = status_period_ms();
    int i, hours, catchup, status_ticks;

    os_printf(getmasterserverip() ? "connection successful\n" : "connection failed\n");

    if (sr_option.roundtime < 1)
        sr_option.roundtime = 1;
    else if (sr_option.roundtime > 30)
        sr_option.roundtime = 30;
    hours = sr_option.roundtime;
    if (sr_option.maxnumofplayers < 2)
        sr_option.maxnumofplayers = 2;
    else if (sr_option.maxnumofplayers > 128)
        sr_option.maxnumofplayers = 128;
    sr_serverinfo.max_players = sr_option.maxnumofplayers;
    strcpy(sr_serverinfo.name, sr_option.servername);
    sr_game.round_time = hours * 3600;
    sr_game.wait_time = 3600;
    sr_game.end_time = 1260;
    sr_option.net_on = 1;
    sr_option.master_on = 1;
    disablesocket(0);
    sr_serverinfo.active = 1;
    sr_serverinfo.unused_08 = 1;
    os_printf("port:%d\n", (unsigned)(uint16_t)sr_bsdsocket.port);
    os_printf("socketenabled:%d\n", sr_bsdsocket.enabled[0]);
    init_genrand((int)os_seed());
    sr_loadaccountsserver();
#ifdef SR_OVERROSA_HOST
    overrosa_server_prepare_world();
#endif
    leveleditor_load();
    {
        int intersections, streets, buildings;

        leveleditor_counts(&intersections, &streets, &buildings);
        sv_log("Level: %d intersections, %d streets, %d buildings.", intersections, streets, buildings);
    }
    setupgame();
    for (i = 0; i < 4; i++)
        sr_market.stocks[i].price = 100.0f;
    for (i = 0; i < 256; i++)
        sr_players[i].active = 0;
    sr_game.gametype = sr_option.gametype;
    if (sr_option.gametype != 3 && sr_option.gametype != 4)
        sr_game.gametype = 3;
    resetgame();
    g_dedicated = 1;

    /* 16 ms ticks. Behind by 16 ms or more: run up to 5 ticks, then wait again. After the
     * third tick in a row, the schedule restarts from now instead of catching up. */
    next = systemtimer();
    status_ms = next;
    status_ticks = sr_game.ticks;
    sv_log("Server started on port %u.", (unsigned)(uint16_t)sr_bsdsocket.port);
#ifdef SR_OVERROSA_HOST
    overrosa_server_start((uint16_t)sr_bsdsocket.port);
#endif
    for (;;) {
#ifdef SR_STANDALONE
        if (sv_stop_requested()) {
#ifdef SR_OVERROSA_HOST
            overrosa_server_stop();
#endif
            return;
        }
#endif
        os_sleep(1);
        now = systemtimer();
        /* A status line every minute, so a log shows that this loop runs and how fast. */
        if (now - status_ms >= period_ms) {
            uint32_t ms = now - status_ms;
            int p, players = 0, bots = 0;
            for (p = 0; p < 256; p++) {
                if (sr_players[p].active)
                    sr_players[p].is_bot ? bots++ : players++;
            }
            sv_log("Server status: %.1f ticks/s, %d players, %d bots, tick %.0f us on average, %.0f us at most",
                   (sr_game.ticks - status_ticks) * 1000.0 / ms, players, bots,
                   g_tick_count ? g_tick_sum_us / g_tick_count : 0.0, g_tick_max_us);
            g_tick_sum_us = g_tick_max_us = 0.0;
            g_tick_count = 0;
            sv_profile_report();
            status_ms += ms;
            status_ticks = sr_game.ticks;
        }
        catchup = 0;
        for (;;) {
            if (now - next < 16 || catchup > 4)
                break;
            catchup++;
            if (catchup < 4)
                next += 16;
            else
                next = systemtimer();
            {
                double started = clock_us(), spent;

                tick();
                spent = clock_us() - started;
                g_tick_sum_us += spent;
                g_tick_count++;
                if (spent > g_tick_max_us)
                    g_tick_max_us = spent;
            }
            now = systemtimer();
        }
    }
}

/* The main function: folders, timers and settings, then the loop. */
void __cdecl sr_getpaths(void)
{
    debug_resetlogfile();
    getcpufrequency();
    setuptimers();
    sr_data_startup_counter = 0; /* a game counter that starts at 0 */
    /* The game reads files through these two pointers (loadblock and others). */
    game_fread_ptr = (void *)os_fread;
    game_fwrite_ptr = (void *)os_fwrite;
    os_getcwd(g_sysinfo.start_dir, 0x200);
    os_getcwd(g_sysinfo.config_dir, 0x200);
    loadsaveoptions(0);
    os_wsastartup(0x101, wsadata);
    sr_dedicatedserverloop();
}

#ifndef SR_STANDALONE
/* ------------------------------------------------------------ hooks */

static uint8_t expect_loop[6] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8 };
static uint8_t expect_main[5] = { 0xe8, 0x6b, 0x85, 0xfa, 0xff };
static const uint8_t mask_all[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };

static SvHook g_main_hooks[] = {
    { "own_getpaths", 0x5cd10, (void *)(uintptr_t)sr_getpaths, 5, expect_main, mask_all, NULL, 0, 0 },
    { "own_dedicatedserverloop", 0x5c8d0, (void *)(uintptr_t)sr_dedicatedserverloop, 6, expect_loop, mask_all,
      NULL, 0, 0 },
};

/* subvulpes.ini own_main=1: the server runs these two functions instead of the game code. */
int sv_main_loop_install(void)
{
    if (!sv_config_int("own_main", 0))
        return 0;
    return sv_install_hooks(g_main_hooks, 2);
}
#endif /* SR_STANDALONE */
