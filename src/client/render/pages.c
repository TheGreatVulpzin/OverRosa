/* The pages of the lists on the screen. See pages.h. */
#include "render/pages.h"

#include <stdint.h>
#include <stdio.h>

#include "audio/ui_sounds.h"
#include "input/bindings.h"
#include "input/key_events.h"
#include "sr_runtime.h"
#include "system_libs.h"

/* A list that did not show for this time is closed. A slow frame is shorter. */
#define CLOSED_MS 500u

typedef struct Pages {
    int page, count;
    int last; /* the page of the last frame */
    uint32_t shown_ms;
    unsigned opened; /* a higher number opened later. 0: never */
} Pages;

static Pages lists[PAGE_LISTS];
static unsigned openings;

static int is_open(const Pages *p)
{
    return p->opened != 0 && SDL_GetTicks() - p->shown_ms < CLOSED_MS;
}

int pages_for(int lines, int lines_of_page)
{
    return lines > lines_of_page ? (lines + lines_of_page - 1) / lines_of_page : 1;
}

int pages_show(PageList list, int count)
{
    Pages *p = &lists[list];

    if (!is_open(p)) {
        p->page = p->last = 0;
        p->opened = ++openings;
    }
    p->shown_ms = SDL_GetTicks();
    p->count = count > 1 ? count : 1;
    /* The list can get shorter while a late page is open. */
    if (p->page >= p->count)
        p->page = p->count - 1;
    if (p->page < 0)
        p->page = 0;
    if (p->page != p->last)
        ui_sound(UI_PAGE);
    p->last = p->page;
    return p->page;
}

int *pages_place(PageList list)
{
    return &lists[list].page;
}

int pages_text(PageList list, char *out, size_t size)
{
    const Pages *p = &lists[list];

    out[0] = 0;
    if (p->count > 1)
        snprintf(out, size, "Page %d/%d", p->page + 1, p->count);
    return p->count > 1;
}

/* The list that the keys turn, or NULL. */
static Pages *current(void)
{
    Pages *best = NULL;
    int i;

    for (i = 0; i < PAGE_LISTS; i++)
        if (lists[i].count > 1 && is_open(&lists[i]) && (best == NULL || lists[i].opened > best->opened))
            best = &lists[i];
    return best;
}

int pages_open(void)
{
    return current() != NULL;
}

void pages_read_keys(void)
{
    Pages *p = current();

    if (p == NULL)
        return;
    if (action_pressed(ACTION_PREVIOUS_PAGE) && p->page > 0)
        p->page--;
    if (action_pressed(ACTION_NEXT_PAGE) && p->page + 1 < p->count)
        p->page++;
}

int pages_use_key(void)
{
    return pages_open() && (action_pressed(ACTION_PREVIOUS_PAGE) || action_pressed(ACTION_NEXT_PAGE));
}
