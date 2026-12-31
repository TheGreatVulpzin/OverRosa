/* Styled text for the scene packets of OverRosa slice S2b. See scene_text.h. */
#include "setup/scene_text.h"

#include <math.h>
#include <string.h>

#include "input/mod_keybindings.h"
#include "client.h"
#include "render/draw2d.h"
#include "render/font_letters.h"
#include "render/text.h"
#include "sr_runtime.h"
#include "textures/opengl.h"
#include "system_libs.h"

#define SCREEN_WIDTH 1024.0f
#define SCREEN_HEIGHT 640.0f
#define MARGIN 16.0f
#define FIT_WIDTH 1000.0f
#define NO_TEXTURE (-1)
#define TENTH_MS 100u
#define COLOR_SCALE (1.0f / 255.0f)
#define SIZE_UNIT 16.0f
/* The numbers of the fonts of the game: the large font of the menus and the small font. */
#define FONT_LARGE 0
#define FONT_SMALL 2
/* The flags of drawtext (see render/text.c). */
#define DRAW_CENTER_X 0x01
#define DRAW_RIGHT 0x02
#define DRAW_CENTER_Y 0x04
#define DRAW_SHADOW 0x20
#define DRAW_PLAIN 0x40
#define DRAW_FLIP 0x80
#define BLINK_MS 250u
#define BOB_RATE 0.004f
#define BOB_PART 0.12f
#define PULSE_RATE 0.006f
#define PULSE_PART 0.1f
#define OUTLINE_PART 0.07f
#define BOX_PAD_PART 0.4f
#define BOX_HEIGHT_PART 1.25f
#define FADE_IN_MS 200u
#define FADE_OUT_MS 500u

/* The size on the screen of each kind of text, before the size of the style. */
#define TITLE_SIZE 32.0f
#define SUBTITLE_SIZE 16.0f
#define ACTIONBAR_SIZE 14.0f
#define LINE_SIZE 12.0f
#define TITLE_Y 190.0f
#define SUBTITLE_Y 245.0f
#define ACTIONBAR_Y 520.0f
#define TOAST_Y 40.0f
#define FEED_Y 130.0f
#define TOAST_MAX 4
#define FEED_MAX 8
#define LINE_GAP 1.5f

typedef struct Shown {
    int used;
    uint32_t start_ms, until_ms;
    WireText message;
} Shown;

static Shown title, subtitle, actionbar, toasts[TOAST_MAX], feed[FEED_MAX];
static SceneTextStats stats;

static uint32_t now_ms(void)
{
    return SDL_GetTicks();
}

static int font_number(const WireStyle *style)
{
    return style->font == 0 ? FONT_LARGE : FONT_SMALL;
}

/* The size of a line, after the size of the style, the pulse and the fit to the screen. A tag in the world keeps its size. */
static float styled_size(const char *text, float size, const WireStyle *style, int fit)
{
    uint32_t now = now_ms();
    float result = size * (float)style->size / SIZE_UNIT;

    if ((style->flags & WIRE_STYLE_PULSE) != 0)
        result *= 1.0f + PULSE_PART * sinf((float)now * PULSE_RATE);
    if (fit) {
        float length = gettextlength(text, result);

        if (length > FIT_WIDTH)
            result *= FIT_WIDTH / length;
    }
    return result;
}

/* The part of the alpha of a line that blinks, from the style. */
static float styled_alpha(const WireStyle *style, float alpha)
{
    if ((style->flags & WIRE_STYLE_BLINK) != 0 && (now_ms() / BLINK_MS) % 2u == 1u)
        return 0.0f;
    return alpha * (float)style->alpha * COLOR_SCALE;
}

static float bob(const WireStyle *style, float size)
{
    return (style->flags & WIRE_STYLE_BOB) != 0 ? sinf((float)now_ms() * BOB_RATE) * size * BOB_PART : 0.0f;
}

/* The draw of a line with the font, the outline and the shadow of its style. The place is the same for each pass, so
 * "flags" must have a place flag and the plain flag. */
static void draw_passes(const char *text, float x, float y, float size, const WireStyle *style, const uint8_t color[3],
                        float alpha, unsigned flags)
{
    float red = color[0] * COLOR_SCALE, green = color[1] * COLOR_SCALE, blue = color[2] * COLOR_SCALE;

    if ((style->flags & WIRE_STYLE_OUTLINE) != 0) {
        static const float step[4][2] = {{1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, -1.0f}};
        int i;

        for (i = 0; i < 4; i++)
            drawtext(text, x + step[i][0] * size * OUTLINE_PART, y + step[i][1] * size * OUTLINE_PART, size, flags, 0.0f,
                     0.0f, 0.0f, alpha);
    }
    drawtext(text, x, y, size, flags | ((style->flags & WIRE_STYLE_SHADOW) != 0 ? DRAW_SHADOW : 0u), red, green, blue, alpha);
}

void scene_text_line(const char *text, float x, float y, float size, const WireStyle *style, const uint8_t color[3],
                     float alpha, int align)
{
    int saved = cl_data_fontnum;
    float real, shown_alpha, length, left, pad;
    unsigned flags = DRAW_PLAIN;

    cl_data_fontnum = font_number(style);
    real = styled_size(text, size, style, 1);
    shown_alpha = styled_alpha(style, alpha);
    if (shown_alpha > 0.0f) {
        y += bob(style, real);
        length = gettextlength(text, real);
        left = align == 1 ? x - length * 0.5f : align == 2 ? x - length : x;
        pad = real * BOX_PAD_PART;
        if ((style->flags & WIRE_STYLE_BOX) != 0)
            drawbitmap(NO_TEXTURE, left - pad, y - pad * 0.5f, length + pad * 2.0f, real * BOX_HEIGHT_PART, 0, 0.0f, 0.0f,
                       0.0f, shown_alpha * (float)style->box_alpha * COLOR_SCALE);
        flags |= align == 1 ? DRAW_CENTER_X : align == 2 ? DRAW_RIGHT : 0u;
        draw_passes(text, x, y, real, style, color, shown_alpha, flags);
    }
    cl_data_fontnum = saved;
}

void scene_text_world(const char *text, float size, const WireStyle *style, const uint8_t color[3], float alpha)
{
    int saved = cl_data_fontnum;
    float real, shown_alpha, length, y;

    cl_data_fontnum = font_number(style);
    real = styled_size(text, size, style, 0);
    shown_alpha = styled_alpha(style, alpha);
    if (shown_alpha > 0.0f) {
        y = bob(style, real);
        length = gettextlength(text, real);
        /* The box is a rectangle around the middle of the line, so the flip of the text does not change it. */
        if ((style->flags & WIRE_STYLE_BOX) != 0)
            drawbitmap(NO_TEXTURE, 0.0f, y, length + real * BOX_PAD_PART * 2.0f, real * BOX_HEIGHT_PART, DRAW_CENTER_X | DRAW_CENTER_Y,
                       0.0f, 0.0f, 0.0f, shown_alpha * (float)style->box_alpha * COLOR_SCALE);
        draw_passes(text, 0.0f, y, real, style, color, shown_alpha, DRAW_PLAIN | DRAW_FLIP | DRAW_CENTER_X | DRAW_CENTER_Y);
    }
    cl_data_fontnum = saved;
}

/* ---- the messages ---- */

static void put(Shown *slot, const WireText *message)
{
    char text[WIRE_TEXT_TEXT_SIZE];

    slot->used = 1;
    slot->start_ms = now_ms();
    slot->until_ms = slot->start_ms + (uint32_t)message->tenths * TENTH_MS;
    slot->message = *message;
    mod_keybindings_text(text, sizeof text, message->text, "");
    font_letters(text, slot->message.text, sizeof slot->message.text);
}

/* Add a message to a list that keeps the newest "count" messages: a full list loses its oldest message. */
static void push(Shown *list, int count, const WireText *message)
{
    int i;

    for (i = 0; i < count; i++)
        if (!list[i].used) {
            put(&list[i], message);
            return;
        }
    memmove(list, list + 1, (size_t)(count - 1) * sizeof *list);
    put(&list[count - 1], message);
}

void scene_text(const WireText *message)
{
    stats.messages++;
    switch (message->kind) {
    case WIRE_TEXT_CLEAR:
        scene_text_clear();
        break;
    case WIRE_TEXT_TITLE:
        put(&title, message);
        break;
    case WIRE_TEXT_SUBTITLE:
        put(&subtitle, message);
        break;
    case WIRE_TEXT_ACTIONBAR:
        put(&actionbar, message);
        break;
    case WIRE_TEXT_TOAST:
        push(toasts, TOAST_MAX, message);
        break;
    default:
        push(feed, FEED_MAX, message);
        break;
    }
}

void scene_text_clear(void)
{
    memset(&title, 0, sizeof title);
    memset(&subtitle, 0, sizeof subtitle);
    memset(&actionbar, 0, sizeof actionbar);
    memset(toasts, 0, sizeof toasts);
    memset(feed, 0, sizeof feed);
}

/* Drop the messages that are over, and close the gaps of a list. */
static int expire_list(Shown *list, int count)
{
    uint32_t now = now_ms();
    int i, kept = 0;

    for (i = 0; i < count; i++) {
        if (list[i].used && (int32_t)(now - list[i].until_ms) >= 0)
            list[i].used = 0;
        if (list[i].used) {
            if (kept != i)
                list[kept] = list[i];
            kept++;
        }
    }
    if (kept < count)
        memset(list + kept, 0, (size_t)(count - kept) * sizeof *list);
    return kept;
}

/* A message fades in and fades out, so it does not jump on the screen. */
static float message_alpha(const Shown *slot)
{
    uint32_t now = now_ms(), since = now - slot->start_ms, until = slot->until_ms - now;
    float alpha = 1.0f;

    if (since < FADE_IN_MS)
        alpha = (float)since / (float)FADE_IN_MS;
    if (until < FADE_OUT_MS && (float)until / (float)FADE_OUT_MS < alpha)
        alpha = (float)until / (float)FADE_OUT_MS;
    return alpha;
}

static int align_of(const WireStyle *style)
{
    return (style->flags >> WIRE_STYLE_ALIGN_SHIFT) & 3;
}

static float align_x(int align)
{
    return align == 1 ? SCREEN_WIDTH * 0.5f : align == 2 ? SCREEN_WIDTH - MARGIN : MARGIN;
}

static void draw_one(const Shown *slot, float size, float x, float y, int align)
{
    if (slot->used)
        scene_text_line(slot->message.text, x, y, size, &slot->message.style, slot->message.color, message_alpha(slot), align);
}

static void draw_list(Shown *list, int count, float size, float first_y)
{
    float y = first_y;
    int i;

    for (i = 0; i < count; i++) {
        if (!list[i].used)
            continue;
        draw_one(&list[i], size, align_x(align_of(&list[i].message.style)), y, align_of(&list[i].message.style));
        y += size * (float)list[i].message.style.size / SIZE_UNIT * LINE_GAP;
    }
}

void scene_text_draw(void)
{
    stats.toasts_active = expire_list(toasts, TOAST_MAX);
    stats.feed_active = expire_list(feed, FEED_MAX);
    if (title.used && (int32_t)(now_ms() - title.until_ms) >= 0)
        title.used = 0;
    if (subtitle.used && (int32_t)(now_ms() - subtitle.until_ms) >= 0)
        subtitle.used = 0;
    if (actionbar.used && (int32_t)(now_ms() - actionbar.until_ms) >= 0)
        actionbar.used = 0;
    stats.title_active = title.used;
    stats.subtitle_active = subtitle.used;
    stats.actionbar_active = actionbar.used;
    /* The title, the subtitle and the action bar sit in the middle of the screen. Their style can not move them. */
    draw_one(&title, TITLE_SIZE, SCREEN_WIDTH * 0.5f, TITLE_Y, 1);
    draw_one(&subtitle, SUBTITLE_SIZE, SCREEN_WIDTH * 0.5f, SUBTITLE_Y, 1);
    draw_one(&actionbar, ACTIONBAR_SIZE, SCREEN_WIDTH * 0.5f, ACTIONBAR_Y, 1);
    draw_list(toasts, TOAST_MAX, LINE_SIZE, TOAST_Y);
    draw_list(feed, FEED_MAX, LINE_SIZE, FEED_Y);
}

const SceneTextStats *scene_text_stats(void)
{
    uint32_t now = now_ms();

    stats.toasts_active = expire_list(toasts, TOAST_MAX);
    stats.feed_active = expire_list(feed, FEED_MAX);
    stats.title_active = title.used && (int32_t)(now - title.until_ms) < 0;
    stats.subtitle_active = subtitle.used && (int32_t)(now - subtitle.until_ms) < 0;
    stats.actionbar_active = actionbar.used && (int32_t)(now - actionbar.until_ms) < 0;
    return &stats;
}
