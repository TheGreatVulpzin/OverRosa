#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "actions.h"
#include "shops.h"
#include "map_places.h"
#include "placements.h"
#include "locations.h"
#include "asset_registry.h"
#include "assets.h"
#include "overrosa_server.h"
#include "host.h"
#include "host_net.h"
#include "mod_message.h"
#include "body_mods.h"
#include "action_show.h"
#include "effect_mods.h"
#include "mission_mods.h"
#include "prop_mods.h"
#include "vehicle_mods.h"
#include "input_mods.h"
#include "item_mods.h"
#include "packet.h"
#include "sha256.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "server.h"
#include "vectors.h"
#include "teams.h"
#include "entity_states.h"

#define MODS_FOLDER "overrosa\\mods"
#define MOTD_FILE "overrosa\\motd.txt"
#define ICON_FILE "overrosa\\icon.png"
#define POLICY_FILE "overrosa\\host.ini"
#define OPTIONS_FILE "overrosa\\" MOD_OPTIONS_FILE
#define MOTD_MAX 256
#define POLICY_MAX 2048
/* The watcher looks at the folder every second. A change counts when two looks in a row see the same state,
 * so the host never reads a mod that the owner is still copying. */
#define WATCH_STEP_MS 250
#define WATCH_STEPS 4
#define STOP_WAIT_MS 5000
/* The welcome of host.ini goes to a client this long after its first input packet (game type 4, docs/game-protocol.md),
 * so the client is in the game and not on the consent screen or in the server list. */
#define WELCOME_DELAY_MS 2000
#define GAME_TYPE_INPUT 4
#define WELCOME_PEERS 256
#define WELCOME_TENTHS 80
#define WELCOME_SLOT_MESSAGE 0
#define WELCOME_SLOT_ICON 1

/* What the server does with a client. The file overrosa/host.ini sets it. */
typedef struct Policy {
    HostDecision overrosa;
    HostDecision vanilla;
    char refusal[HOST_REASON_SIZE];
    /* The limits of the HTTP connections (0 is the default of host_net.h). */
    int connections;
    int per_ip;
    /* The welcome (slice S2): a sound, a message and an icon for each client that reads the game packets. An
     * empty text means none. The keys are "<mod id>:<name>". */
    char welcome_sound[ASSET_REGISTRY_KEY_SIZE];
    char welcome_message[WIRE_WIDGET_TEXT_SIZE];
    char welcome_icon[ASSET_REGISTRY_KEY_SIZE];
    /* 1: the welcome also shows the scene packets of slice S2b once (a demo of the calls for a mod author). */
    int welcome_scene;
    int allow_unsafe_limits; /* HostConfig */
} Policy;

/* A client that sent game packets, and if it got the welcome. */
typedef struct WelcomePeer {
    int used;
    HostAddress address;
    uint64_t first_ms;
    int done;
} WelcomePeer;

static Host *g_host;
static CRITICAL_SECTION g_lock;
static int g_lock_ready;
static SOCKET g_tcp = INVALID_SOCKET;
static HostNetPool *g_pool;
static HANDLE g_thread;
static HANDLE g_watcher;
static volatile LONG g_stop;
static HostConfig g_config;
static Policy g_policy;
static int g_policy_ready; /* 1: overrosa_server_prepare_world read it */
/* The hash of the world files that the game loaded at start (host_catalog_world_hash). Empty when no mod was read. */
static char g_world_hash[65];
/* The hash of the records that the game loaded, with the keys of the server. A client does not get those keys, so the hash above misses them. */
static char g_records_hash[65];
/* 1 when a mod brings map files. Only a client with OverRosa that can load maps may join such a server. */
static int g_world_mods;
/* 1 when the folder of the mods has a library and nothing that uses it. The package of the server brings one, and that alone must not start the host. */
static int g_only_libraries;
/* The socket of the game, from the last datagram. The packets that no datagram asks for go out through it. */
static uintptr_t g_socket;
static int g_has_socket;
static WelcomePeer g_welcome[WELCOME_PEERS];
static int g_welcome_next;

/* Every call into the module goes through this lock: the game thread gives the packets, and the HTTP threads
 * give the requests. */
static void lock_module(void *user)
{
    (void)user;
    EnterCriticalSection(&g_lock);
}

static void unlock_module(void *user)
{
    (void)user;
    LeaveCriticalSection(&g_lock);
}

/* ---- the policy ---- */

static void policy_default(Policy *policy)
{
    policy->overrosa = HOST_ACCEPT;
    policy->vanilla = HOST_ACCEPT;
    policy->connections = 0;
    policy->per_ip = 0;
    policy->welcome_sound[0] = 0;
    policy->welcome_message[0] = 0;
    policy->welcome_icon[0] = 0;
    policy->welcome_scene = 0;
    policy->allow_unsafe_limits = 0;
    snprintf(policy->refusal, sizeof policy->refusal, "This server does not take this client.");
}

static int word_is(const char *text, const char *word)
{
    return _stricmp(text, word) == 0;
}

/* A text of a welcome: printable ASCII that fits the field. */
static int welcome_text_ok(const char *value, size_t size)
{
    size_t i, length = strlen(value);

    if (length >= size)
        return 0;
    for (i = 0; i < length; i++)
        if ((unsigned char)value[i] < ' ' || (unsigned char)value[i] > '~')
            return 0;
    return 1;
}

/* A wrong value in host.ini. */
static void policy_value(const char *key, const char *value, const char *expected)
{
    char problem[MESSAGE_SIZE];

    message_value(problem, sizeof problem, key, value, expected);
    sv_log("OverRosa: " POLICY_FILE ": %s, using the default", problem);
}

/* Read host.ini. A line is key=value. The keys are "overrosa" (accept, ignore or refuse: what a client with
 * OverRosa gets), "vanilla" (accept or refuse: what a client without OverRosa gets) and "refusal" (the text that a
 * refused client sees). The keys "welcome_sound", "welcome_message" and "welcome_icon" give the welcome of slice S2.
 * "allow_unsafe_limits" (true or false) takes a mod with unsafe_limits=true.
 * A line that the reader does not know is left out with a line in the log. A missing
 * file means the default: accept every client. */
static void policy_read(Policy *policy)
{
    static const char *const names[] = {"overrosa", "vanilla", "connections", "connections_per_ip", "welcome_sound", "welcome_message",
                                        "welcome_icon", "welcome_scene", "refusal", "allow_unsafe_limits"};
    char text[POLICY_MAX + 1], problem[MESSAGE_SIZE], *line, *next;
    FILE *file = fopen(POLICY_FILE, "rb");
    size_t got;

    policy_default(policy);
    if (file == NULL)
        return;
    got = fread(text, 1, POLICY_MAX, file);
    fclose(file);
    text[got] = 0;
    for (line = text; line != NULL && *line != 0; line = next) {
        char *equal, *key, *value, *end;

        next = strchr(line, '\n');
        if (next != NULL)
            *next++ = 0;
        key = line;
        while (*key == ' ' || *key == '\t')
            key++;
        if (*key == 0 || *key == '\r' || *key == '#' || *key == ';')
            continue;
        equal = strchr(key, '=');
        if (equal == NULL) {
            message_invalid(problem, sizeof problem, "line", key, MESSAGE_EXPECT_LINE);
            sv_log("OverRosa: " POLICY_FILE ": %s, ignored", problem);
            continue;
        }
        *equal = 0;
        value = equal + 1;
        while (*value == ' ' || *value == '\t')
            value++;
        end = value + strlen(value);
        while (end > value && (end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t'))
            *--end = 0;
        end = key + strlen(key);
        while (end > key && (end[-1] == ' ' || end[-1] == '\t'))
            *--end = 0;
        if (word_is(key, "overrosa")) {
            if (word_is(value, "accept"))
                policy->overrosa = HOST_ACCEPT;
            else if (word_is(value, "ignore"))
                policy->overrosa = HOST_IGNORE;
            else if (word_is(value, "refuse"))
                policy->overrosa = HOST_REFUSE;
            else
                policy_value(key, value, "accept, ignore or refuse");
        } else if (word_is(key, "vanilla")) {
            if (word_is(value, "accept"))
                policy->vanilla = HOST_ACCEPT;
            else if (word_is(value, "refuse"))
                policy->vanilla = HOST_REFUSE;
            else
                policy_value(key, value, "accept or refuse");
        } else if (word_is(key, "connections") || word_is(key, "connections_per_ip")) {
            int number = atoi(value);
            int *field = word_is(key, "connections") ? &policy->connections : &policy->per_ip;

            if (number >= 1 && number <= HOST_NET_SLOTS)
                *field = number;
            else {
                message_range(problem, sizeof problem, 1, HOST_NET_SLOTS, 1);
                policy_value(key, value, problem);
            }
        } else if (word_is(key, "welcome_sound") || word_is(key, "welcome_message") || word_is(key, "welcome_icon")) {
            char *field = word_is(key, "welcome_sound")     ? policy->welcome_sound
                          : word_is(key, "welcome_message") ? policy->welcome_message
                                                            : policy->welcome_icon;
            size_t size = word_is(key, "welcome_message") ? sizeof policy->welcome_message : sizeof policy->welcome_sound;

            if (welcome_text_ok(value, size))
                strcpy(field, value);
            else {
                message_text(problem, sizeof problem, (int)size - 1);
                policy_value(key, value, problem);
            }
        } else if (word_is(key, "welcome_scene")) {
            policy->welcome_scene = atoi(value) != 0;
        } else if (word_is(key, "allow_unsafe_limits")) {
            if (mod_bool(value) >= 0)
                policy->allow_unsafe_limits = mod_bool(value);
            else
                policy_value(key, value, MESSAGE_EXPECT_BOOL);
        } else if (word_is(key, "refusal")) {
            if (value[0] != 0 && strlen(value) < sizeof policy->refusal && host_text_ok(value))
                strcpy(policy->refusal, value);
            else {
                snprintf(problem, sizeof problem, "1 to %d bytes of UTF-8 text", (int)sizeof policy->refusal - 1);
                policy_value(key, value, problem);
            }
        } else {
            MessageMatch match;
            size_t k;

            message_match_start(&match, key);
            for (k = 0; k < sizeof names / sizeof names[0]; k++)
                message_match_add(&match, names[k]);
            message_name(problem, sizeof problem, "unknown key", key, &match);
            sv_log("OverRosa: " POLICY_FILE ": %s", problem);
        }
    }
}

/* The module asks this once for each client, with the lock held. */
static HostDecision policy(void *user, const HostClient *client, char reason[HOST_REASON_SIZE])
{
    HostDecision decision = client->overrosa ? g_policy.overrosa : g_policy.vanilla;
    int needs_maps = g_world_mods && (!client->overrosa || !client->can_load_maps);

    (void)user;
    if (needs_maps)
        decision = HOST_REFUSE;
    sv_log("OverRosa: %s client %u.%u.%u.%u:%u -> %s", client->overrosa ? "OverRosa" : "vanilla",
           client->address.ip[0], client->address.ip[1], client->address.ip[2], client->address.ip[3],
           (unsigned)client->address.port,
           decision == HOST_ACCEPT ? "accept" : decision == HOST_IGNORE ? "ignore" : "refuse");
    snprintf(reason, HOST_REASON_SIZE, "%s",
             needs_maps ? "This server has its own map. Join with the OverRosa client." : g_policy.refusal);
    return decision;
}

/* ---- the packets ---- */

static int same_peer(const HostAddress *a, const HostAddress *b)
{
    return a->port == b->port && a->ip_length == b->ip_length && memcmp(a->ip, b->ip, a->ip_length) == 0;
}

/* The address of a connection. The game keeps it as a number in the order of the host, the host library as the bytes of the network. */
static HostAddress peer_address(uint32_t ip, int port)
{
    HostAddress peer;

    memset(&peer, 0, sizeof peer);
    peer.ip[0] = (uint8_t)(ip >> 24);
    peer.ip[1] = (uint8_t)(ip >> 16);
    peer.ip[2] = (uint8_t)(ip >> 8);
    peer.ip[3] = (uint8_t)ip;
    peer.ip_length = 4;
    peer.port = (uint16_t)port;
    return peer;
}

/* The version of the protocol of the peer of a connection of the game (net/packet.h, sr_peer_api). */
static int peer_api(uint32_t ip, int port)
{
    const HostAddress peer = peer_address(ip, port);
    int api;

    if (g_host == NULL)
        return 0;
    lock_module(NULL);
    api = host_peer_api(g_host, &peer);
    unlock_module(NULL);
    return api;
}

/* The scene packets of slice S2b for the welcome: each call makes a packet, and the module sends it. The demo uses only
 * values that cannot hurt: a short tint, a short shake, an hour, a few sparks, two markers and a look. Return the number
 * of packets sent. */
static int welcome_scene(uintptr_t socket, const HostAddress *peer, const void *from, int from_length, uint64_t now_ms)
{
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    size_t length[12];
    HostEffect effect = {"overrosa:sparks", 0, 0, {0.0f, 3.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 8, 1.0f, NULL};
    HostEffect picture = {"overrosa:smoke", 0, 0, {0.0f, 3.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 6, 1.0f, NULL};
    HostStyle styled = {0, 16, WIRE_STYLE_SHADOW | WIRE_STYLE_OUTLINE | WIRE_STYLE_BOB, 255, 0};
    HostStyle boxed = {1, 24, WIRE_STYLE_BOX | (1 << WIRE_STYLE_ALIGN_SHIFT), 255, 160};
    HostTag tag = {WIRE_TAG_PLACE, 0, 0, 100, {0.0f, 4.0f, 0.0f}, {255, 255, 255}, &styled, 0, 0, 0, 5, 0, "Welcome tag"};
    HostText title = {WIRE_TEXT_TITLE, 40, {255, 220, 80}, &styled, "Welcome"};
    HostText toast = {WIRE_TEXT_TOAST, 40, {255, 255, 255}, &boxed, "Tags and texts: a\xc3\xa7\xc3\xa3o, voc\xc3\xaa"};
    HostWorld tint = {WIRE_WORLD_TINT, 0, 60, 0.0f, {40, 80, 255, 60}};
    HostWorld sky = {WIRE_WORLD_HOUR, 0, 600, 6.0f, {0, 0, 0, 0}};
    HostCamera camera = {WIRE_CAMERA_SHAKE, 0.3f, 10, {0, 0, 0}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    HostMarker mark = {WIRE_MARKER_PLACE, 0, 100, {0.0f, 3.0f, 0.0f}, {255, 255, 0}, "Welcome"};
    HostMarker arrow = {WIRE_MARKER_ARROW, 1, 100, {0.0f, 3.0f, 0.0f}, {255, 128, 0}, "Go here"};
    HostAppearance look;
    int sent = 0, i;

    memset(&look, 0, sizeof look);
    look.entity = WIRE_LOOK_ITEM;
    memset(length, 0, sizeof length);
    for (i = 0; i < 12; i++) {
        switch (i) {
        case 0: length[i] = host_show_effect(g_host, peer, &effect, now_ms, packet); break;
        case 1: length[i] = host_set_world(g_host, peer, &tint, now_ms, packet); break;
        case 2: length[i] = host_set_world(g_host, peer, &sky, now_ms, packet); break;
        case 3: length[i] = host_set_camera(g_host, peer, &camera, now_ms, packet); break;
        case 4: length[i] = host_set_marker(g_host, peer, &mark, now_ms, packet); break;
        case 5: length[i] = host_set_marker(g_host, peer, &arrow, now_ms, packet); break;
        case 6:
            look.texture = g_policy.welcome_icon[0] != 0 ? g_policy.welcome_icon : NULL;
            length[i] = look.texture != NULL ? host_set_appearance(g_host, peer, &look, now_ms, packet) : 0;
            break;
        case 7:
            /* The same picture as a textured effect. */
            picture.texture = g_policy.welcome_icon[0] != 0 ? g_policy.welcome_icon : NULL;
            length[i] = picture.texture != NULL ? host_show_effect(g_host, peer, &picture, now_ms, packet) : 0;
            break;
        case 8: length[i] = host_set_tag(g_host, peer, &tag, now_ms, packet); break;
        case 9: length[i] = host_show_tags(g_host, peer, 0, 1, 0, now_ms, packet); break;
        case 10: length[i] = host_set_text(g_host, peer, &title, now_ms, packet); break;
        default: length[i] = host_set_text(g_host, peer, &toast, now_ms, packet); break;
        }
        if (length[i] > 0 && os_sendto(socket, (const char *)packet, (int)length[i], 0, from, from_length) == (int)length[i])
            sent++;
    }
    return sent;
}

/* Send the welcome of host.ini to a client in the game, once. Only a client that finished the handshake counts: a
 * query or a join of the same address must not start the time. The host makes a packet only for a client that
 * reads them and that got the mod of the key, so a vanilla client gets nothing. The table has a limit: a new peer
 * takes the oldest place when it is full. Called with the lock held. */
static void welcome(uintptr_t socket, const HostAddress *peer, const void *from, int from_length, uint64_t now_ms)
{
    WelcomePeer *entry = NULL;
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    size_t length;
    int i, sound = 0, message = 0, icon = 0, scene = 0;

    if ((g_policy.welcome_sound[0] == 0 && g_policy.welcome_message[0] == 0 && g_policy.welcome_icon[0] == 0 &&
         !g_policy.welcome_scene) ||
        host_state(g_host, peer) != HOST_STATE_READY)
        return;
    for (i = 0; i < WELCOME_PEERS && entry == NULL; i++)
        if (g_welcome[i].used && same_peer(&g_welcome[i].address, peer))
            entry = &g_welcome[i];
    if (entry == NULL) {
        entry = &g_welcome[g_welcome_next];
        g_welcome_next = (g_welcome_next + 1) % WELCOME_PEERS;
        memset(entry, 0, sizeof *entry);
        entry->used = 1;
        entry->address = *peer;
        entry->first_ms = now_ms;
        return;
    }
    if (entry->done || now_ms - entry->first_ms < WELCOME_DELAY_MS)
        return;
    entry->done = 1;
    if (g_policy.welcome_sound[0] != 0) {
        length = host_play_sound(g_host, peer, g_policy.welcome_sound, NULL, 1.0f, 1.0f, now_ms, packet);
        if (length > 0)
            sound = os_sendto(socket, (const char *)packet, (int)length, 0, from, from_length) == (int)length;
    }
    if (g_policy.welcome_message[0] != 0) {
        HostWidget widget = {WIRE_WIDGET_MESSAGE, WELCOME_SLOT_MESSAGE, WELCOME_TENTHS, 0, NULL, NULL};

        widget.text = g_policy.welcome_message;
        length = host_show_widget(g_host, peer, &widget, now_ms, packet);
        if (length > 0)
            message = os_sendto(socket, (const char *)packet, (int)length, 0, from, from_length) == (int)length;
    }
    if (g_policy.welcome_icon[0] != 0) {
        HostWidget widget = {WIRE_WIDGET_ICON, WELCOME_SLOT_ICON, WELCOME_TENTHS, 0, NULL, NULL};

        widget.icon = g_policy.welcome_icon;
        length = host_show_widget(g_host, peer, &widget, now_ms, packet);
        if (length > 0)
            icon = os_sendto(socket, (const char *)packet, (int)length, 0, from, from_length) == (int)length;
    }
    if (g_policy.welcome_scene)
        scene = welcome_scene(socket, peer, from, from_length, now_ms);
    if (sound || message || icon || scene)
        sv_log("OverRosa: welcome sent to %u.%u.%u.%u:%u (sound %d, message %d, icon %d, scene packets %d)", peer->ip[0],
               peer->ip[1], peer->ip[2], peer->ip[3], (unsigned)peer->port, sound, message, icon, scene);
}

/* Send a packet of the host to a peer. The caller holds the lock. */
static void send_to(uintptr_t socket, const HostAddress *to, const uint8_t *packet, size_t length)
{
    struct sockaddr_in address;

    if (to->ip_length != 4)
        return;
    memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
    address.sin_port = htons(to->port);
    memcpy(&address.sin_addr, to->ip, 4);
    os_sendto(socket, (const char *)packet, (int)length, 0, &address, (int)sizeof address);
}

/* ---- what the actions of the mods show (game/actions.h) ---- */

/* An effect goes to the players that are near enough to see it. */
#define EFFECT_RANGE 150.0f

static void show_effect(const ActionEffect *shown)
{
    HostEffect effect = {0};
    char key[MOD_REF_SIZE];
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    int i;

    if (g_host == NULL || !g_has_socket || !effect_catalog_key(effect_mods_catalog(), shown->effect, key, sizeof key))
        return;
    effect.effect = key;
    effect.entity = action_show_entity(shown->follow);
    effect.index = effect.entity != 0 ? shown->index : 0;
    memcpy(effect.place, &shown->pos, sizeof effect.place);
    memcpy(effect.dir, &shown->dir, sizeof effect.dir);
    lock_module(NULL);
    host_set_game_point(g_host, (unsigned)sr_game.round_number, (unsigned)sr_numofevents);
    for (i = 0; i < sr_numofconnections; i++) {
        const Connection *c = &sr_connections[i];
        const HostAddress peer = peer_address(c->ip, c->port);
        size_t length;

        if (vectordistance(&c->listener_pos, &shown->pos) > EFFECT_RANGE)
            continue;
        length = host_show_effect(g_host, &peer, &effect, GetTickCount64(), packet);
        if (length > 0)
            send_to(g_socket, &peer, packet, length);
    }
    unlock_module(NULL);
}

/* Find the address of a player. A bot has none. */
static int player_address(int player, HostAddress *peer)
{
    int i;

    for (i = 0; g_host != NULL && g_has_socket && i < sr_numofconnections; i++)
        if (sr_connections[i].player_id == player) {
            *peer = peer_address(sr_connections[i].ip, sr_connections[i].port);
            return 1;
        }
    return 0;
}

static void show_message(int player, const char *text)
{
    const HostStyle style = {0, ACTION_MESSAGE_SIZE, WIRE_STYLE_SHADOW, 255, 0};
    const HostText message = {ACTION_MESSAGE_KIND, ACTION_MESSAGE_TENTHS, {255, 255, 255}, &style, text};
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    HostAddress peer;
    size_t length;

    if (!player_address(player, &peer))
        return;
    lock_module(NULL);
    length = host_set_text(g_host, &peer, &message, GetTickCount64(), packet);
    if (length > 0)
        send_to(g_socket, &peer, packet, length);
    unlock_module(NULL);
}

static void show_progress(int player, const char *text, int ticks)
{
    HostWidget widget = {0};
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    HostAddress peer;
    uint16_t tenths = 0, end = 0;
    size_t length;

    if (!player_address(player, &peer))
        return;
    widget.slot = ACTION_PROGRESS_SLOT;
    if (text != NULL) {
        action_show_bar(ticks, &tenths, &end);
        widget.kind = WIRE_WIDGET_BAR;
        widget.tenths = tenths;
        widget.text = text;
        widget.bar_moves = 1;
        widget.bar_end = end;
    }
    lock_module(NULL);
    length = host_show_widget(g_host, &peer, &widget, GetTickCount64(), packet);
    if (length > 0)
        send_to(g_socket, &peer, packet, length);
    unlock_module(NULL);
}

static int show_status(int player, int slot, int status, int ticks)
{
    const HostStatus shown = {slot, status, action_show_seconds(ticks)};
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    HostAddress peer;
    size_t length;

    if (!player_address(player, &peer))
        return 0;
    lock_module(NULL);
    length = host_set_status(g_host, &peer, &shown, GetTickCount64(), packet);
    if (length > 0)
        send_to(g_socket, &peer, packet, length);
    unlock_module(NULL);
    return length > 0;
}

static int show_shop(int player, const WireShop *shop)
{
    const HostShop shown = {shop->shop, shop->part, shop->count, shop->rows};
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    HostAddress peer;
    size_t length;

    if (!player_address(player, &peer))
        return 0;
    lock_module(NULL);
    length = host_set_shop(g_host, &peer, &shown, GetTickCount64(), packet);
    if (length > 0)
        send_to(g_socket, &peer, packet, length);
    unlock_module(NULL);
    return length > 0;
}

static int show_team(int player, const WireTeam *team)
{
    const HostTeam shown = {team->team, team->part, team->has_value, {team->base[0], team->base[1]}, team->price};
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    HostAddress peer;
    size_t length;

    if (!player_address(player, &peer))
        return 0;
    lock_module(NULL);
    length = host_set_team(g_host, &peer, &shown, GetTickCount64(), packet);
    if (length > 0)
        send_to(g_socket, &peer, packet, length);
    unlock_module(NULL);
    return length > 0;
}

static int show_entity_state(int player, const WireEntityState *state)
{
    const HostEntityState shown = {state->entity, state->index, state->own, state->game};
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    HostAddress peer;
    size_t length;

    if (!player_address(player, &peer))
        return 0;
    lock_module(NULL);
    host_set_game_point(g_host, (unsigned)sr_game.round_number, (unsigned)sr_numofevents);
    length = host_set_entity_state(g_host, &peer, &shown, GetTickCount64(), packet);
    if (length > 0)
        send_to(g_socket, &peer, packet, length);
    unlock_module(NULL);
    return length > 0;
}

static int show_mission(int player, const WireMission *mission)
{
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    HostAddress peer;
    size_t length;

    if (!player_address(player, &peer))
        return 0;
    lock_module(NULL);
    length = host_set_mission(g_host, &peer, mission, GetTickCount64(), packet);
    if (length > 0)
        send_to(g_socket, &peer, packet, length);
    unlock_module(NULL);
    return length > 0;
}

/* A client that the host let in has the records file. */
static int has_records(int player)
{
    HostAddress peer;
    int api;

    if (!player_address(player, &peer))
        return 0;
    lock_module(NULL);
    api = host_peer_api(g_host, &peer);
    unlock_module(NULL);
    return api > 0;
}

static void warn_action(const char *text)
{
    sv_log("OverRosa: mod: %s", text);
}

/* Send again the states that a client did not confirm (WIRE_TYPE_STATE_ACK). The caller holds the lock. The game sends input every tick, so the
 * filter below reaches this often enough for the waits of the host (250 ms and more). */
static void resend_states(uintptr_t socket, uint64_t now_ms)
{
    uint8_t packet[WIRE_GAME_PACKET_MAX];
    HostAddress to;
    size_t length;
    int sent;

    for (sent = 0; sent < 16 && (length = host_poll_states(g_host, now_ms, &to, packet)) > 0; sent++)
        send_to(socket, &to, packet, length);
}

/* The filter of recvpacket: the module sees the datagram first. It answers the rings and holds a join until the
 * handshake is over, and the game never sees those packets. */
static int filter(uintptr_t socket, const uint8_t *packet, int length, const void *from, int from_length)
{
    struct sockaddr_in address;
    HostAddress peer;
    HostReply reply;
    HostVerdict verdict;

    if (g_host == NULL || length <= 0 || from_length < (int)sizeof address)
        return 0;
    memcpy(&address, from, sizeof address);
    if (address.sin_family != AF_INET)
        return 0;
    host_net_address(&address, &peer);
    lock_module(NULL);
    g_socket = socket;
    g_has_socket = 1;
    verdict = host_on_packet(g_host, &peer, packet, (size_t)length, GetTickCount64(), &reply);
    if (reply.length > 0)
        os_sendto(socket, (const char *)reply.data, (int)reply.length, 0, from, from_length);
    /* The game made its events before it reads the next packets, so the point is right for the packets that go out now. */
    host_set_game_point(g_host, (unsigned)sr_game.round_number, (unsigned)sr_numofevents);
    if (verdict == HOST_PACKET_GAME && wire_type(packet, (size_t)length) == GAME_TYPE_INPUT)
        welcome(socket, &peer, from, from_length, GetTickCount64());
    resend_states(socket, GetTickCount64());
    unlock_module(NULL);
    return verdict == HOST_PACKET_HOST;
}

/* ---- the HTTP service ---- */

/* This thread takes the connections. A thread of the pool serves each one (host_net.c), with time limits. */
static DWORD WINAPI http_thread(void *unused)
{
    (void)unused;
    while (!g_stop)
        host_net_pool_poll(g_pool, 100);
    return 0;
}

/* ---- the files ---- */

/* The message of the day comes from a text file, when there is one. The module checks it again. */
static const char *read_motd(char *out)
{
    FILE *file = fopen(MOTD_FILE, "rb");
    size_t got;

    if (file == NULL)
        return NULL;
    got = fread(out, 1, MOTD_MAX, file);
    fclose(file);
    while (got > 0 && (out[got - 1] == '\n' || out[got - 1] == '\r'))
        got--;
    out[got] = 0;
    return got > 0 ? out : NULL;
}

/* The values of the owner for the options of the mods. The caller frees the list. With "tell" each bad line goes to the log. */
static void options_read(ModOptionFile *options, int tell)
{
    size_t size = 0;
    unsigned char *text = host_net_fs.read_file(host_net_fs.context, OPTIONS_FILE, MOD_OPTIONS_FILE_MAX_BYTES, &size);
    int i;

    if (text == NULL && tell && GetFileAttributesA(OPTIONS_FILE) != INVALID_FILE_ATTRIBUTES)
        sv_log("OverRosa: " OPTIONS_FILE ": cannot read file, or larger than %d KB, using the defaults", MOD_OPTIONS_FILE_MAX_BYTES / 1024);
    if (!mod_options_read((const char *)text, text != NULL ? size : 0, options) && tell)
        sv_log("OverRosa: " OPTIONS_FILE ": out of memory, using the defaults");
    free(text);
    for (i = 0; tell && i < options->problems.count; i++)
        sv_log("OverRosa: warning: %s", options->problems.items[i]);
}

/* Show what the scan of the mods left out, and what the owner must look at. */
static void problems_log(const HostCatalog *catalog)
{
    int i;

    for (i = 0; i < catalog->issue_count; i++)
        sv_log("OverRosa: skipped: %s", catalog->issues[i]);
    for (i = 0; i < catalog->warning_count; i++)
        sv_log("OverRosa: warning: %s", catalog->warnings[i]);
}

/* Show each option that the owner changed. */
static void options_log(const HostCatalog *catalog)
{
    int m, i;

    for (m = 0; m < catalog->mod_count; m++)
        for (i = 0; i < catalog->mods[m].option_count; i++) {
            const ModOption *option = &catalog->mods[m].options[i];

            if (strcmp(option->value, option->default_value) != 0)
                sv_log("OverRosa: %s: option %s=%s (default %s)", catalog->mods[m].id, option->name, option->value, option->default_value);
        }
}

static void records_hash(const HostCatalog *catalog, char out[65])
{
    out[0] = 0;
    if (catalog->records != NULL && catalog->records->server.length > 0)
        sha256_buffer(catalog->records->server.bytes, catalog->records->server.length, out);
}

/* One number for everything that the host reads: the mods, their options, the message, the image and the policy. */
static uint64_t folder_signature(void)
{
    uint64_t signature = host_net_signature(MODS_FOLDER, 0);

    signature = host_net_signature(OPTIONS_FILE, signature);
    signature = host_net_signature(MOTD_FILE, signature);
    signature = host_net_signature(ICON_FILE, signature);
    return host_net_signature(POLICY_FILE, signature);
}

/* The config for a scan: the message, the image and the options as they are now. The caller frees the options after the scan. */
static void scan_config(HostConfig *config, char *motd_text, ModOptionFile *options, const Policy *policy)
{
    *config = g_config;
    config->allow_unsafe_limits = policy->allow_unsafe_limits;
    options_read(options, 1);
    config->mod_options = options->values;
    config->mod_option_count = options->count;
    config->motd = read_motd(motd_text);
    config->icon_path = GetFileAttributesA(ICON_FILE) != INVALID_FILE_ATTRIBUTES ? ICON_FILE : NULL;
}

/* Read everything again. The scan of the folder takes a while, so it runs with no lock. The game thread waits
 * only for the swap. */
static void reload(void)
{
    HostConfig config;
    char motd[MOTD_MAX + 1];
    char world_hash[65], new_records[65];
    ModOptionFile options;
    Policy new_policy;
    HostScan *scan;
    const HostCatalog *catalog;

    policy_read(&new_policy);
    scan_config(&config, motd, &options, &new_policy);
    scan = host_scan(&config);
    mod_options_free(&options);
    if (scan == NULL) {
        sv_log("OverRosa: the reload ran out of memory, the host keeps the old mods.");
        return;
    }
    host_catalog_world_hash(host_scan_catalog(scan), world_hash);
    lock_module(NULL);
    g_policy = new_policy;
    sr_wide_allowed = g_policy.vanilla == HOST_REFUSE;
    host_net_pool_limits(g_pool, g_policy.connections, g_policy.per_ip);
    if (strcmp(world_hash, g_world_hash) != 0) {
        /* The game loaded its map and its records at start and cannot change them. An offer with other ones would put the players
         * in a world that is not the world of the server. */
        unlock_module(NULL);
        problems_log(host_scan_catalog(scan));
        host_scan_free(scan);
        sv_log("OverRosa: the map files, the records or the options of the mods changed. The server keeps what it loaded at "
               "its start. Restart the server to use the new ones.");
        return;
    }
    records_hash(host_scan_catalog(scan), new_records);
    host_apply(g_host, scan);
    if (strcmp(new_records, g_records_hash) != 0)
        sv_log("OverRosa: the prices, the shops or the actions of the mods changed. Restart the server to use the new ones.");
    catalog = host_catalog(g_host);
    sv_log("OverRosa: the folder changed, %d mods now in " MODS_FOLDER ".", catalog->mod_count);
    problems_log(catalog);
    unlock_module(NULL);
}

static DWORD WINAPI watch_thread(void *unused)
{
    uint64_t applied = folder_signature(), pending = applied;

    (void)unused;
    for (;;) {
        uint64_t now;
        int i;

        for (i = 0; i < WATCH_STEPS && !g_stop; i++)
            Sleep(WATCH_STEP_MS);
        if (g_stop)
            return 0;
        now = folder_signature();
        if (now == applied) {
            pending = applied;
        } else if (now == pending) {
            reload();
            applied = now;
        } else {
            pending = now;
        }
    }
}

/* ---- start and stop ---- */

void overrosa_server_prepare_world(void)
{
    HostConfig config;
    ModOptionFile options;
    HostScan *scan;
    const HostCatalog *catalog;
    const char *ids[OFFER_MAX_MODS];
    int count, i;
    DWORD attributes = GetFileAttributesA(MODS_FOLDER);

    g_world_hash[0] = 0;
    g_records_hash[0] = 0;
    g_world_mods = 0;
    g_only_libraries = 0;
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
        return;
    memset(&config, 0, sizeof config);
    config.fs = &host_net_fs;
    config.root = MODS_FOLDER;
    config.limits = offer_default_limits();
    config.deep_check = 1;
    /* overrosa_server_start tells about a bad line. */
    options_read(&options, 0);
    policy_read(&g_policy);
    g_policy_ready = 1;
    config.allow_unsafe_limits = g_policy.allow_unsafe_limits;
    config.mod_options = options.values;
    config.mod_option_count = options.count;
    scan = host_scan(&config);
    mod_options_free(&options);
    if (scan == NULL)
        return;
    catalog = host_scan_catalog(scan);
    g_only_libraries = catalog->mod_count == 0 && catalog->issue_count == 0 && catalog->unused_libraries > 0;
    for (count = 0, i = 0; i < catalog->mod_count; i++)
        ids[count++] = catalog->mods[i].folder;
    /* The same mods, in the same order, as the offer: a later mod wins. The game reads its city, its buildings
     * and its blocks through these layers, so the server and a client that took the offer load the same files. */
    count = asset_mods_set(ids, count);
    /* The records of the new item types are world files: they are part of the world hash, so the types of the server do
     * not change until a restart (the same rule as the map). */
    i = item_mods_reload();
    if (i > 0)
        sv_log("OverRosa: the mods add %d item types.", i);
    i = vehicle_mods_reload();
    if (i > 0)
        sv_log("OverRosa: the mods add %d vehicle types.", i);
    if (prop_mods_catalog()->count > 0)
        sv_log("OverRosa: the mods add %d prop types.", prop_mods_catalog()->count);
    i = body_mods_reload(1);
    if (i > 0)
        sv_log("OverRosa: the mods add %d bodies. The default body of a human is %s.", i,
               body_mods_record() != NULL ? body_mods_record()->model : "the one of the game");
    effect_mods_reload();
    {
        static const ActionOutput output = {show_effect, show_message, show_progress, show_status, show_shop, show_team, show_mission, show_entity_state, has_records, warn_action};

        actions_set_output(&output);
    }
    map_places_reload();
    i = teams_reload();
    if (i > 0)
        sv_log("OverRosa: the mods add %d teams.", i);
    entity_states_reload();
    i = actions_reload();
    if (i > 0)
        sv_log("OverRosa: the mods add %d actions.", i);
    i = input_mods_reload();
    if (i > 0)
        sv_log("OverRosa: the mods add %d keys.", i);
    i = shops_reload();
    if (i > 0)
        sv_log("OverRosa: the mods add %d shops.", i);
    i = locations_reload();
    if (i > 0)
        sv_log("OverRosa: the mods add %d locations.", i);
    i = mission_mods_count();
    if (i > 0)
        sv_log("OverRosa: the mods add %d missions.", i);
    i = placements_reload();
    if (i > 0)
        sv_log("OverRosa: the mods place %d things on the map.", i);
    host_catalog_world_hash(catalog, g_world_hash);
    records_hash(catalog, g_records_hash);
    for (i = 0; i < catalog->mod_count; i++)
        if (catalog->mods[i].sim) {
            g_world_mods = 1;
            sv_log("OverRosa: the mod %s brings map files, and the server loads them.", catalog->mods[i].id);
        }
    if (g_world_mods)
        sv_log("OverRosa: a client without OverRosa, or without map support, cannot play this map. The host refuses it.");
    sv_log("OverRosa: %d mods are active in the game of the server.", count);
    host_scan_free(scan);
}

int overrosa_server_start(uint16_t port)
{
    struct sockaddr_in bind_address;
    char motd[MOTD_MAX + 1];
    ModOptionFile options;
    const HostCatalog *catalog;
    DWORD attributes = GetFileAttributesA(MODS_FOLDER);

    if (g_host != NULL)
        return 1;
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        sv_log("OverRosa: no folder " MODS_FOLDER ", the host is off.");
        return 0;
    }
    /* The file host.ini is a sign that the owner wants the host with no mod. */
    if (g_only_libraries && GetFileAttributesA(POLICY_FILE) == INVALID_FILE_ATTRIBUTES) {
        sv_log("OverRosa: no mods in " MODS_FOLDER ", the host is off.");
        return 0;
    }
    memset(&g_config, 0, sizeof g_config);
    g_config.fs = &host_net_fs;
    g_config.root = MODS_FOLDER;
    g_config.http_port = port;
    g_config.limits = offer_default_limits();
    /* A file that the client would refuse is not offered. */
    g_config.deep_check = 1;
    g_config.policy = policy;
    g_config.random = host_net_random;
    /* The scan of the world already read it, and told about a bad line. */
    if (!g_policy_ready)
        policy_read(&g_policy);
    /* A server that accepts a client of the original game keeps the tables of the original game: a wide index would
     * keep that client out (docs/world-limits.md). */
    sr_wide_allowed = g_policy.vanilla == HOST_REFUSE;
    scan_config(&g_config, motd, &options, &g_policy);
    /* The module copies the message, so the buffer can go. */
    {
        HostConfig config = g_config;

        g_host = host_create(&config);
    }
    mod_options_free(&options);
    g_config.mod_options = NULL;
    g_config.mod_option_count = 0;
    g_config.motd = NULL;
    g_config.icon_path = NULL;
    if (g_host == NULL) {
        sv_log("OverRosa: cannot start the host module.");
        return 0;
    }
    catalog = host_catalog(g_host);
    sv_log("OverRosa: %d mods in " MODS_FOLDER ".", catalog->mod_count);
    problems_log(catalog);
    options_log(catalog);

    /* The HTTP service has its own socket on the game port (TCP and UDP can share a number). */
    g_tcp = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    memset(&bind_address, 0, sizeof bind_address);
    bind_address.sin_family = AF_INET;
    bind_address.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_address.sin_port = htons(port);
    if (g_tcp == INVALID_SOCKET || bind(g_tcp, (struct sockaddr *)&bind_address, sizeof bind_address) != 0 ||
        listen(g_tcp, 128) != 0) {
        sv_log("OverRosa: cannot open TCP port %u for the offer and the files, the host is off.", (unsigned)port);
        if (g_tcp != INVALID_SOCKET)
            closesocket(g_tcp);
        g_tcp = INVALID_SOCKET;
        host_destroy(g_host);
        g_host = NULL;
        return 0;
    }
    InitializeCriticalSection(&g_lock);
    g_lock_ready = 1;
    g_stop = 0;
    {
        static const HostNetLock lock = {lock_module, unlock_module, NULL};

        g_pool = host_net_pool_create(g_host, g_tcp, &lock, 0);
    }
    if (g_pool != NULL)
        host_net_pool_limits(g_pool, g_policy.connections, g_policy.per_ip);
    g_thread = g_pool != NULL ? CreateThread(NULL, 0, http_thread, NULL, 0, NULL) : NULL;
    if (g_thread == NULL) {
        sv_log("OverRosa: cannot start the HTTP thread, the host is off.");
        if (g_pool != NULL)
            host_net_pool_close(g_pool, 0);
        g_pool = NULL;
        closesocket(g_tcp);
        g_tcp = INVALID_SOCKET;
        host_destroy(g_host);
        g_host = NULL;
        return 0;
    }
    g_watcher = CreateThread(NULL, 0, watch_thread, NULL, 0, NULL);
    if (g_watcher == NULL)
        sv_log("OverRosa: cannot start the folder watcher, the mods are read at start only.");
    sr_packet_filter = filter;
    sr_peer_api = peer_api;
    sv_log("OverRosa: the host runs on port %u (UDP and TCP).", (unsigned)port);
    return 1;
}

void overrosa_server_stop(void)
{
    int pool_ended = 1;

    if (g_host == NULL)
        return;
    sr_packet_filter = NULL;
    sr_peer_api = NULL;
    InterlockedExchange(&g_stop, 1);
    if (g_watcher != NULL) {
        WaitForSingleObject(g_watcher, 10000);
        CloseHandle(g_watcher);
        g_watcher = NULL;
    }
    if (g_thread != NULL) {
        WaitForSingleObject(g_thread, 5000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    if (g_pool != NULL) {
        pool_ended = host_net_pool_close(g_pool, STOP_WAIT_MS);
        g_pool = NULL;
    }
    if (g_tcp != INVALID_SOCKET) {
        closesocket(g_tcp);
        g_tcp = INVALID_SOCKET;
    }
    /* A thread that did not end still uses the module, so the module stays in memory. The process ends soon. */
    if (pool_ended) {
        host_destroy(g_host);
        g_host = NULL;
        if (g_lock_ready) {
            DeleteCriticalSection(&g_lock);
            g_lock_ready = 0;
        }
    }
}
