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

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "area.h"
#include "client.h"
#include "content_limits.h"
#include "events.h"
#include "humans.h"
#include "logic.h"
#include "packet.h"
#include "server.h"
#include "setup/events.h"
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
    maps();
    admin();
    mutations(count);
    printf("%d checks, %d failed, %d mutations\n", checks, failures, count);
    return failures == 0 ? 0 : 1;
}
