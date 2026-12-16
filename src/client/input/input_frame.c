/* The input of the ticks. A frame runs its ticks one after the other in a burst, so the second tick polls the devices a few ms after the
 * first and finds nothing new: the key list is empty and the mouse did not move. This file keeps that behavior but polls the devices
 * once for each frame, on the main thread, and gives the ticks after the first a poll that calls no SDL. A tick then needs no SDL
 * call, which lets the ticks run on another thread. SR_INPUT_FRAME=1 turns it on. */
#include "input/input_frame.h"

#include <stdlib.h>

#include "input/key_events.h"
#include "input/keyboard.h"
#include "input/mouse.h"
#include "setup/tick_thread.h"
#include "sr_runtime.h"

static int enabled = -1;
static int fresh;             /* the sample of this frame was not taken by a tick yet */
static int sampled_relative;  /* the mouse mode of the sample */
static int flush_pending;     /* the cursor went away in a tick: drop the motion at the next sample */

int input_frame_enabled(void)
{
    if (enabled < 0) {
        const char *value = getenv("SR_INPUT_FRAME");

        enabled = value != NULL && value[0] == '1';
    }
    return enabled;
}

static void poll_mouse(int relative)
{
    if (relative)
        checkmouserelative();
    else
        checkmouse();
}

void input_frame_sample(void)
{
    if (!input_frame_enabled())
        return;
    if (flush_pending) {
        checkmouserelative();
        checkmouserelative();
        flush_pending = 0;
    }
    sampled_relative = cl_data_input_cursor == 0;
    checksystemmessages();
    checkkeyboard();
    poll_mouse(sampled_relative);
    fresh = 1;
}

void input_frame_poll(void)
{
    int relative = cl_data_input_cursor == 0;

    if (!input_frame_enabled()) {
        checksystemmessages();
        checkkeyboard();
        poll_mouse(relative);
        return;
    }
    if (fresh) {
        fresh = 0;
        /* The first tick changed the mouse mode after the sample. Only the mouse needs a new poll. */
        if (relative != sampled_relative) {
            /* The thread of the ticks must not call SDL: it keeps the sample until the next frame. */
            if (tick_thread_active())
                checkmouse_held(relative);
            else
                poll_mouse(relative);
        }
        return;
    }
    checksystemmessages_held();
    checkkeyboard_held();
    checkmouse_held(relative);
}

void input_frame_flush_mouse(void)
{
    if (!input_frame_enabled()) {
        checkmouserelative();
        checkmouserelative();
        return;
    }
    flush_pending = 1;
    checkmouse_held(1);
}
