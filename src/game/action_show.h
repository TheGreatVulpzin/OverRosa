/* The values that the server and the local game share when they show an action (actions.h) with the forms of the packets. */
#ifndef SR_ACTION_SHOW_H
#define SR_ACTION_SHOW_H

#include "actions.h"
#include "wire.h"

#define ACTION_PROGRESS_SLOT (WIRE_WIDGET_SLOTS - 1)
#define ACTION_MESSAGE_TENTHS 40
/* Low in the middle, above the names of the items in the hands: the player sees it with no look away from the game. */
#define ACTION_MESSAGE_KIND WIRE_TEXT_ACTIONBAR
#define ACTION_MESSAGE_SIZE 20 /* 16 is the normal size of a text */

/* The WireLookEntity of a thing, or 0 for a place. */
static inline int action_show_entity(ActionFollow follow)
{
    return follow == ACTION_AT_HUMAN ? WIRE_LOOK_HUMAN : follow == ACTION_AT_ITEM ? WIRE_LOOK_ITEM : follow == ACTION_AT_OBJECT ? WIRE_LOOK_OBJECT : 0;
}

/* The time of a status in tenths. A status with no end has 0. */
static inline int action_show_tenths(int ticks)
{
    const int tenths = (ticks + 5) / 6;

    return tenths < WIRE_SCENE_TENTHS_MAX ? tenths : WIRE_SCENE_TENTHS_MAX;
}

/* The time of a bar and the value that it reaches. A wait that is longer than a widget can stay shows the part that fits. */
static inline void action_show_bar(int ticks, uint16_t *tenths, uint16_t *end)
{
    const int all = (ticks + 5) / 6 > 0 ? (ticks + 5) / 6 : 1, shown = all < WIRE_WIDGET_TENTHS_MAX ? all : WIRE_WIDGET_TENTHS_MAX;

    *tenths = (uint16_t)shown;
    *end = (uint16_t)(WIRE_WIDGET_BAR_MAX * shown / all);
}

#endif /* SR_ACTION_SHOW_H */
