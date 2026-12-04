/* The game packets of OverRosa slice S2 on the client.
 *
 * A host sends these packets only to a client that set WIRE_ANSWER_GAME_PACKETS in its answer. A vanilla client
 * gets none, and the game code never sees them: the filter takes every datagram of the three types. The filter
 * acts on a packet only when it comes from the address and the port of the server, a session of mods is active,
 * and the reader of wire.c takes it. A sound plays only when its number holds a sound of a mod now, and an icon
 * shows only when its number holds a picture of a mod now. So a packet can never reach a base sound, a base
 * texture or an empty buffer.
 */
#include "setup/game_packets.h"

#include <string.h>

#include "asset_core.h"
#include "system_libs.h"
#include "audio/sound_create.h"
#include "client.h"
#include "packet.h"
#include "render/draw2d.h"
#include "render/text.h"
#include "setup/registry_reload.h"
#include "sr_runtime.h"
#include "wire.h"

/* The bytes of a socket address: the port at 2 and the IPv4 address at 4, both in network order. */
#define ADDRESS_MIN_LENGTH 8
#define TENTH_MS 100u
/* The place of the widgets on the 1024 x 640 screen of the 2D layer: a column in the middle, below the bars of the HUD. */
#define WIDGET_X 512.0f
#define WIDGET_TOP 160.0f
#define WIDGET_STEP 40.0f
#define WIDGET_TEXT_SIZE 16.0f
#define WIDGET_BAR_WIDTH 240.0f
#define WIDGET_BAR_HEIGHT 10.0f
#define WIDGET_ICON_SIZE 32.0f
#define DRAW_CENTER_X 1
#define DRAW_CENTER_Y 4
#define NO_TEXTURE (-1)

typedef struct ShownWidget {
    int used;
    WireWidget widget;
    uint32_t until_ms;
} ShownWidget;

static GamePacketStats stats;
static ShownWidget shown[WIRE_WIDGET_SLOTS];
/* The budget second of the server (WIRE_SOUNDS_PER_SECOND, WIRE_WIDGETS_PER_SECOND). */
static uint32_t budget_start;
static int budget_sounds, budget_widgets;

/* Take one packet of the budget. Return 0 when the second has no room left. */
static int budget_take(int sound)
{
    uint32_t now = SDL_GetTicks();

    if (now - budget_start >= WIRE_BUDGET_MS) {
        budget_start = now;
        budget_sounds = 0;
        budget_widgets = 0;
    }
    if (sound ? budget_sounds >= WIRE_SOUNDS_PER_SECOND : budget_widgets >= WIRE_WIDGETS_PER_SECOND) {
        stats.over_budget++;
        return 0;
    }
    if (sound)
        budget_sounds++;
    else
        budget_widgets++;
    return 1;
}

static int from_server(const void *from, int from_length)
{
    const uint8_t *bytes = from;
    uint32_t ip;
    unsigned port;

    if (from == NULL || from_length < ADDRESS_MIN_LENGTH)
        return 0;
    port = (unsigned)bytes[2] << 8 | bytes[3];
    ip = (uint32_t)bytes[4] << 24 | (uint32_t)bytes[5] << 16 | (uint32_t)bytes[6] << 8 | bytes[7];
    return ip == (uint32_t)sr_data_server.address && port == (unsigned)(uint16_t)sr_data_server.port;
}

static int play(const uint8_t *packet, int length)
{
    WireSound sound;
    vec3 place;

    if (!wire_sound_read(packet, (size_t)length, &sound) || !registry_number_loaded(ASSET_KIND_SOUND, sound.sound) ||
        !budget_take(1))
        return 0;
    if (sound.at_place) {
        place.x = sound.place[0];
        place.y = sound.place[1];
        place.z = sound.place[2];
    } else {
        place = cl_data_audio_camera.pos;
    }
    /* createsound has its own limits: the range, the number of sources and the copies of one sound. */
    createsound(sound.sound, &place, NULL, sound.gain, sound.pitch);
    stats.sounds++;
    stats.last_sound = sound.sound;
    return 1;
}

static int show(const uint8_t *packet, int length)
{
    WireWidget widget;
    ShownWidget *slot;

    if (!wire_widget_read(packet, (size_t)length, &widget))
        return 0;
    if ((widget.kind == WIRE_WIDGET_ICON && !registry_number_loaded(ASSET_KIND_TEXTURE, widget.value)) || !budget_take(0))
        return 0;
    slot = &shown[widget.slot];
    slot->used = widget.kind != WIRE_WIDGET_CLEAR;
    slot->widget = widget;
    slot->until_ms = SDL_GetTicks() + widget.tenths * TENTH_MS;
    stats.widgets++;
    stats.last_widget_kind = widget.kind;
    stats.last_widget_value = widget.value;
    return 1;
}

static int filter(uintptr_t socket, const uint8_t *packet, int length, const void *from, int from_length)
{
    int type = length > 0 ? wire_type(packet, (size_t)length) : -1, used = 0;

    (void)socket;
    if (type != WIRE_TYPE_SOUND_AT && type != WIRE_TYPE_SOUND_TO && type != WIRE_TYPE_WIDGET)
        return 0;
    stats.received++;
    if (from_server(from, from_length) && asset_core_session_active())
        used = type == WIRE_TYPE_WIDGET ? show(packet, length) : play(packet, length);
    if (!used)
        stats.ignored++;
    /* The game ignores these types too, so it never needs to see one. */
    return 1;
}

void game_packets_install(void)
{
    sr_packet_filter = filter;
}

/* The widgets of a server go away with its session, and when their time is over. */
static void expire(void)
{
    uint32_t now = SDL_GetTicks();
    int session = asset_core_session_active(), i;

    for (i = 0; i < WIRE_WIDGET_SLOTS; i++)
        if (shown[i].used && (!session || (int32_t)(now - shown[i].until_ms) >= 0))
            shown[i].used = 0;
}

int game_packets_widget_count(void)
{
    int count = 0, i;

    expire();
    for (i = 0; i < WIRE_WIDGET_SLOTS; i++)
        count += shown[i].used;
    return count;
}

void game_packets_draw(void)
{
    int i;

    expire();
    for (i = 0; i < WIRE_WIDGET_SLOTS; i++) {
        const WireWidget *widget = &shown[i].widget;
        float y = WIDGET_TOP + WIDGET_STEP * (float)i;

        if (!shown[i].used)
            continue;
        if (widget->kind == WIRE_WIDGET_BAR) {
            float full = WIDGET_BAR_WIDTH * (float)widget->value / (float)WIRE_WIDGET_BAR_MAX;
            float left = WIDGET_X - WIDGET_BAR_WIDTH * 0.5f;

            drawbitmap(NO_TEXTURE, left, y + WIDGET_TEXT_SIZE, WIDGET_BAR_WIDTH, WIDGET_BAR_HEIGHT, 0, 0.0f, 0.0f, 0.0f, 0.5f);
            drawbitmap(NO_TEXTURE, left, y + WIDGET_TEXT_SIZE, full, WIDGET_BAR_HEIGHT, 0, 1.0f, 1.0f, 1.0f, 0.8f);
        } else if (widget->kind == WIRE_WIDGET_ICON) {
            /* The picture can go with its mod while the widget is on the screen. */
            if (!registry_number_loaded(ASSET_KIND_TEXTURE, widget->value))
                continue;
            drawbitmap(widget->value, WIDGET_X - WIDGET_ICON_SIZE, y, WIDGET_ICON_SIZE, WIDGET_ICON_SIZE, DRAW_CENTER_Y,
                       1.0f, 1.0f, 1.0f, 1.0f);
            if (widget->text[0] != 0)
                drawtext("/s", WIDGET_X + 4.0f, y, WIDGET_TEXT_SIZE, DRAW_CENTER_Y, 1.0f, 1.0f, 1.0f, 1.0f, widget->text);
            continue;
        }
        /* The text goes in as an argument, so a "/" in it is never read as a format. */
        if (widget->text[0] != 0)
            drawtext("/s", WIDGET_X, y, WIDGET_TEXT_SIZE, DRAW_CENTER_X, 1.0f, 1.0f, 1.0f, 1.0f, widget->text);
    }
}

const GamePacketStats *game_packets_stats(void)
{
    return &stats;
}
