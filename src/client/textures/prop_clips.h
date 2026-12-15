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

/* The number of entries. */
int prop_clips_count(void);

#endif /* CL_TEXTURES_PROP_CLIPS_H */
