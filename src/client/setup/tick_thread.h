/* The thread of the ticks (slice S13). See tick_thread.c. */
#ifndef CL_SETUP_TICK_THREAD_H
#define CL_SETUP_TICK_THREAD_H

/* 1 when SR_TICK_THREAD=1 and SR_INPUT_FRAME=1. The ticks need the input of the frame, as they must not call SDL. */
int tick_thread_enabled(void);

/* Run fn on the thread of the ticks and wait until it returns. The first call starts the thread. Without the switch it calls fn on the
 * calling thread. */
void tick_thread_run(void (*fn)(void));

/* 1 when the caller runs on the thread of the ticks. A call that needs the main thread (SDL or OpenGL) tests this. */
int tick_thread_active(void);

/* 1 when SR_TICK_ASYNC=1, SR_TICK_THREAD=1 and SR_DRAW_SNAPSHOT=1. The ticks of a frame then run while the main thread draws. */
int tick_thread_async(void);
/* Start fn on the thread of the ticks and return at once. tick_thread_wait waits until it returns. */
void tick_thread_start(void (*fn)(void));
void tick_thread_wait(void);

#endif /* CL_SETUP_TICK_THREAD_H */
