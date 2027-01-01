/* The packet reader that the client really runs (clientrecv, cl_unpackobjectpacket and client_eventsimulation), with the
 * packets of the real server code. The program holds the whole client, and one UDP socket on the loopback sends to itself.
 *
 * Usage: test_client_reader [mutations] [seed]
 * The last part sends random changes of good packets and applies the events, so a server that is not trusted must not
 * move the client out of a table. The target test_client_reader_asan is the same
 * program with AddressSanitizer, which also sees a small step. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <delayimp.h>

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "area.h"
#include "asset_core.h"
#include "bullets.h"
#include "client.h"
#include "content_limits.h"
#include "events.h"
#include "humans.h"
#include "logic.h"
#include "menu/player.h"
#include "packet.h"
#include "render/font_letters.h"
#include "server.h"
#include "sr_server.h"
#include "setup/events.h"
#include "setup/game_packets.h"
#include "setup/scene_packets.h"
#include "sr_math.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "wire.h"

#define LOOPBACK 0x7f000001u
#define MAX_PACKET 65000

HANDLE g_main_thread; /* the frame log of the client reads it */

static int failures, checks;
static SOCKET own_socket, stranger_socket;
static uint16_t own_port;
static int peer_version;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

/* The host module answers with the version of a peer. */
static int peer_api(uint32_t ip, int port)
{
    (void)ip;
    (void)port;
    return peer_version;
}

/* The client takes its clock from SDL2.dll, and this program runs on a PC with no game files. So the clock comes from here, and a test can move it.
 * Another function of the library stops the program, as before. */
static uint32_t clock_ms = 1000;

static uint32_t __cdecl test_ticks(void)
{
    return clock_ms;
}

static FARPROC WINAPI test_library(unsigned notice, PDelayLoadInfo info)
{
    if (_stricmp(info->szDll, "SDL2.dll") != 0)
        return NULL;
    if (notice == dliNotePreLoadLibrary)
        return (FARPROC)GetModuleHandleA(NULL);
    if (notice == dliNotePreGetProcAddress && info->dlp.fImportByName && strcmp(info->dlp.szProcName, "SDL_GetTicks") == 0)
        return (FARPROC)test_ticks;
    return NULL;
}

const PfnDliHook __pfnDliNotifyHook2 = test_library;

static SOCKET open_socket(uint16_t *port)
{
    struct sockaddr_in address;
    int size = sizeof address;
    u_long on = 1;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(LOOPBACK);
    if (s == INVALID_SOCKET || bind(s, (struct sockaddr *)&address, sizeof address) != 0 ||
        getsockname(s, (struct sockaddr *)&address, &size) != 0 || ioctlsocket(s, FIONBIO, &on) != 0) {
        puts("the test needs a UDP socket on the loopback");
        exit(1);
    }
    *port = ntohs(address.sin_port);
    return s;
}

/* Send bytes to the client from one of the two sockets, and wait until they are in the queue. */
static void send_bytes(SOCKET from, const void *bytes, int size)
{
    struct sockaddr_in address;
    struct timeval second = {1, 0};
    fd_set set;

    memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(LOOPBACK);
    address.sin_port = htons(own_port);
    sendto(from, bytes, size, 0, (struct sockaddr *)&address, sizeof address);
    FD_ZERO(&set);
    FD_SET(own_socket, &set);
    select(0, &set, NULL, NULL, &second);
}

/* Take one datagram off the socket, before the client reads it. */
static int take_bytes(uint8_t *bytes)
{
    struct timeval second = {1, 0};
    fd_set set;

    FD_ZERO(&set);
    FD_SET(own_socket, &set);
    if (select(0, &set, NULL, NULL, &second) != 1)
        return 0;
    return recvfrom(own_socket, (char *)bytes, MAX_PACKET, 0, NULL, NULL);
}

static void identity(vec3 rot[3])
{
    memset(rot, 0, 3 * sizeof(vec3));
    rot[0].x = 1.0f;
    rot[1].y = 1.0f;
    rot[2].z = 1.0f;
}

static void clear_world(void)
{
    int i;

    memset(sr_items, 0, sizeof(Item) * SR_ITEM_CAPACITY);
    memset(sr_humans, 0, sizeof(Human) * SR_HUMAN_CAPACITY);
    memset(sr_players, 0, sizeof(Player) * 256);
    for (i = 0; i < SR_ITEM_CAPACITY; i++) {
        sr_items[i].parent_human = -1;
        sr_items[i].parent_item = -1;
    }
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        sr_objects[i].active = 0;
    for (i = 0; i < 256; i++)
        sr_players[i].human_id = -1;
}

/* One item, one object and one human that sits in the object. */
static void place(int item, int object, int human)
{
    int b;

    sr_items[item].active = 1;
    sr_items[item].pos = (vec3){100.0f, 10.0f, 20.0f};
    identity(sr_items[item].rot);
    sr_objects[object].active = 1;
    sr_objects[object].state = 0;
    sr_objects[object].pos = (vec3){101.0f, 10.0f, 21.0f};
    identity(sr_objects[object].rot);
    sr_humans[human].active = 1;
    sr_humans[human].player_id = -1;
    sr_humans[human].vehicle_id = object;
    sr_humans[human].vehicle_seat = 1;
    sr_humans[human].health = 90;
    sr_humans[human].pos = (vec3){100.0f, 10.0f, 20.0f};
    for (b = 0; b < 15; b++) {
        sr_humans[human].bones[b].pos = sr_humans[human].pos;
        identity(sr_humans[human].bones[b].rot);
    }
}

/* Let the server write its packets for one peer. Returns the size of the state packet. The voice packet goes in "voice". */
static int server_packets(int wide, int sequence, uint8_t *state, uint8_t *voice, int *voice_size)
{
    Connection *c = &sr_connections[0];
    int size;

    memset(c, 0, sizeof *c);
    c->ip = LOOPBACK;
    c->port = own_port;
    c->wide = wide;
    c->player_id = 0;
    c->spectate = -1;
    c->game_id = sr_game.round_number;
    c->camera_pos = (vec3){100.0f, 10.0f, 20.0f};
    c->sequence = (uint32_t)sequence;
    c->event_ack = (int)((sr_numofevents - 8) & 0xffff);
    sr_numofconnections = 1;
    serversend();
    size = take_bytes(state);
    *voice_size = take_bytes(voice);
    return size;
}

/* The client has the same tables as the server here. Read the packet at a later tick than the last one. */
static void client_reads(SOCKET from, const uint8_t *bytes, int size, int wide)
{
    sr_wide_items = wide;
    sr_game_ticks = 0;
    send_bytes(from, bytes, size);
    clientrecv();
}

static uint8_t state[MAX_PACKET], voice[MAX_PACKET];

/* Every entity comes back from the reader of the client, at the top of the tables when the peer is wide. */
static void round_trip(const char *name, int wide, int item, int object, int human)
{
    int sequence, voice_size, size = 0, found = 0;
    char label[96];

    for (sequence = 0; sequence < 32 && !found; sequence++) {
        clear_world();
        place(item, object, human);
        sr_game_ticks = 1000;
        size = server_packets(wide, sequence, state, voice, &voice_size);
        sr_items[item].pos.x = 0.0f;
        sr_objects[object].pos.x = 0.0f;
        sr_humans[human].vehicle_id = -1;
        client_reads(own_socket, state, size, wide);
        found = fabsf(sr_items[item].pos.x - 100.0f) < 0.25f;
    }
    check(name, found);
    snprintf(label, sizeof label, "%s: the object", name);
    check(label, fabsf(sr_objects[object].pos.x - 101.0f) < 0.25f);
    snprintf(label, sizeof label, "%s: the vehicle, the seat and the health", name);
    check(label, sr_humans[human].vehicle_id == object && sr_humans[human].vehicle_seat == 1 && sr_humans[human].health == 90);
    snprintf(label, sizeof label, "%s: the client reads the packet to its end", name);
    check(label, !packet_failed() && sr_bsdsocket.recv_pos >= sr_bsdsocket.recv_size - 1);

    /* The same packet with no change, but from another address. */
    sr_items[item].pos.x = 0.0f;
    client_reads(stranger_socket, state, size, wide);
    snprintf(label, sizeof label, "%s: a packet from another address changes nothing", name);
    check(label, sr_items[item].pos.x == 0.0f && sr_game_ticks == 0);

    if (wide) {
        state[5] ^= 1;
        client_reads(own_socket, state, size, wide);
        snprintf(label, sizeof label, "%s: a packet with another format changes nothing", name);
        check(label, sr_items[item].pos.x == 0.0f && sr_game_ticks == 0);
        {
            int k;

            sr_game.link_state = 0;
            sr_format_lost = 0;
            state[5] ^= 1; /* one good packet: the count starts again */
            client_reads(own_socket, state, size, wide);
            state[5] ^= 1;
            for (k = 0; k < 31; k++)
                client_reads(own_socket, state, size, wide);
            snprintf(label, sizeof label, "%s: 31 packets of another format do not end the link", name);
            check(label, sr_game.link_state == 0 && !sr_format_lost);
            client_reads(own_socket, state, size, wide);
            snprintf(label, sizeof label, "%s: 32 packets of another format end the link, and the client joins again", name);
            check(label, sr_game.link_state == 3 && sr_format_lost);
            sr_game.link_state = 0;
            sr_format_lost = 0;
        }
        state[5] ^= 1;
    } else {
        client_reads(own_socket, state, size, 1);
        snprintf(label, sizeof label, "%s: a wide client drops a narrow packet", name);
        check(label, sr_items[item].pos.x == 0.0f && sr_game_ticks == 0);
    }
}

/* A radio with a high index is the speaker. The item of a voice slot has the width of an item index for a wide peer. */
static void voice_round_trip(int wide, int radio, int phone)
{
    VoiceRing *ring = &sr_speex.voice_ring[3];
    int size, k;

    clear_world();
    place(500, 100, 60);
    sr_option.voicechat = 1;
    sr_players[3].active = 1;
    sr_players[3].human_id = 60;
    sr_items[radio].active = sr_items[phone].active = 1;
    sr_items[radio].pos = (vec3){0.0f, 0.0f, 0.0f};
    sr_items[radio].linked_item = phone;
    sr_items[phone].linked_item = radio;
    sr_items[phone].parent_human = 60;
    sr_items[phone].parent_slot = 0;
    sr_items[phone].call_state = 3;
    memset(ring, 0, sizeof *ring);
    ring->head = 8;
    for (k = 4; k < 8; k++) {
        ring->size[k] = 20;
        memset(ring->data[k], 0x40 + k, 20);
    }
    memset(&sr_connections[0], 0, sizeof sr_connections[0]);
    {
        Connection *c = &sr_connections[0];

        c->ip = LOOPBACK;
        c->port = own_port;
        c->wide = wide;
        c->player_id = 0;
        c->spectate = -1;
        c->game_id = sr_game.round_number;
        c->event_ack = (int)sr_numofevents;
        c->voice[2].active = 1;
        c->voice[2].player = 3;
        c->voice[2].human = -1;
        c->voice[2].item = radio;
        sr_numofconnections = 1;
        serversend();
    }
    take_bytes(state);
    size = take_bytes(voice);
    client_reads(own_socket, voice, size, wide);
    check(wide ? "voice, wide: the radio keeps its index" : "voice, narrow: the radio keeps its index",
          sr_data_voice[2].active == 1 && sr_data_voice[2].item == radio && sr_data_voice[2].human == -1);
    check("voice: the frames", sr_data_voice[2].size[7] == 20 && sr_data_voice[2].data[7][19] == 0x47);
}

/* A packet that ends early must not lower the health of human 0 or make lists out of old counts. */
static void short_packets(int wide)
{
    static uint8_t cut[MAX_PACKET];
    int size, length, voice_size, bad = 0;

    clear_world();
    place(500, 100, 60);
    size = server_packets(wide, 0, state, voice, &voice_size);
    for (length = 6; length < size; length++) {
        clear_world();
        sr_humans[0].health = 77;
        sr_objectpacket.num_humans = sr_objectpacket.num_objects = sr_objectpacket.num_items = 80;
        sr_objectpacket.num_cityobjects = 80;
        memcpy(cut, state, (size_t)length);
        client_reads(own_socket, cut, length, wide);
        if (sr_humans[0].health != 77 || sr_items[0].pos.x != 0.0f)
            bad++;
    }
    check(wide ? "short packets, wide: human 0 and item 0 stay" : "short packets, narrow: human 0 and item 0 stay", bad == 0);
}

/* Items that name a place that does not exist, and more items than a slot holds. */
static void inventories(void)
{
    int size, voice_size, i, total = 0, h, s;

    clear_world();
    place(500, 100, 60);
    size = server_packets(1, 0, state, voice, &voice_size);
    for (i = 0; i < 40; i++) {
        sr_items[1000 + i].active = 1;
        sr_items[1000 + i].parent_human = 60;
        sr_items[1000 + i].parent_slot = 7;
        sr_items[2000 + i].active = 1;
        sr_items[2000 + i].parent_human = 61;
        sr_items[2000 + i].parent_slot = 15;
        sr_items[3000 + i].active = 1;
        sr_items[3000 + i].parent_human = SR_HUMAN_CAPACITY + i;
        sr_items[3000 + i].parent_slot = 0;
    }
    for (i = 0; i < 3; i++)
        client_reads(own_socket, state, size, 1);
    check("inventory: a slot holds 8 items at most", sr_humans[60].inventory[7].count == 8);
    for (h = 0; h < SR_HUMAN_CAPACITY; h++)
        for (s = 0; s < 8; s++)
            total += h == 60 && s == 7 ? 0 : sr_humans[h].inventory[s].count;
    check("inventory: an item with a wrong place is in no list", total == 0);
}

/* Put one event in the ring and apply it. */
static void apply_event(const Event *event)
{
    sr_data_blocktemp.last_event = (int)sr_numofevents;
    sr_events[sr_numofevents] = *event;
    sr_numofevents = (sr_numofevents + 1) & 0xffff;
    client_eventsimulation();
}

static void events(void)
{
    static const struct { int kind, target, shown; } messages[] = {
        {0, 255, 1}, {0, 256, 0}, {0, -1, 1}, {1, SR_HUMAN_CAPACITY - 1, 1}, {1, SR_HUMAN_CAPACITY, 0}, {1, 65534, 0},
        {2, SR_ITEM_CAPACITY - 1, 1}, {2, SR_ITEM_CAPACITY, 0}, {4, 65534, 1}, {1, -2, 0}};
    static GameClient before;
    Event event;
    int i;

    clear_world();
    for (i = 0; i < (int)(sizeof messages / sizeof messages[0]); i++) {
        int head = cl_data_chat_head;
        char label[80];

        memset(&event, 0, sizeof event);
        event.type = 2;
        event.tick = sr_game_ticks;
        event.attach_type = messages[i].kind;
        event.attach_id = messages[i].target;
        strcpy(event.message, "hello");
        apply_event(&event);
        snprintf(label, sizeof label, "message of kind %d with target %d", messages[i].kind, messages[i].target);
        check(label, (cl_data_chat_head != head) == messages[i].shown);
    }
    memcpy(&before, &sr_data_game, sizeof before);
    memset(&event, 0, sizeof event);
    event.type = 10;
    event.param = 255;
    apply_event(&event);
    check("garage door of a team that does not exist", memcmp(&before, &sr_data_game, sizeof before) == 0);
}

/* The menu of a shop with the rows that only a hostile server sends, and with every row in use. */
static void shop_menu(void)
{
    enum { ROWS = 16, KEY_1 = 30, KEY_0 = 39, SCREEN_HEIGHT = 640 };
    Player *player = &sr_players[0];
    int old_buildings = sr_data_city.num_buildings, i, keys_ok = 1, inside = 1;

    clear_world();
    sr_data_city.num_buildings = 1;
    sr_data_city.building_type = 2;
    sr_data_city.shop_count = ROWS;
    for (i = 0; i < ROWS; i++) {
        sr_data_city.shop_rows[i * 3] = i == 3 ? 65535 : 0;
        sr_data_city.shop_rows[i * 3 + 1] = 100;
        sr_data_city.shop_rows[i * 3 + 2] = 15;
    }
    player->menu = 10;
    player->menu_building = 65534;
    cl_data_menu_item_count = 0;
    playermenu(0);
    check("shop: a building that does not exist shows nothing", cl_data_menu_item_count == 0);

    player->menu_building = 0;
    playermenu(0);
    check("shop: a button for each row, and Done", cl_data_menu_item_count == ROWS + 1);
    check("shop: a car type out of the table has no name", strcmp(cl_data_menu_items[3].text, " ?") == 0);
    for (i = 0; i < ROWS; i++)
        keys_ok &= cl_data_menu_items[i].key == (i < 10 ? KEY_1 + i : 0) && (int)cl_data_menu_items[i].mask == i + 1;
    check("shop: only the rows 1 to 10 have a key", keys_ok && KEY_1 + 9 == KEY_0);
    for (i = 0; i <= ROWS; i++)
        inside &= cl_data_menu_items[i].y + cl_data_menu_items[i].height <= SCREEN_HEIGHT;
    check("shop: every button is on the screen", inside);
    cl_data_menu_item_count = 0;
    sr_data_city.num_buildings = old_buildings;
    sr_data_city.shop_count = 0;
}

/* The color of a car and the bullet of a mod come in fields of 4 bits. */
static void small_fields(void)
{
    static const BulletType slow = {.mass = 0.05f};
    Event event;

    clear_world();
    memset(&event, 0, sizeof event);
    event.type = 3;
    event.param = 5;
    event.attach_id = 15;
    apply_event(&event);
    check("a car with a color that does not exist gets the first one", sr_objects[5].active && sr_objects[5].color == 0);
    event.attach_id = -1;
    apply_event(&event);
    check("an object with no color stays so", sr_objects[5].color == -1);

    sr_itemtypes[CONTENT_ITEM_TYPES_BASE + 20].bullet_type = bullettype_set_mod(20, &slow);
    sr_items[7].active = 1;
    sr_items[7].type = CONTENT_ITEM_TYPES_BASE + 20;
    sr_numofbullets = 0;
    memset(&event, 0, sizeof event);
    event.param = (4 + 20) & 15;
    event.attach_type = 7;
    event.vec.x = 1.0f;
    apply_event(&event);
    check("the bullet of a mod comes from the item", sr_numofbullets == 1 && sr_bullets[0].type == 4 + 20);
    sr_numofbullets = 0;
    bullettype_set_mod(20, NULL);
    clear_world();
}

/* The packets of a server that knows OverRosa: the token, a state that comes again, and the entity that a state is for. */
static const uint8_t scene_session[WIRE_SESSION_SIZE] = {1, 2, 3, 4, 5, 6, 7, 8};

/* Give an appearance to the client as if it came from "port". A sequence of 0 and a round below 0 add no item. */
static void give_look(unsigned port, const uint8_t *token, int human, int body, int sequence, int round, int event)
{
    uint8_t packet[WIRE_PACKET_MAX];
    WireAppearance look;
    WireGamePoint point;
    WireStamp stamp;
    struct sockaddr_in from;
    size_t length;

    memset(&look, 0, sizeof look);
    look.entity = WIRE_LOOK_HUMAN;
    look.index = (uint16_t)human;
    look.body = (uint8_t)body;
    memset(&stamp, 0, sizeof stamp);
    stamp.sequence = (uint16_t)sequence;
    stamp.token = token;
    point.round = (uint16_t)round;
    point.event = (uint16_t)event;
    if (round >= 0)
        stamp.point = &point;
    length = wire_appearance_write(packet, sizeof packet, &look);
    length = wire_stamp(packet, sizeof packet, length, &stamp);
    memset(&from, 0, sizeof from);
    from.sin_family = AF_INET;
    from.sin_port = htons((u_short)port);
    from.sin_addr.s_addr = htonl(LOOPBACK);
    sr_packet_filter((uintptr_t)own_socket, packet, (int)length, &from, sizeof from);
}

/* The body that the client draws for a human, or 0. */
static int body_of(int human)
{
    WireAppearance look;

    return scene_appearance_find(WIRE_LOOK_HUMAN, human, &look) ? look.body : 0;
}

static void human_event(int human, int active)
{
    Event event;

    memset(&event, 0, sizeof event);
    event.type = 17; /* a human */
    event.tick = sr_game_ticks;
    event.param = human;
    event.attach_type = active;
    event.attach_id = -1;
    apply_event(&event);
}

static void scene_packets(void)
{
    const GamePacketStats *stats = game_packets_stats();
    const uint8_t *token = wire_session_token(scene_session);
    const uint8_t wrong[WIRE_TOKEN_SIZE] = {9, 9, 9, 9};
    uint32_t ignored, repeated;
    int now;

    clear_world();
    game_packets_install();
    asset_core_session_begin();
    sr_data_blocktemp.last_event = (int)sr_numofevents;
    scene_round_started();
    ignored = stats->ignored;
    give_look(own_port, token, 5, 1, 0, -1, 0);
    check("scene: no packet counts before the session", stats->ignored == ignored + 1 && body_of(5) == 0);
    game_packets_session(scene_session);
    give_look(own_port, wrong, 5, 1, 0, -1, 0);
    give_look(own_port, NULL, 5, 1, 0, -1, 0);
    give_look((unsigned)own_port + 1u, token, 5, 1, 0, -1, 0);
    check("scene: a wrong token, no token and another sender are refused", stats->ignored == ignored + 4 && body_of(5) == 0);

    give_look(own_port, token, 5, 1, 1, -1, 0);
    give_look(own_port, token, 5, 2, 3, -1, 0);
    check("scene: the newer state counts", body_of(5) == 2);
    repeated = stats->repeated;
    give_look(own_port, token, 5, 1, 2, -1, 0);
    give_look(own_port, token, 5, 2, 3, -1, 0);
    check("scene: a late state and a repeated state change nothing", body_of(5) == 2 && stats->repeated == repeated + 2);

    /* With no point, the state goes away with the entity that the client sees go. */
    human_event(5, 1);
    check("scene: the state stays when its entity comes", body_of(5) == 2);
    human_event(5, 0);
    check("scene: the state goes with its entity", body_of(5) == 0);

    /* With a point: the packet can come before the event that makes the entity, or after the event that removes it. */
    now = (int)sr_numofevents;
    give_look(own_port, token, 5, 3, 4, sr_game.round_number, now + 1);
    check("scene: a state waits for the event of its entity", body_of(5) == 0);
    human_event(5, 1);
    check("scene: the state shows after the event", body_of(5) == 3);
    human_event(5, 0);
    human_event(5, 1);
    check("scene: the next entity of the index has no state", body_of(5) == 0);
    give_look(own_port, token, 5, 4, 5, sr_game.round_number, now + 1);
    check("scene: a late state of the entity before does not show", body_of(5) == 0);
    give_look(own_port, token, 5, 5, 6, sr_game.round_number, now + 3);
    check("scene: the state of the new entity shows", body_of(5) == 5);

    /* The next round: its state can come before the client starts it. */
    give_look(own_port, token, 6, 7, 7, sr_game.round_number + 1, 0);
    check("scene: a state waits for its round", body_of(6) == 0);
    sr_game.round_number++;
    sr_numofevents = 0;
    sr_data_blocktemp.last_event = 0;
    scene_round_started();
    check("scene: a new round takes the states of the old one away", body_of(5) == 0 && body_of(6) == 7);

    /* The end of the count of 16 bits. */
    sr_numofevents = 0xfffe;
    human_event(8, 1);
    give_look(own_port, token, 8, 8, 8, sr_game.round_number, 0xffff);
    check("scene: a state before the end of the count", body_of(8) == 8);
    human_event(9, 1);
    human_event(9, 0);
    check("scene: the count goes on after its end", body_of(8) == 8 && sr_numofevents == 1);
    human_event(8, 0);
    check("scene: the entity goes after the end of the count", body_of(8) == 0);

    game_packets_session(NULL);
    asset_core_session_end();
    sr_packet_filter = NULL;
    sr_numofevents = 100;
}

static void letters(void)
{
    static const struct { const char *text, *font; } texts[] = {
        {"Hello", "Hello"},
        {"a\xc3\xa7\xc3\xa3o, voc\xc3\xaa", "a\xe7\xe3o, voc\xea"},
        {"\xe2\x82\xac 5 \xe2\x80\xa6", "\x80 5 \x85"},
        {"\xe2\x88\x9e", "\x81"},
        {"\xc5\x81\xc3\xb3""d\xc5\xba", "L\xf3""dz"},
        {"\xd0\x9c \xf0\x9f\x98\x80", "? ?"},
        {"e\xcc\x81", "e"},
    };
    char out[64];
    int i;

    for (i = 0; i < (int)(sizeof texts / sizeof texts[0]); i++) {
        font_letters(texts[i].text, out, sizeof out);
        check("letters of the font", strcmp(out, texts[i].font) == 0);
    }
    strcpy(out, texts[1].text);
    font_letters(out, out, sizeof out);
    check("letters of the font in the same place", strcmp(out, texts[1].font) == 0);
    font_letters("abcdef", out, 4);
    check("letters of the font with a small room", strcmp(out, "abc") == 0);
    font_letters_to_utf8("Jo\xe3o \x80\x81\x8d", out, sizeof out);
    check("letters of the font as UTF-8", strcmp(out, "Jo\xc3\xa3o \xe2\x82\xac\xe2\x88\x9e?") == 0);
    font_letters_to_utf8("ab\xe3", out, 4);
    check("letters of the font as UTF-8, with no half character", strcmp(out, "ab") == 0);
    {
        char all[256], back[256], wide[1024];

        /* Each letter that the font has comes back the same. The 4 letters with no character give "?". */
        for (i = 1; i < 256; i++)
            all[i - 1] = (char)i;
        all[255] = 0;
        font_letters_to_utf8(all, wide, sizeof wide);
        font_letters(wide, back, sizeof back);
        for (i = 0; i < 255 && (back[i] == all[i] || back[i] == '?'); i++) {}
        check("letters of the font there and back", i == 255);
    }
}

/* A name and a message with accents go from the server to the client. A wide peer gets them as they are, and a peer of the original game gets
 * the letters without the accents, in the same packet as before. */
static void texts_of_events(void)
{
    static const struct {
        const char *name, *message;
    } wanted[2] = {{"Joao E", "voce /a cao"}, {"Jo\xe3o \xc9", "voc\xea /\xe0 c\xe3o"}};
    int wide, i, letter;

    for (wide = 0; wide < 2; wide++) {
        const uint32_t first = sr_numofevents;
        int voice_size, size;

        clear_world();
        sr_players[0].active = 1;
        strcpy(sr_players[0].name, wanted[1].name);
        sr_server = 1;
        createevent_updateplayer(0);
        sr_createevent_message(0, wanted[1].message, -1, 0);
        size = server_packets(wide, 1, state, voice, &voice_size);
        for (i = 0; i < 2; i++)
            memset(sr_events[(first + (uint32_t)i) & 0xffff].message, 0, sizeof sr_events[0].message);
        client_reads(own_socket, state, size, wide);
        check(wide ? "the name of a player for a wide peer" : "the name of a player for the original game",
              strcmp(sr_events[first & 0xffff].message, wanted[wide].name) == 0);
        check(wide ? "a message for a wide peer" : "a message for the original game",
              strcmp(sr_events[(first + 1) & 0xffff].message, wanted[wide].message) == 0);
        check("the texts end with the packet", !packet_failed());
    }
    sr_wide_items = 0;
    for (letter = 1; letter < 256; letter++) {
        const uint32_t sent = wire_letter((char)letter);

        if (letter < 0x80 ? sent != (uint32_t)letter : sent < 0x20 || sent > 0x7e || sent == '/')
            break;
    }
    check("each letter for the original game is ASCII and no new slash", letter == 256);
}

static uint32_t random_state = 2463534242u;

static uint32_t next_random(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

/* Random changes of good packets: bits, whole bytes, a cut end and random bytes at the end. */
static void mutations(int count)
{
    enum { SEEDS = 16 };
    static uint8_t seeds[SEEDS][MAX_PACKET], packet[MAX_PACKET];
    int sizes[SEEDS], wide[SEEDS], i, k, other;

    for (i = 0; i < SEEDS; i += 2) {
        clear_world();
        for (k = 0; k < 6; k++)
            place(400 + k, 90 + k, 50 + k);
        sr_players[0].menu = i & 4 ? 10 : 0;
        for (k = 0; k < 8; k++) {
            Event *event = &sr_events[(sr_numofevents - 8 + k) & 0xffff];

            memset(event, 0, sizeof *event);
            event->type = (i * 4 + k) % 20;
            event->tick = sr_game_ticks;
            strcpy(event->message, "text");
        }
        wide[i] = wide[i + 1] = (i >> 1) & 1;
        sizes[i] = server_packets(wide[i], i, seeds[i], seeds[i + 1], &sizes[i + 1]);
    }
    clear_world();
    for (i = 0; i < count; i++) {
        int s = (int)(next_random() % SEEDS), size = sizes[s], edits = 1 + (int)(next_random() % 12);
        int first = wide[s] ? 6 : 5;

        memcpy(packet, seeds[s], (size_t)size);
        for (k = 0; k < edits && size > first; k++) {
            int at = first + (int)(next_random() % (uint32_t)(size - first));

            /* The number of the round and the tick stay whole in most packets, so the reader goes on. */
            if (packet[4] == 5 && at < first + 8 && (next_random() & 15) != 0)
                continue;
            if (next_random() & 1)
                packet[at] ^= (uint8_t)(1u << (next_random() & 7));
            else
                packet[at] = (uint8_t)next_random();
        }
        if ((next_random() & 7) == 0)
            size = first + (int)(next_random() % (uint32_t)(size - first + 1));
        if ((next_random() & 7) == 0)
            for (other = (int)(next_random() % 200); other > 0 && size < MAX_PACKET; other--)
                packet[size++] = (uint8_t)next_random();
        client_reads(own_socket, packet, size, wide[s]);
        client_eventsimulation();
    }
    check("mutations: the ring of the events stays in its table", sr_numofevents < 65536);
}

/* The code of the maps with values that only a hostile file has. */
static void maps(void)
{
    const Building *b = &sr_data_building;
    int block = 5, old = sr_data_area_block[block].size_z, i, clean = 1;
    uint8_t before[64];

    /* A block of 16 cells in a corner of a building that turns: its place comes before the first cell. */
    memset(sr_data_building.build_cells, 0, sizeof sr_data_building.build_cells);
    memset(sr_data_building.build_areas, 0, sizeof sr_data_building.build_areas);
    sr_data_building.build_size_x = sr_data_building.build_size_z = 2;
    sr_data_building.build_floors = 1;
    sr_data_area_block[block].size_z = 16;
    sr_data_building.build_cells[64].outer = 0x80000000u | (uint32_t)block;
    sr_data_building.build_cells[64].inner = 0x80000000u | (uint32_t)block;
    memcpy(before, (const uint8_t *)b->build_cells - sizeof before, sizeof before);
    building_rotatefloorplan();
    for (i = 0; i < (int)sizeof before; i++)
        clean &= before[i] == ((const uint8_t *)b->build_cells - sizeof before)[i];
    check("maps: a wide block does not go before the first cell", clean && b->build_cells[0].outer == 0);
    sr_data_area_block[block].size_z = old;
}

/* An empty password of the server gives nobody the rights of an administrator. */
static void admin(void)
{
    char text[64];

    clear_world();
    sr_option.password[0] = 0;
    strcpy(text, "/admin ");
    server_playermessage(1, text);
    check("admin: an empty password refuses", sr_players[1].is_admin == 0);
    strcpy(sr_option.password, "pw");
    strcpy(text, "/admin pw");
    server_playermessage(1, text);
    check("admin: the password works", sr_players[1].is_admin != 0);
    sr_option.password[0] = 0;
    clear_world();
}

int main(int argc, char **argv)
{
    int count = argc > 1 ? atoi(argv[1]) : 10000;
    uint16_t stranger_port;
    unsigned control;
    WSADATA wsa;

    if (argc > 2)
        random_state = (uint32_t)strtoul(argv[2], NULL, 0) | 1u;
    setvbuf(stdout, NULL, _IONBF, 0);
    _controlfp_s(&control, _PC_53, _MCW_PC);
    x87_init();
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return 1;
    own_socket = open_socket(&own_port);
    stranger_socket = open_socket(&stranger_port);
    sr_bsdsocket.enabled[0] = 1;
    sr_bsdsocket.handle[0] = (int)own_socket;
    sr_bsdsocket.addr_len = sizeof(struct sockaddr_in);
    sr_data_server.address = LOOPBACK;
    sr_data_server.port = own_port;
    sr_peer_api = peer_api;
    peer_version = WIRE_API;
    setupbody();
    os_srand(1);
    sr_game.round_number = 7;
    sr_numofevents = 100;
    /* No sound file is loaded, so no sound starts, but the reader of the events looks at the table of the sounds. */
    cl_data_audio_enabled = 1;

    round_trip("original peer", 0, 500, 100, 60);
    round_trip("wide peer", 1, 500, 700, 300);
    round_trip("wide peer, every index high", 1, SR_ITEM_CAPACITY - 1, SR_OBJECT_CAPACITY - 1, SR_HUMAN_CAPACITY - 1);
    voice_round_trip(0, 200, 150);
    voice_round_trip(1, SR_ITEM_CAPACITY - 1, 1500);
    short_packets(0);
    short_packets(1);
    inventories();
    events();
    shop_menu();
    small_fields();
    scene_packets();
    letters();
    texts_of_events();
    maps();
    admin();
    mutations(count);
    printf("%d checks, %d failed, %d mutations\n", checks, failures, count);
    return failures == 0 ? 0 : 1;
}
