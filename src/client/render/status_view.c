/* The statuses of the player on the screen. See status_view.h. */
#include "render/status_view.h"

#include <stdio.h>
#include <string.h>

#include "asset_core.h"
#include "client.h"
#include "render/draw2d.h"
#include "render/font_letters.h"
#include "render/text.h"
#include "setup/registry_reload.h"
#include "sr_runtime.h"
#include "statuses.h"
#include "system_libs.h"

#define SCREEN_WIDTH 1024.0f
#define SCREEN_HEIGHT 640.0f
/* The row is above the stance and the health. The last line of the list is at the same place. */
#define LEFT 4.0f
#define LOW 560.0f
#define STEP 28.0f
#define ICON 24.0f
#define TEXT_SIZE 16.0f
#define LETTER_SIZE 16.0f
#define ROW_ICONS 8
#define LIST_ROWS 16
#define LIST_COLUMNS 4
#define PAGE_LINES (LIST_ROWS * LIST_COLUMNS)
#define COLUMN_WIDTH 254.0f
#define SECOND 60u  /* the ticks of a second in a record */
#define TICK_MS 16u /* the real time of a tick */
#define BLINK_TICKS (5u * SECOND)
#define BLINK_HALF_MS 250u
/* A packet has whole seconds. A time that differs less than this from the shown one does not move the numbers back. */
#define SAME_TICKS SECOND
#define NO_TEXTURE (-1)
#define DRAW_RIGHT 2
#define DRAW_CENTER_Y 4
#define DRAW_CENTER_BOTH 5

typedef struct Shown {
    int status; /* STATUS_NONE: the slot is free */
    int forever;
    uint32_t start; /* of clock_now */
    uint32_t length; /* ticks */
} Shown;

/* One line of the screen. */
typedef struct Line {
    const Shown *shown;
    const StatusCatalogEntry *entry;
    uint32_t left;
} Line;

static Shown slots[WIRE_STATUS_SLOTS];
static int list_page; /* 0: the list is closed. The first page is 1 */

/* A local game counts its own ticks, because a slow PC runs fewer of them and a pause stops them. For a server it is the real time in milliseconds. */
static uint32_t clock_now(void)
{
    return sr_server ? (uint32_t)sr_data_area_sector.sim_ticks : SDL_GetTicks();
}

/* The ticks that are left. A status stays at 0 until the server takes it away, because the ticks of a slow server fall behind the clock. */
static uint32_t left_of(const Shown *shown)
{
    uint32_t gone = clock_now() - shown->start;

    if (!sr_server)
        gone /= TICK_MS;
    else if (gone >= 0x80000000u) /* a new game counts from 0 again */
        gone = 0;
    return shown->length > gone ? shown->length - gone : 0;
}

void status_view_set(const WireStatus *status)
{
    Shown *shown = &slots[status->slot];
    uint32_t length = status->seconds * SECOND;

    if (status->status != STATUS_NONE && shown->status == status->status && !shown->forever && status->seconds != 0) {
        const uint32_t left = left_of(shown);

        if (length < left + SAME_TICKS && left < length + SAME_TICKS)
            length = left;
    }
    shown->status = status->status;
    shown->forever = status->seconds == 0;
    shown->start = clock_now();
    shown->length = length;
}

void status_view_clear(void)
{
    memset(slots, 0, sizeof slots);
}

int status_view_count(void)
{
    int i, count = 0;

    for (i = 0; i < WIRE_STATUS_SLOTS; i++)
        count += status_entry(slots[i].status) != NULL;
    return count;
}

static int pages_of(int count)
{
    return count > PAGE_LINES ? (count + PAGE_LINES - 1) / PAGE_LINES : 1;
}

void status_view_next(void)
{
    list_page = list_page < pages_of(status_view_count()) ? list_page + 1 : 0;
}

void status_view_draw_colors(void)
{
    int i;

    for (i = 0; i < WIRE_STATUS_SLOTS; i++) {
        const StatusCatalogEntry *entry = status_entry(slots[i].status);
        const float *color = entry != NULL ? entry->record.screen_color : NULL;

        if (color != NULL && color[3] > 0.0f)
            drawbitmap(NO_TEXTURE, 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 0, color[0], color[1], color[2], color[3]);
    }
}

/* Put the statuses in order: the one that ends first comes first, and the ones with no end come last. Return the number of them. */
static int read_lines(Line lines[WIRE_STATUS_SLOTS])
{
    int i, at, count = 0;

    for (i = 0; i < WIRE_STATUS_SLOTS; i++) {
        Line line = {&slots[i], status_entry(slots[i].status), 0};

        if (line.entry == NULL)
            continue;
        line.left = line.shown->forever ? UINT32_MAX : left_of(line.shown);
        for (at = count++; at > 0 && lines[at - 1].left > line.left; at--)
            lines[at] = lines[at - 1];
        lines[at] = line;
    }
    return count;
}

/* The icon, or a square with the first letter of the title. */
static void draw_icon(const Line *line, float x, float y, float alpha)
{
    const int icon = status_icon(line->shown->status);
    const char letter[2] = {line->entry->record.title[0], 0};

    if (icon != NO_TEXTURE && registry_number_loaded(ASSET_KIND_TEXTURE, icon)) {
        drawbitmap(icon, x, y, ICON, ICON, DRAW_CENTER_Y, 1.0f, 1.0f, 1.0f, alpha);
        return;
    }
    drawbitmap(NO_TEXTURE, x, y, ICON, ICON, DRAW_CENTER_Y, 0.2f, 0.2f, 0.2f, 0.8f * alpha);
    drawtext("/s", x + ICON * 0.5f, y, LETTER_SIZE, DRAW_CENTER_BOTH, 1.0f, 1.0f, 1.0f, alpha, letter);
}

static float alpha_of(const Line *line)
{
    return line->left < BLINK_TICKS && (SDL_GetTicks() / BLINK_HALF_MS) % 2 != 0 ? 0.35f : 1.0f;
}

static void time_text(uint32_t left, char *out, size_t size)
{
    const unsigned seconds = left / SECOND + (left % SECOND != 0);

    if (seconds < 60)
        snprintf(out, size, "%us", seconds);
    else if (seconds < 60 * 60)
        snprintf(out, size, "%um %us", seconds / 60, seconds % 60);
    else if (seconds < 24 * 60 * 60)
        snprintf(out, size, "%uh %um", seconds / 3600, seconds / 60 % 60);
    else
        snprintf(out, size, "%ud %uh", seconds / 86400, seconds / 3600 % 24);
}

/* A text goes to drawtext as an argument, so a "/" in it is never read as a format. */
static void draw_list_line(const Line *line, float x, float y)
{
    char title[MOD_TITLE_SIZE], time[24] = {(char)FONT_LETTER_INFINITY, 0};
    const float alpha = alpha_of(line);
    float room = COLUMN_WIDTH - ICON - 16.0f;
    size_t length;

    if (!line->shown->forever)
        time_text(line->left, time, sizeof time);
    room -= gettextlength(time, TEXT_SIZE);
    snprintf(title, sizeof title, "%s", line->entry->record.title);
    for (length = strlen(title); length > 0 && gettextlength(title, TEXT_SIZE) > room; length--)
        title[length - 1] = 0;
    draw_icon(line, x, y, alpha);
    drawtext("/s", x + ICON + 4.0f, y, TEXT_SIZE, DRAW_CENTER_Y, 1.0f, 1.0f, 1.0f, alpha, title);
    drawtext("/s", x + COLUMN_WIDTH - 8.0f, y, TEXT_SIZE, DRAW_CENTER_Y | DRAW_RIGHT, 1.0f, 1.0f, 1.0f, alpha, time);
}

static void draw_list(const Line *lines, int count)
{
    /* Statuses can end while a late page is open. */
    const int pages = pages_of(count), page = list_page < pages ? list_page : pages;
    const int first = (page - 1) * PAGE_LINES, fit = count - first < PAGE_LINES ? count - first : PAGE_LINES;
    /* The columns have the same length, so a last column never holds one line alone. */
    const int columns = (fit + LIST_ROWS - 1) / LIST_ROWS, rows = (fit + columns - 1) / columns;
    const float top = LOW - STEP * (float)(rows - 1), low = LOW + STEP * (pages > 1 ? 1.5f : 0.5f);
    int i;

    drawbitmap(NO_TEXTURE, 0.0f, top - STEP * 0.5f, COLUMN_WIDTH * (float)columns + LEFT, low - top + STEP * 0.5f, 0, 0.0f, 0.0f, 0.0f, 0.5f);
    for (i = 0; i < fit; i++)
        draw_list_line(&lines[first + i], LEFT + COLUMN_WIDTH * (float)(i / rows), top + STEP * (float)(i % rows));
    if (pages > 1)
        drawtext("Page /i///i", LEFT, LOW + STEP, TEXT_SIZE, DRAW_CENTER_Y, 1.0f, 1.0f, 1.0f, 1.0f, page, pages);
}

static void draw_row(const Line *lines, int count)
{
    const int fit = count < ROW_ICONS ? count : ROW_ICONS;
    int i;

    for (i = 0; i < fit; i++)
        draw_icon(&lines[i], LEFT + STEP * (float)i, LOW, alpha_of(&lines[i]));
    if (count > fit)
        drawtext("+/i", LEFT + STEP * (float)fit, LOW, TEXT_SIZE, DRAW_CENTER_Y, 1.0f, 1.0f, 1.0f, 1.0f, count - fit);
}

void status_view_draw(void)
{
    Line lines[WIRE_STATUS_SLOTS];
    const int count = read_lines(lines);

    if (count == 0)
        return;
    if (list_page > 0)
        draw_list(lines, count);
    else
        draw_row(lines, count);
}
