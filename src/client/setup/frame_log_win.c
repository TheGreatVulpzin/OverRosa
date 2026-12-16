/* See frame_log_win.h. This file is the only one of the frame log that includes the headers of Windows, because they clash with the names of the game. */
#include "setup/frame_log_win.h"

#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define PSAPI_VERSION 2
#include <windows.h>
#include <psapi.h>

static uint64_t file_time(const FILETIME *t)
{
    return ((uint64_t)t->dwHighDateTime << 32) | t->dwLowDateTime;
}

void frame_log_win_sample(FrameLogWinStats *stats)
{
    FILETIME created, exited, kernel, user, idle, system_kernel, system_user;
    PROCESS_MEMORY_COUNTERS counters;

    memset(stats, 0, sizeof *stats);
    if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        stats->process_cpu_100ns = file_time(&kernel) + file_time(&user);
    if (GetSystemTimes(&idle, &system_kernel, &system_user)) {
        stats->system_idle_100ns = file_time(&idle);
        /* The kernel time of the system includes the idle time. */
        stats->system_total_100ns = file_time(&system_kernel) + file_time(&system_user);
    }
    {
        DWORD_PTR process_mask = 0, system_mask = 0;

        if (GetProcessAffinityMask(GetCurrentProcess(), &process_mask, &system_mask))
            stats->affinity_mask = (uint64_t)process_mask;
        stats->priority_class = (uint32_t)GetPriorityClass(GetCurrentProcess());
    }
    memset(&counters, 0, sizeof counters);
    counters.cb = sizeof counters;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters)) {
        stats->working_set_bytes = counters.WorkingSetSize;
        stats->page_faults = counters.PageFaultCount;
    }
}
#else
void frame_log_win_sample(FrameLogWinStats *stats)
{
    memset(stats, 0, sizeof *stats);
}
#endif
