/* The use of the CPU and of the memory by the process and by the system, for the frame log (slice S13). Only Windows gives numbers: elsewhere the
 * values are 0. */
#ifndef SR_FRAME_LOG_WIN_H
#define SR_FRAME_LOG_WIN_H

#include <stdint.h>

typedef struct FrameLogWinStats {
    uint64_t process_cpu_100ns; /* the time of the CPU of the process (user and kernel), in 100 ns */
    uint64_t system_idle_100ns; /* the idle time of all the CPUs */
    uint64_t system_total_100ns; /* the time of all the CPUs */
    uint64_t working_set_bytes;
    uint64_t page_faults;
    uint64_t affinity_mask; /* the CPUs that the process may use (bit 0 is the first CPU), 0 when unknown */
    uint32_t priority_class; /* the priority class of the process: 0x20 normal, 0x8000 above normal, 0x80 high */
} FrameLogWinStats;

void frame_log_win_sample(FrameLogWinStats *stats);

#endif
