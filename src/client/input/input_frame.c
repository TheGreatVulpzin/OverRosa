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
#include "native/window_modes.h"
#include "setup/tick_thread.h"
#include "sr_runtime.h"

static int enabled = -1;
static int fresh;             /* the sample of this frame was not taken by a tick yet */
static int sampled_relative;  /* the mouse mode of the sample */
static int tracked_cursor;    /* the cursor flag that the mouse code saw last */
static double cursor_x;       /* the free cursor, in units of the 1024 by 640 canvas */
static double cursor_y;

int input_frame_enabled(void)
{
    if (enabled < 0) {
        const char *value = getenv("SR_INPUT_FRAME");

        enabled = value != NULL && value[0] == '1';
    }
    return enabled;
}

/* The mouse polls of the game before this file. They are used when the switch is off. */
static void poll_mouse_original(int relative)
{
    if (relative)
        checkmouserelative();
    else
        checkmouse();
}

/* The game stays in the relative mode of SDL, so SDL keeps a position of its own that moves with every motion, also while the view turns, and
 * stops at the edge of the window. The position that checkmouse gives is then an old one: the cursor of a menu came at a fixed place, or
 * jumped between two places. The free cursor is kept here instead: it starts at the centre when it appears, and it moves with the motion. */
static void place_cursor(void)
{
    double dx = cl_data_input_mouse.dx;
    double dy = cl_data_input_mouse.dy;

    cl_window_motion(&dx, &dy);
    cursor_x += dx * INPUT_WIDTH / cl_data_render_width;
    cursor_y += dy * INPUT_HEIGHT / cl_data_render_height;
    if (cursor_x < 0.0)
        cursor_x = 0.0;
    if (cursor_y < 0.0)
        cursor_y = 0.0;
    if (cursor_x > INPUT_WIDTH - 1)
        cursor_x = INPUT_WIDTH - 1;
    if (cursor_y > INPUT_HEIGHT - 1)
        cursor_y = INPUT_HEIGHT - 1;
    cl_data_input_mouse.x = (int)cursor_x;
    cl_data_input_mouse.y = (int)cursor_y;
    cl_data_input_mouse.dx = 0;
    cl_data_input_mouse.dy = 0;
}

static void poll_mouse(int relative)
{
    checkmouserelative();
    if (!relative)
        place_cursor();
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

/* The cursor flag changes in a tick (Tab, a click in a menu). When it does, drop the motion that SDL kept, and a cursor that appears starts at the
 * centre. The main thread calls this at the start of a frame and after the ticks. */
static void follow_cursor(void)
{
    int now = cl_data_input_cursor != 0;

    if (now == tracked_cursor)
        return;
    tracked_cursor = now;
    flush_motion();
    if (now) {
        cursor_x = INPUT_WIDTH / 2.0;
        cursor_y = INPUT_HEIGHT / 2.0;
        cl_data_input_mouse.x = (int)cursor_x;
        cl_data_input_mouse.y = (int)cursor_y;
    }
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
    follow_cursor();
    sampled_relative = cl_data_input_cursor == 0;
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
    follow_cursor();
}

void input_frame_poll(void)
{
    int relative = cl_data_input_cursor == 0;

    if (!input_frame_enabled()) {
        checksystemmessages();
        checkkeyboard();
        poll_mouse_original(relative);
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
    /* The motion that SDL kept goes in follow_cursor, on the main thread. */
    checkmouse_held(1);
}
