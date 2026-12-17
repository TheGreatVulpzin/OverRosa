/* The input of the ticks. A frame runs its ticks one after the other in a burst, so the second tick polls the devices a few ms after the
 * first and finds nothing new: the key list is empty and the mouse did not move. This file keeps that behavior but polls the devices
 * once for each frame, on the main thread, and gives the ticks after the first a poll that calls no SDL. A tick then needs no SDL
 * call, which lets the ticks run on another thread. SR_INPUT_FRAME=1 turns it on. */
#include "input/input_frame.h"

#include <stdlib.h>

#include "client.h"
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

/* Drop the motion that SDL kept while the cursor was free, and keep the state of the mouse that the game has: a poll sets the buttons and the
 * releases, and a release that no tick saw would be lost. */
static void flush_motion(void)
{
    InputMouse keep = cl_data_input_mouse;
    InputMouse keep_previous = cl_data_input_mouse_previous;

    checkmouserelative();
    checkmouserelative();
    cl_data_input_mouse = keep;
    cl_data_input_mouse_previous = keep_previous;
}

/* The game finds a key press as a change of the state of the key between two polls. A frame lasts 50 ms or more, and a tap can start and end
 * between two polls, so the press is lost (Tab and C seem not to work). The events of the frame tell which keys went down. A key that went
 * down and is up again is shown as down for this frame, and as up in the next one. */
static void latch_taps(void)
{
    int i;

    for (i = 0; i < cl_data_key_event_count; i++) {
        int scancode = cl_data_key_events[i].scancode;

        if (scancode > 3 && scancode < 323 && cl_data_keyboard[scancode] == 0)
            cl_data_keyboard[scancode] = 1;
    }
}

void input_frame_sample(void)
{
    if (!input_frame_enabled())
        return;
    checksystemmessages();
    checkkeyboard();
    latch_taps();
    /* A key event (Tab, C) changes the cursor flag, so the mode of the mouse is read after the events. */
    sampled_relative = cl_data_input_cursor == 0;
    if (flush_pending) {
        if (sampled_relative)
            flush_motion();
        flush_pending = 0;
    }
    /* A click that ended before this poll still counts as a press for this frame. */
    mouse_set_extra_buttons(input_frame_mouse_downs());
    poll_mouse(sampled_relative);
    mouse_set_extra_buttons(0);
    fresh = 1;
}

void input_frame_after_ticks(void)
{
    if (!input_frame_enabled())
        return;
    /* A tick took the cursor away (a menu closed). The motion that SDL kept meanwhile goes now, not in the next frame. */
    if (flush_pending) {
        if (cl_data_input_cursor == 0)
            flush_motion();
        flush_pending = 0;
    }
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
