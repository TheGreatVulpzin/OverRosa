/* The glass that a blast breaks: the windows of the buildings and of the vehicles, the same ones that a bullet breaks. */
#ifndef SR_BLAST_GLASS_H
#define SR_BLAST_GLASS_H

#include "sr_types.h"

/* Find the glass up to "range" meters from the center. The nearest breaks first. "speed" is how fast the blast goes out in meters a tick, or 0 when it is
 * everywhere at once. A pane behind a wall breaks only in the inner half of the range. Only the server calls this. */
void blast_glass_start(const vec3 *center, float range, float speed);

/* Break the panes that the blast comes to now. A tick breaks only a few, because each pane is an event for each client. */
void blast_glass_tick(void);

/* Forget the panes that wait. */
void blast_glass_clear(void);

/* The number of panes that wait. */
int blast_glass_waiting(void);

#endif /* SR_BLAST_GLASS_H */
