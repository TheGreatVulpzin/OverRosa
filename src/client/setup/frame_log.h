/* An optional log of the time of each frame and of the profiler timers of the game (slice S13). */
#ifndef CL_SETUP_FRAME_LOG_H
#define CL_SETUP_FRAME_LOG_H

/* Call it once at the end of each frame of a game. With the variable SR_FRAME_LOG=1 it writes frame_log.csv in the folder of the program: the time
 * since the frame before, the work of the frame, and every timer of the profiler that has a name, all in milliseconds. It does nothing without
 * the variable. */
void frame_log_end_of_frame(void);

/* Mark a point of the frame (0 to 2). The log gets the time from the start of the frame to each point, so it says how long the ticks, the wait for
 * the GPU and the swap of the buffers take. Call the marks in order, each once in a frame. */
void frame_log_mark(int point);

/* With SR_PHYS_HASH=1: hash the sector flags that the rays just set (near_camera and interior_used), and write the hash in the column ray_hash. Call it
 * once for each frame, after the rays. */
void frame_log_note_rays(int steps);

/* The zones of a tick: the time between a begin and an end of a zone is added to the total of the zone for the frame. The log has a column for each
 * zone. The zones are 0 to 19. */
void frame_log_zone_begin(int zone);
void frame_log_zone_end(int zone);

#endif /* CL_SETUP_FRAME_LOG_H */
