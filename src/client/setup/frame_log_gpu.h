/* The GPU time of the frames for the frame log (slice S13). */
#ifndef SR_FRAME_LOG_GPU_H
#define SR_FRAME_LOG_GPU_H

/* Call the begin at the start of a frame and the end just before the swap. */
void frame_log_gpu_begin(void);
void frame_log_gpu_end(void);

/* The GPU time of the last frame that has a result, in milliseconds, or -1 when the driver has no timer query. */
double frame_log_gpu_ms(void);

#endif
