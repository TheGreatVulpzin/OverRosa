/* The game packets of OverRosa slice S2 on the client.
 *
 * A host sends these packets only to a client that set WIRE_ANSWER_GAME_PACKETS in its answer. A vanilla client
 * gets none, and the game code never sees them: the filter takes every datagram with an event or a state type. The filter
 * acts on a packet only when it comes from the address and the port of the server, a session of mods is active, the packet has the
 * token of the session, and the reader of wire.c takes it. A sound plays only when its number holds a sound of a mod now, and an icon
 * shows only when its number holds a picture of a mod now. So a packet can never reach a base sound, a base
 * texture or an empty buffer.
 */
#include "setup/game_packets.h"

#include <string.h>

#include "input/mod_keybindings.h"
#include "asset_core.h"
#include "budget.h"
#include "system_libs.h"
#include "audio/sound_create.h"
#include "client.h"
#include "packet.h"
#include "render/draw2d.h"
#include "render/font_letters.h"
#include "render/text.h"
#include "setup/registry_reload.h"
#include "setup/scene_packets.h"
#include "setup/scene_text.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "wire.h"

/* The bytes of a socket address: the port at 2 and the IPv4 address at 4, both in network order. */
#define ADDRESS_MIN_LENGTH 8
#define TENTH_MS 100u
/* The place of the widgets on the 1024 x 640 screen of the 2D layer: a column in the middle, below the bars of the HUD. */
#define WIDGET_X 512.0f
#define WIDGET_TOP 160.0f
#define WIDGET_STEP 40.0f
#define WIDGET_LOW 480.0f /* the last slot: above the action bar, away from the middle where the player aims */
#define WIDGET_TEXT_SIZE 16.0f
#define WIDGET_BAR_WIDTH 240.0f
#define WIDGET_BAR_HEIGHT 10.0f
#define WIDGET_ICON_SIZE 32.0f
#define DRAW_CENTER_X 1
#define DRAW_CENTER_Y 4
#define NO_TEXTURE (-1)

typedef struct ShownWidget {
    int used;
    int of_server; /* 1: it goes away with the session. The local game has no session */
    WireWidget widget;
    uint32_t start_ms, until_ms;
} ShownWidget;

static GamePacketStats stats;
static ShownWidget shown[WIRE_WIDGET_SLOTS];
/* One token bucket for each class of packets of the server (common/budget.h). */
static Budget budgets[6];

typedef enum BudgetClass { BUDGET_SOUND, BUDGET_WIDGET, BUDGET_EFFECT, BUDGET_SCENE, BUDGET_TAG, BUDGET_TEXT } BudgetClass;

/* Take one packet of the budget. Return 0 when the bucket of the class is empty. */
static int budget_take(BudgetClass class)
{
    /* The clock of the game is 32 bits and wraps. The bucket gets a 64 bit clock that adds each step. */
    static uint32_t last_ticks;
    static uint64_t clock_ms;
    uint32_t ticks = SDL_GetTicks();
    unsigned rate, burst;

    clock_ms += (uint32_t)(ticks - last_ticks);
    last_ticks = ticks;

    switch (class) {
    case BUDGET_SOUND: rate = burst = WIRE_SOUNDS_PER_SECOND; break;
    case BUDGET_WIDGET: rate = burst = WIRE_WIDGETS_PER_SECOND; break;
    case BUDGET_EFFECT: rate = burst = WIRE_EFFECTS_PER_SECOND; break;
    case BUDGET_TAG: rate = burst = WIRE_TAGS_PER_SECOND; break;
    case BUDGET_TEXT: rate = burst = WIRE_TEXTS_PER_SECOND; break;
    default: rate = WIRE_SCENE_PER_SECOND; burst = WIRE_SCENE_BURST; break;
    }
    if (!budget_bucket_take(&budgets[class], clock_ms, rate, burst)) {
        stats.over_budget++;
        return 0;
    }
    return 1;
}

/* The token of the session (wire_session_token). With no session every packet is refused. */
static int has_session;
static uint8_t token[WIRE_TOKEN_SIZE];

/* The sequence of the last packet that the client applied for each key of a state, so a state that comes again or comes late never takes the place
 * of a newer one and never starts its time again. The packet has the low 16 bits. The client makes 32 bits from the newest number of the session:
 * a packet is never 32768 numbers late, because the host stops after 60 seconds and makes at most 300 states in a second. */
enum {
    APPLIED_WORLD = WIRE_LOOK_ENTITY_COUNT * WIRE_LOOK_INDEX_MAX,
    APPLIED_MARKER = APPLIED_WORLD + WIRE_WORLD_PART_COUNT,
    APPLIED_TAG = APPLIED_MARKER + WIRE_MARKER_SLOTS,
    APPLIED_STATUS = APPLIED_TAG + WIRE_TAG_SLOTS,
    APPLIED_SHOP = APPLIED_STATUS + WIRE_STATUS_SLOTS,
    APPLIED_TEAM = APPLIED_SHOP + WIRE_SHOP_PARTS,
    APPLIED_MISSION = APPLIED_TEAM + WIRE_TEAM_PARTS * WIRE_TEAMS,
    APPLIED_ENTITY_STATE = APPLIED_MISSION + WIRE_MISSION_SLOTS,
    APPLIED_COUNT = APPLIED_ENTITY_STATE + WIRE_LOOK_ENTITY_COUNT * WIRE_LOOK_INDEX_MAX
};
static uint32_t applied[APPLIED_COUNT];
static uint32_t newest;

/* The place of a key in the table, or -1 for a key outside it. A tag show has none: the scene keeps its sequence for each slot. */
static int applied_place(const WireStateKey *key)
{
    switch (key->type) {
    case WIRE_TYPE_APPEARANCE:
        return key->entity < WIRE_LOOK_ENTITY_COUNT && key->index < WIRE_LOOK_INDEX_MAX ? key->entity * WIRE_LOOK_INDEX_MAX + key->index : -1;
    case WIRE_TYPE_WORLD:
        return key->index < WIRE_WORLD_PART_COUNT ? APPLIED_WORLD + key->index : -1;
    case WIRE_TYPE_MARKER:
        return key->index < WIRE_MARKER_SLOTS ? APPLIED_MARKER + key->index : -1;
    case WIRE_TYPE_STATUS:
        return key->index < WIRE_STATUS_SLOTS ? APPLIED_STATUS + key->index : -1;
    case WIRE_TYPE_SHOP:
        return key->index < WIRE_SHOP_PARTS ? APPLIED_SHOP + key->index : -1;
    case WIRE_TYPE_TEAM:
        return key->entity < WIRE_TEAM_PARTS && key->index < WIRE_TEAMS ? APPLIED_TEAM + key->entity * WIRE_TEAMS + key->index : -1;
    case WIRE_TYPE_MISSION:
        return key->index < WIRE_MISSION_SLOTS ? APPLIED_MISSION + key->index : -1;
    case WIRE_TYPE_ENTITY_STATE:
        return key->entity < WIRE_LOOK_ENTITY_COUNT && key->index < WIRE_LOOK_INDEX_MAX ?
                   APPLIED_ENTITY_STATE + key->entity * WIRE_LOOK_INDEX_MAX + key->index : -1;
    case WIRE_TYPE_TAG:
        return key->index < WIRE_TAG_SLOTS ? APPLIED_TAG + key->index : -1;
    default:
        return -1;
    }
}

/* The ack of the states (WIRE_TYPE_STATE_ACK). The client keeps the key and the sequence number of each state that it applied, and sends them in
 * one packet at the end of the frame, so a burst of states costs one packet. A newer state with the same key replaces the older entry. The
 * socket and the address of the server are the ones of the last state packet. */
static WireStateAcks acks;
static uintptr_t ack_socket;
static uint8_t ack_to[32];
static int ack_to_length;

static void ack_flush(void)
{
    uint8_t packet[WIRE_PACKET_MAX];
    WireStamp stamp;
    size_t length;

    if (acks.count == 0)
        return;
    memset(&stamp, 0, sizeof stamp);
    stamp.token = token;
    length = wire_state_ack_write(packet, sizeof packet, &acks);
    if (length > 0)
        length = wire_stamp(packet, sizeof packet, length, &stamp);
    if (length > 0 && os_sendto(ack_socket, (const char *)packet, (int)length, 0, ack_to, ack_to_length) == (int)length) {
        stats.acks_sent++;
        stats.states_acked += (uint32_t)acks.count;
    }
    memset(&acks, 0, sizeof acks);
}

static void ack_queue(uintptr_t socket, const WireStateKey *key, uint16_t sequence, const void *from, int from_length)
{
    int i;

    if (from_length <= 0 || from_length > (int)sizeof ack_to)
        return;
    memcpy(ack_to, from, (size_t)from_length);
    ack_to_length = from_length;
    ack_socket = socket;
    for (i = 0; i < acks.count; i++)
        /* The host keeps only the newest state of a key, but every tag show. */
        if (memcmp(&acks.entry[i].key, key, sizeof *key) == 0 && key->type != WIRE_TYPE_TAG_SHOW) {
            acks.entry[i].sequence = sequence;
            return;
        }
    if (acks.count == WIRE_STATE_ACK_MAX)
        ack_flush();
    acks.entry[acks.count].key = *key;
    acks.entry[acks.count].sequence = sequence;
    acks.count++;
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
        !budget_take(BUDGET_SOUND))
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

void game_packets_widget(const WireWidget *widget)
{
    ShownWidget *slot = &shown[widget->slot];
    char text[WIRE_WIDGET_TEXT_SIZE];

    slot->used = widget->kind != WIRE_WIDGET_CLEAR;
    slot->of_server = 0;
    slot->widget = *widget;
    mod_keybindings_text(text, sizeof text, widget->text, "");
    font_letters(text, slot->widget.text, sizeof slot->widget.text);
    slot->start_ms = SDL_GetTicks();
    slot->until_ms = slot->start_ms + widget->tenths * TENTH_MS;
}

static int show(const uint8_t *packet, int length)
{
    WireWidget widget;

    if (!wire_widget_read(packet, (size_t)length, &widget))
        return 0;
    if ((widget.kind == WIRE_WIDGET_ICON && !registry_number_loaded(ASSET_KIND_TEXTURE, widget.value)) || !budget_take(BUDGET_WIDGET))
        return 0;
    game_packets_widget(&widget);
    shown[widget.slot].of_server = 1;
    stats.widgets++;
    stats.last_widget_kind = widget.kind;
    stats.last_widget_value = widget.value;
    return 1;
}

/* The scene packets (slice S2b). A model, a picture or a color of a file that is not loaded is ignored, as an icon is. */
static int scene(int type, const uint8_t *packet, int length, const SceneStamp *stamp)
{
    WireEffect effect;
    WireCamera camera;
    WireWorld world;
    WireMarker marker;
    WireStatus status;
    WireShop shop;
    WireTeam team;
    WireMission mission;
    WireEntityState state;
    WireTag tag;
    WireTagShow tag_show;
    WireText text;
    WireAppearance appearance;
    size_t size = (size_t)length;

    switch (type) {
    case WIRE_TYPE_EFFECT:
        if (!wire_effect_read(packet, size, &effect) ||
            (effect.texture != 0 && !registry_number_loaded(ASSET_KIND_TEXTURE, effect.texture)) || !budget_take(BUDGET_EFFECT))
            return 0;
        scene_effect(&effect, stamp);
        return 1;
    case WIRE_TYPE_APPEARANCE:
        if (!wire_appearance_read(packet, size, &appearance) ||
            (appearance.model != 0 && !registry_number_loaded(ASSET_KIND_MODEL, appearance.model)) ||
            (appearance.texture != 0 && !registry_number_loaded(ASSET_KIND_TEXTURE, appearance.texture)) || !budget_take(BUDGET_SCENE))
            return 0;
        scene_appearance(&appearance, stamp);
        return 1;
    case WIRE_TYPE_CAMERA:
        if (!wire_camera_read(packet, size, &camera) || !budget_take(BUDGET_SCENE))
            return 0;
        scene_camera(&camera);
        return 1;
    case WIRE_TYPE_WORLD:
        if (!wire_world_read(packet, size, &world) || !budget_take(BUDGET_SCENE))
            return 0;
        scene_world(&world);
        return 1;
    case WIRE_TYPE_STATUS:
        if (!wire_status_read(packet, size, &status) || !budget_take(BUDGET_SCENE))
            return 0;
        scene_status(&status);
        return 1;
    case WIRE_TYPE_SHOP:
        if (!wire_shop_read(packet, size, &shop) || !budget_take(BUDGET_SCENE))
            return 0;
        scene_shop(&shop);
        return 1;
    case WIRE_TYPE_TEAM:
        if (!wire_team_read(packet, size, &team) || !budget_take(BUDGET_SCENE))
            return 0;
        scene_team(&team);
        return 1;
    case WIRE_TYPE_MISSION:
        if (!wire_mission_read(packet, size, &mission) || !budget_take(BUDGET_SCENE))
            return 0;
        scene_mission(&mission);
        return 1;
    case WIRE_TYPE_ENTITY_STATE:
        if (!wire_entity_state_read(packet, size, &state) || !budget_take(BUDGET_SCENE))
            return 0;
        scene_entity_state(&state, stamp);
        return 1;
    case WIRE_TYPE_TAG:
        if (!wire_tag_read(packet, size, &tag) || !budget_take(BUDGET_TAG))
            return 0;
        scene_tag(&tag, stamp);
        return 1;
    case WIRE_TYPE_TAG_SHOW:
        if (!wire_tag_show_read(packet, size, &tag_show) || !budget_take(BUDGET_TAG))
            return 0;
        scene_tag_show(&tag_show, stamp);
        return 1;
    case WIRE_TYPE_TEXT:
        if (!wire_text_read(packet, size, &text) || !budget_take(BUDGET_TEXT))
            return 0;
        scene_text(&text);
        return 1;
    default:
        if (!wire_marker_read(packet, size, &marker) || !budget_take(BUDGET_SCENE))
            return 0;
        scene_marker(&marker);
        return 1;
    }
}

/* A state packet: apply it when it is newer than the one of the same key. Confirm it when it is applied, now or before. One that the client could
 * not apply (the budget, a file that is not loaded) gets no ack, so the host sends it again. */
static int state(int type, const uint8_t *packet, int length, const WireItems *items, uintptr_t socket, const void *from, int from_length)
{
    WireStateKey key;
    SceneStamp stamp;
    unsigned tenths;
    int place;

    if (!wire_state_info(packet, (size_t)length, &key, &tenths))
        return 0;
    memset(&stamp, 0, sizeof stamp);
    stamp.has_point = items->has_point;
    stamp.point = items->point;
    if (!items->has_sequence) {
        /* The host sends this state once, so the last one to come is the one that counts. */
        stamp.sequence = newest;
        return scene(type, packet, length, &stamp);
    }
    stamp.sequence = newest + (uint32_t)(int32_t)(int16_t)(uint16_t)(items->sequence - (uint16_t)newest);
    place = applied_place(&key);
    if (place >= 0 && applied[place] != 0 && (int32_t)(stamp.sequence - applied[place]) <= 0) {
        stats.repeated++;
        if (stamp.sequence == applied[place])
            ack_queue(socket, &key, items->sequence, from, from_length);
        return 1;
    }
    if (!scene(type, packet, length, &stamp))
        return 0;
    if ((int32_t)(stamp.sequence - newest) > 0)
        newest = stamp.sequence;
    if (place >= 0)
        applied[place] = stamp.sequence;
    ack_queue(socket, &key, items->sequence, from, from_length);
    return 1;
}

static int filter(uintptr_t socket, const uint8_t *packet, int length, const void *from, int from_length)
{
    int type = length > 0 ? wire_type(packet, (size_t)length) : -1, used = 0;
    WireItems items;

    if (type < 0 || !WIRE_TYPE_IS_SCENE(type))
        return 0;
    stats.received++;
    if (from_server(from, from_length) && asset_core_session_active() && has_session && wire_packet_items(packet, (size_t)length, &items) &&
        items.has_token && memcmp(items.token, token, sizeof token) == 0) {
        if (type == WIRE_TYPE_SOUND)
            used = play(packet, length);
        else if (type == WIRE_TYPE_WIDGET)
            used = show(packet, length);
        else if (WIRE_TYPE_IS_STATE(type))
            used = state(type, packet, length, &items, socket, from, from_length);
        else {
            SceneStamp stamp = {0};

            stamp.has_point = items.has_point;
            stamp.point = items.point;
            used = scene(type, packet, length, &stamp);
        }
    }
    if (!used)
        stats.ignored++;
    /* The game ignores these types too, so it never needs to see one. */
    return 1;
}

void game_packets_install(void)
{
    sr_packet_filter = filter;
}

void game_packets_session(const uint8_t *session)
{
    has_session = session != NULL;
    memset(token, 0, sizeof token);
    if (session != NULL)
        memcpy(token, wire_session_token(session), sizeof token);
    memset(applied, 0, sizeof applied);
    newest = 0;
    memset(&acks, 0, sizeof acks);
    memset(shown, 0, sizeof shown);
    scene_clear_all();
}

/* The widgets of a server go away with its session, and when their time is over. */
static void expire(void)
{
    uint32_t now = SDL_GetTicks();
    int session = asset_core_session_active(), i;

    for (i = 0; i < WIRE_WIDGET_SLOTS; i++)
        if (shown[i].used && ((shown[i].of_server && !session) || (int32_t)(now - shown[i].until_ms) >= 0))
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

    ack_flush();
    scene_draw();
    expire();
    for (i = 0; i < WIRE_WIDGET_SLOTS; i++) {
        const WireWidget *widget = &shown[i].widget;
        float y = i == WIRE_WIDGET_SLOTS - 1 ? WIDGET_LOW : WIDGET_TOP + WIDGET_STEP * (float)i;

        if (!shown[i].used)
            continue;
        if (widget->kind == WIRE_WIDGET_BAR) {
            float part = (float)(SDL_GetTicks() - shown[i].start_ms) / (float)(shown[i].until_ms - shown[i].start_ms);
            float value = (float)widget->value + (widget->moves ? ((float)widget->end - (float)widget->value) * part : 0.0f);
            float full = WIDGET_BAR_WIDTH * value / (float)WIRE_WIDGET_BAR_MAX;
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
