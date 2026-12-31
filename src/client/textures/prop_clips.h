/* Models that move by a clip (slice S5c, step 2). See prop_clips.c. */
#ifndef CL_TEXTURES_PROP_CLIPS_H
#define CL_TEXTURES_PROP_CLIPS_H

#include <stddef.h>
#include <stdint.h>

/* The name of the clip that a model plays all the time. A model that has a skeleton, a skin and a clip with this name moves by it, wherever
 * the game draws the model: on the ground, in a hand, on a vehicle. */
#define PROP_CLIP_NAME "idle"

/* Offer a model file that was loaded into the model slot "model". The file was checked by csm2_load. Nothing happens when the file has no
 * skeleton, no skin or no clip with that name, or when the table is full. A slot that is offered again replaces the old entry. */
void prop_clips_register(int model, const uint8_t *file, size_t size);

/* Forget the entry of a model slot, when the slot gets another model. */
void prop_clips_unregister(int model);

/* Forget every entry. */
void prop_clips_clear(void);

/* Write the pose at the time (in seconds) into the render vertices of every entry. Call it once for each frame, before the lists are made. */
void prop_clips_update(double seconds);

/* The time of the draw, in seconds. */
double prop_clips_clock(void);

/* A fixed time for each frame, in seconds (0: the clock of the system). With it the clock is the number of frames times this time, so a run does
 * not depend on the speed of the machine. The smoke client sets it from the variable SR_FIXED_FRAME_MS. Call prop_clips_new_frame once for each frame. */
void prop_clips_fixed_step(double seconds);
void prop_clips_new_frame(void);
int prop_clips_is_fixed(void);
/* Call it before the ticks of a frame start in a thread, while the draw has not advanced the frame yet. */
void prop_clips_latch_tick_clock(void);
/* The length of a tick of the game, in milliseconds (the same number as in setup/simulation.c). */
#define PROP_CLIPS_TICK_MS 16
/* The clock of the ticks of the game: real_ms (the time of the system) or, with a fixed frame time, PROP_CLIPS_TICK_MS for each frame. */
unsigned prop_clips_tick_ms(unsigned real_ms);

/* The number of entries. */
int prop_clips_count(void);

#endif /* CL_TEXTURES_PROP_CLIPS_H */
