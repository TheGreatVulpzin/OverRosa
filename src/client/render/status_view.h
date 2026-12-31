/* The statuses of the player on the screen (type=status): a row of icons above the health, or a list with the names and the times.
 *
 * The state comes from the status packet (WireStatus), or from the actions of a local game. */
#ifndef SR_CLIENT_STATUS_VIEW_H
#define SR_CLIENT_STATUS_VIEW_H

#include "../../common/wire.h"

void status_view_set(const WireStatus *status);
/* Take every status away. The list stays open or closed. */
void status_view_clear(void);
int status_view_count(void);
/* The number of the status in a slot below WIRE_STATUS_SLOTS, or STATUS_NONE. */
int status_view_slot(int slot);
/* Open or close the list. */
void status_view_toggle(void);
/* The colors that the statuses put over the world. Draw them under the texts of the screen. */
void status_view_draw_colors(void);
void status_view_draw(void);

#endif /* SR_CLIENT_STATUS_VIEW_H */
