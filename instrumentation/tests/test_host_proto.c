/* Tests of the host module: the ring and the answer, the policy, the HTTP calls and the reader of the
 * offer request. A fake disk gives the mods, and the offers go through offer_parse, the reader of
 * the client. It needs no game file, no socket and no window. Exit code 0 means that every check
 * passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fake_host_fs.h"
#include "../../src/common/asset_registry.h"
#include "../../src/common/sha256.h"
#include "../../src/common/utf8.h"
#include "../../src/host/host.h"
#include "../../src/host/host_head.h"

/* ---- helpers ---- */

static uint8_t random_counter;

static void test_random(void *user, uint8_t *out, size_t count)
{
    size_t i;

    (void)user;
    for (i = 0; i < count; i++)
        out[i] = (uint8_t)(++random_counter * 37u + 11u);
}

typedef struct PolicyLog {
    HostDecision vanilla;
    HostDecision overrosa;
    const char *reason;
    int calls;
    HostClient last;
} PolicyLog;

static PolicyLog policy_log;

static HostDecision test_policy(void *user, const HostClient *client, char reason[HOST_REASON_SIZE])
{
    PolicyLog *log = user;

    log->calls++;
    log->last = *client;
    if (log->reason != NULL)
        strcpy(reason, log->reason);
    return client->overrosa ? log->overrosa : log->vanilla;
}

static HostAddress address_of(int a, int b, int c, int d, int port)
{
    HostAddress address;

    memset(&address, 0, sizeof address);
    address.ip[0] = (uint8_t)a;
    address.ip[1] = (uint8_t)b;
    address.ip[2] = (uint8_t)c;
    address.ip[3] = (uint8_t)d;
    address.ip_length = 4;
    address.port = (uint16_t)port;
    return address;
}

static void make_join(uint8_t join[WIRE_JOIN_SIZE])
{
    memset(join, 0, WIRE_JOIN_SIZE);
    memcpy(join, "7DFP", 4);
    join[4] = WIRE_TYPE_JOIN;
}

static void build_disk(void)
{
    disk_clear();
    /* "cosmetic": one texture and one model, not required */
    disk_text("mods/cosmetic/mod.ini", "id=cosmetic\nname=Cosmetic\nversion=1.0\nformat=2\n");
    disk_file("mods/cosmetic/texture/desert01.png", png_header, 8, 100);
    disk_file("mods/cosmetic/model/item_ak47.csm", "CSMo", 4, 300);
    /* "world": a city, required */
    disk_text("mods/world/mod.ini", "id=world\nname=World\nversion=1.0\nformat=2\nrequired=true\n");
    disk_text("mods/world/data/city.sbc", "city");
}

static const char *proto_motd, *proto_icon;
static const HostPlugin proto_plugin_list[2] = {{"sv.bans", "Bans", "0.1.0"}, {"sv.shop", "Shop", "2.0.0"}};
static int proto_plugins, proto_hide;

static Host *start(HostPolicy policy)
{
    HostConfig config;

    memset(&config, 0, sizeof config);
    config.fs = &fake_fs;
    config.root = "mods";
    config.http_port = 4242;
    config.limits = offer_default_limits();
    config.policy = policy;
    config.policy_user = &policy_log;
    config.random = test_random;
    config.motd = proto_motd;
    config.plugins = proto_plugin_list;
    config.plugin_count = proto_plugins;
    config.hide_plugins = proto_hide;
    config.icon_path = proto_icon;
    return host_create(&config);
}

/* The bytes that the host adds to each game packet, and the bytes of a text in a packet. */
#define TOKEN_ITEM (2 + WIRE_TOKEN_SIZE)
#define TEXT_ITEM(text) (2 + sizeof(text) - 1)

static HostVerdict join_from(Host *host, const HostAddress *from, uint64_t now, HostReply *reply)
{
    uint8_t join[WIRE_JOIN_SIZE];

    make_join(join);
    return host_on_packet(host, from, join, sizeof join, now, reply);
}

static void answer_for(const WireRing *ring, WireAnswer *answer, int maps)
{
    memset(answer, 0, sizeof *answer);
    answer->wire_api = 1;
    answer->client[0] = 0;
    answer->client[1] = 1;
    answer->client[2] = 0;
    answer->flags = maps ? WIRE_ANSWER_CAN_LOAD_MAPS : 0;
    answer->number = ring->number;
    memcpy(answer->session, ring->session, WIRE_SESSION_SIZE);
}

/* Join, read the ring, answer it. Return 1 when the host is READY for the address. */
static int handshake(Host *host, const HostAddress *from, uint64_t now, int maps, WireRing *ring)
{
    HostReply reply;
    WireAnswer answer;
    uint8_t packet[WIRE_ANSWER_SIZE];

    if (join_from(host, from, now, &reply) != HOST_PACKET_HOST || !wire_ring_read(reply.data, reply.length, ring))
        return 0;
    answer_for(ring, &answer, maps);
    wire_answer_write(packet, sizeof packet, &answer);
    host_on_packet(host, from, packet, sizeof packet, now, &reply);
    return host_state(host, from) == HOST_STATE_READY;
}

static void session_text(const WireRing *ring, char text[17])
{
    static const char digits[] = "0123456789abcdef";
    int i;

    for (i = 0; i < 8; i++) {
        text[i * 2] = digits[ring->session[i] >> 4];
        text[i * 2 + 1] = digits[ring->session[i] & 15];
    }
    text[16] = 0;
}

static const char *const request_all =
    "{\"api\":4,\"client\":\"overrosa test\",\"limits\":{\"file\":16777216,\"mod\":67108864,\"total\":268435456,"
    "\"texture_pixels\":4096,\"sound_seconds\":30},\"kinds\":{\"texture\":[\"png\"],\"sound\":[\"wav\"],"
    "\"model\":[\"csm\"],\"map\":[\"sbc\",\"sbb\",\"sbl\"]},\"maps\":true,\"features\":[\"skin\"]}";

static HostHttpReply post_offer(Host *host, const HostAddress *from, const char *session, const char *body,
                                size_t body_length)
{
    HostHttpRequest request;
    HostHttpReply reply;

    memset(&request, 0, sizeof request);
    request.method = "POST";
    request.path = "/overrosa/v1/offer";
    request.session = session;
    request.body = (const unsigned char *)body;
    request.body_length = body_length;
    request.from = *from;
    host_http(host, &request, 1000, &reply);
    return reply;
}

static HostHttpReply get_asset(Host *host, const HostAddress *from, const char *session, const char *hash)
{
    HostHttpRequest request;
    HostHttpReply reply;
    char path[128];

    memset(&request, 0, sizeof request);
    snprintf(path, sizeof path, "/overrosa/v1/asset/%s", hash);
    request.method = "GET";
    request.path = path;
    request.session = session;
    request.from = *from;
    host_http(host, &request, 1000, &reply);
    return reply;
}

static void reply_free(HostHttpReply *reply)
{
    free(reply->body);
    reply->body = NULL;
}

/* ---- wire ---- */

static void test_wire(void)
{
    WireRing ring = {1, WIRE_RING_HAS_MODS, 0x01020304u, {1, 2, 3, 4, 5, 6, 7, 8}, 4242}, back;
    WireAnswer answer = {1, {0, 1, 2}, 1, 0xa0b0c0d0u, {9, 8, 7, 6, 5, 4, 3, 2}}, again;
    uint8_t data[WIRE_ANSWER_SIZE + 8];

    wire_ring_write(data, sizeof data, &ring);
    check("wire: ring size and type", wire_type(data, WIRE_RING_SIZE) == WIRE_TYPE_RING);
    check("wire: ring roundtrip", wire_ring_read(data, WIRE_RING_SIZE, &back) && back.wire_api == 1 &&
                                      back.flags == 1 && back.number == 0x01020304u &&
                                      memcmp(back.session, ring.session, 8) == 0 && back.http_port == 4242);
    check("wire: ring little endian", data[7] == 4 && data[10] == 1 && data[19] == (4242 & 255) && data[20] == (4242 >> 8));
    check("wire: ring too short", !wire_ring_read(data, WIRE_RING_SIZE - 1, &back));
    data[WIRE_RING_SIZE] = 50;
    data[WIRE_RING_SIZE + 1] = 0;
    check("wire: a longer ring with an unknown item is read", wire_ring_read(data, WIRE_RING_SIZE + 2, &back) && back.wire_api == 1);
    check("wire: a ring with half an item is bad", !wire_ring_read(data, WIRE_RING_SIZE + 1, &back));
    data[5] = 0;
    check("wire: ring api 0", !wire_ring_read(data, WIRE_RING_SIZE, &back));
    data[5] = 1;
    data[4] = 0x41;
    check("wire: ring wrong type", !wire_ring_read(data, WIRE_RING_SIZE, &back));
    data[4] = 0x40;
    data[0] = 'X';
    check("wire: ring wrong magic", !wire_ring_read(data, WIRE_RING_SIZE, &back) && wire_type(data, WIRE_RING_SIZE) == -1);

    wire_answer_write(data, sizeof data, &answer);
    check("wire: answer roundtrip", wire_answer_read(data, WIRE_ANSWER_SIZE, &again) && again.wire_api == 1 &&
                                        again.client[2] == 2 && again.flags == 1 && again.number == 0xa0b0c0d0u &&
                                        memcmp(again.session, answer.session, 8) == 0);
    check("wire: answer short", !wire_answer_read(data, WIRE_ANSWER_SIZE - 1, &again));
    check("wire: type needs 5 bytes", wire_type(data, 4) == -1);
}

/* ---- the ring and the answer ---- */

static void test_flow(void)
{
    Host *host;
    HostReply reply;
    HostAddress a = address_of(10, 0, 0, 1, 5000), b = address_of(10, 0, 0, 2, 5000);
    WireRing ring, ring2;
    WireAnswer answer;
    uint8_t packet[WIRE_ANSWER_SIZE];
    uint8_t game[8] = {'7', 'D', 'F', 'P', 5, 0, 0, 0};
    int i;

    /* a host with no mod and no policy gives everything to the game */
    disk_clear();
    host = start(NULL);
    check("flow: empty host passes the join", join_from(host, &a, 0, &reply) == HOST_PACKET_GAME && reply.length == 0);
    host_destroy(host);

    build_disk();
    host = start(NULL);
    check("flow: two mods", host_catalog(host)->mod_count == 2);
    check("flow: the first join is held and rung", join_from(host, &a, 0, &reply) == HOST_PACKET_HOST &&
                                                     reply.length == WIRE_RING_SIZE);
    check("flow: ring fields", wire_ring_read(reply.data, reply.length, &ring) && ring.wire_api == WIRE_API &&
                                   (ring.flags & WIRE_RING_HAS_MODS) && ring.http_port == 4242);
    check("flow: waiting", host_state(host, &a) == HOST_STATE_WAITING);
    for (i = 1; i < HOST_MAX_RINGS; i++) {
        check("flow: rings repeat", join_from(host, &a, (uint64_t)i * 100, &reply) == HOST_PACKET_HOST &&
                                        wire_ring_read(reply.data, reply.length, &ring2) &&
                                        ring2.number == ring.number && memcmp(ring2.session, ring.session, 8) == 0);
    }
    check("flow: other address, other token", join_from(host, &b, 0, &reply) == HOST_PACKET_HOST &&
                                                  wire_ring_read(reply.data, reply.length, &ring2) &&
                                                  memcmp(ring2.session, ring.session, 8) != 0);
    check("flow: a game packet from a waiting peer goes to the game",
          host_on_packet(host, &a, game, sizeof game, 600, &reply) == HOST_PACKET_GAME);
    check("flow: vanilla after the rings", join_from(host, &a, 600, &reply) == HOST_PACKET_GAME && reply.length == 0 &&
                                               host_state(host, &a) == HOST_STATE_PASSED);
    check("flow: vanilla stays in", join_from(host, &a, 700, &reply) == HOST_PACKET_GAME);

    /* an answer for the other peer is ignored */
    answer_for(&ring2, &answer, 1);
    wire_answer_write(packet, sizeof packet, &answer);
    host_on_packet(host, &a, packet, sizeof packet, 800, &reply);
    check("flow: answer after the vanilla decision is ignored", host_state(host, &a) == HOST_STATE_PASSED);
    host_on_packet(host, &b, packet, sizeof packet, 800, &reply);
    check("flow: answer with the right token", host_state(host, &b) == HOST_STATE_READY);
    check("flow: a ready peer joins", join_from(host, &b, 900, &reply) == HOST_PACKET_GAME);
    check("flow: an answer is never for the game", host_on_packet(host, &b, packet, sizeof packet, 900, &reply) == HOST_PACKET_HOST);
    host_destroy(host);

    /* wrong number, wrong session, wrong size, wrong api, wrong address, no ring first */
    host = start(NULL);
    join_from(host, &a, 0, &reply);
    wire_ring_read(reply.data, reply.length, &ring);
    answer_for(&ring, &answer, 0);
    answer.number++;
    wire_answer_write(packet, sizeof packet, &answer);
    host_on_packet(host, &a, packet, sizeof packet, 10, &reply);
    check("flow: wrong number", host_state(host, &a) == HOST_STATE_WAITING);
    answer_for(&ring, &answer, 0);
    answer.session[7] ^= 1;
    wire_answer_write(packet, sizeof packet, &answer);
    host_on_packet(host, &a, packet, sizeof packet, 10, &reply);
    check("flow: wrong session", host_state(host, &a) == HOST_STATE_WAITING);
    answer_for(&ring, &answer, 0);
    wire_answer_write(packet, sizeof packet, &answer);
    host_on_packet(host, &a, packet, sizeof packet - 1, 10, &reply);
    check("flow: wrong size", host_state(host, &a) == HOST_STATE_WAITING);
    answer.wire_api = 0;
    wire_answer_write(packet, sizeof packet, &answer);
    host_on_packet(host, &a, packet, sizeof packet, 10, &reply);
    check("flow: api 0", host_state(host, &a) == HOST_STATE_WAITING);
    answer_for(&ring, &answer, 0);
    wire_answer_write(packet, sizeof packet, &answer);
    host_on_packet(host, &b, packet, sizeof packet, 10, &reply);
    check("flow: answer from an address with no ring", host_state(host, &b) == HOST_STATE_NONE);
    check("flow: a ring from a peer is dropped", host_on_packet(host, &b, ((uint8_t[WIRE_RING_SIZE]){'7', 'D', 'F', 'P', 0x40, 1}),
                                                                 WIRE_RING_SIZE, 10, &reply) == HOST_PACKET_HOST);
    host_on_packet(host, &a, packet, sizeof packet, 10, &reply);
    check("flow: then the right answer", host_state(host, &a) == HOST_STATE_READY);
    host_on_packet(host, &a, packet, sizeof packet, 10, &reply);
    check("flow: an answer twice does nothing", host_state(host, &a) == HOST_STATE_READY);
    check("flow: a join of the wrong size goes to the game", host_on_packet(host, &b, (uint8_t *)"7DFP\x02", 5, 10, &reply) == HOST_PACKET_GAME &&
                                                               host_state(host, &b) == HOST_STATE_NONE);
    check("flow: a packet with another magic goes to the game", host_on_packet(host, &b, (uint8_t *)"HELLO", 5, 10, &reply) == HOST_PACKET_GAME);
    host_destroy(host);
}

static void test_tables(void)
{
    Host *host;
    HostReply reply;
    HostAddress a;
    int i, rung = 0;

    build_disk();
    host = start(NULL);
    /* one IP with many ports that all wait: only HOST_WAITING_PER_IP get a ring */
    for (i = 0; i < HOST_WAITING_PER_IP + 10; i++) {
        a = address_of(10, 1, 1, 1, 6000 + i);
        if (join_from(host, &a, 0, &reply) == HOST_PACKET_HOST && reply.length > 0)
            rung++;
    }
    check("tables: one IP is limited", rung == HOST_WAITING_PER_IP);
    a = address_of(10, 1, 1, 2, 6000);
    check("tables: another IP is not", join_from(host, &a, 0, &reply) == HOST_PACKET_HOST && reply.length > 0);

    /* a full table drops the oldest entry */
    for (i = 0; i < HOST_MAX_ENTRIES + 20; i++) {
        a = address_of(20, i >> 8, i & 255, 1, 7000);
        join_from(host, &a, 100 + (uint64_t)i, &reply);
    }
    a = address_of(20, 0, 0, 1, 7000);
    check("tables: the oldest is gone", host_state(host, &a) == HOST_STATE_NONE);
    a = address_of(20, 1, 0, 1, 7000);
    check("tables: a late one stays", host_state(host, &a) == HOST_STATE_WAITING);

    /* an old entry starts again */
    a = address_of(30, 0, 0, 1, 1);
    join_from(host, &a, 1000, &reply);
    check("tables: waiting", host_state(host, &a) == HOST_STATE_WAITING);
    join_from(host, &a, 1000 + HOST_ENTRY_LIFE_MS + 1, &reply);
    check("tables: an entry that is too old is new", reply.length == WIRE_RING_SIZE);
    host_destroy(host);
}

/* A peer that finishes its handshake. With no answer, the fifth ring ends it and a vanilla client passes. */
static void pass_vanilla(Host *host, const HostAddress *a, uint64_t now)
{
    HostReply reply;
    int i;

    for (i = 0; i <= HOST_MAX_RINGS; i++)
        join_from(host, a, now, &reply);
}

static Host *start_limits(int per_ip, int per_block, int waiting_ip, int waiting_block)
{
    HostConfig config;

    memset(&config, 0, sizeof config);
    config.fs = &fake_fs;
    config.root = "mods";
    config.http_port = 4242;
    config.limits = offer_default_limits();
    config.random = test_random;
    config.limit_per_ip = per_ip;
    config.limit_per_block = per_block;
    config.limit_waiting_per_ip = waiting_ip;
    config.limit_waiting_per_block = waiting_block;
    return host_create(&config);
}

/* A server with 128 players: a LAN party with all of them behind one address, and a block with all of them. */
static void test_many_players(void)
{
    Host *host;
    HostReply reply;
    HostAddress a;
    int i, in = 0;

    build_disk();
    host = start(NULL);
    /* 128 players behind one IP, one after the other: every one gets in */
    for (i = 0; i < HOST_PER_IP; i++) {
        a = address_of(90, 0, 0, 1, 4000 + i);
        pass_vanilla(host, &a, (uint64_t)i * 10);
        if (host_state(host, &a) == HOST_STATE_PASSED)
            in++;
    }
    check("players: 128 players behind one IP all get in", in == HOST_PER_IP);
    a = address_of(90, 0, 0, 1, 9000);
    check("players: the next one is refused", join_from(host, &a, 5000, &reply) == HOST_PACKET_HOST && reply.length == 0);
    host_destroy(host);

    /* 128 players in one /24, all of them at the same moment: the first ones wait, the others try again */
    host = start(NULL);
    in = 0;
    for (i = 0; i < HOST_PER_BLOCK; i++) {
        a = address_of(91, 0, 0, 1 + i, 4000);
        if (join_from(host, &a, 0, &reply) == HOST_PACKET_HOST && reply.length > 0)
            in++;
    }
    check("players: a burst of 128 in one block starts only the waiting limit", in == HOST_WAITING_PER_BLOCK);
    for (i = 0; i < HOST_WAITING_PER_BLOCK; i++) {
        a = address_of(91, 0, 0, 1 + i, 4000);
        pass_vanilla(host, &a, 100);
    }
    in = 0;
    for (i = HOST_WAITING_PER_BLOCK; i < 2 * HOST_WAITING_PER_BLOCK; i++) {
        a = address_of(91, 0, 0, 1 + i, 4000);
        if (join_from(host, &a, 200, &reply) == HOST_PACKET_HOST && reply.length > 0)
            in++;
    }
    check("players: when the first ones are in, the next ones start", in == HOST_WAITING_PER_BLOCK);
    host_destroy(host);
}

static void test_limit_config(void)
{
    Host *host;
    HostReply reply;
    HostAddress a;
    int i, rung = 0;

    build_disk();
    /* a limit of the config replaces the default, and a wrong value is kept in range */
    host = start_limits(0, 0, 3, 0);
    for (i = 0; i < 10; i++) {
        a = address_of(92, 0, 0, 1, 4000 + i);
        if (join_from(host, &a, 0, &reply) == HOST_PACKET_HOST && reply.length > 0)
            rung++;
    }
    check("config: the waiting limit of one IP is 3", rung == 3);
    host_destroy(host);

    host = start_limits(-5, 1000000, -1, 1000000);
    rung = 0;
    for (i = 0; i < 3; i++) {
        a = address_of(92, 0, 1, 1, 4000 + i);
        if (join_from(host, &a, 0, &reply) == HOST_PACKET_HOST && reply.length > 0)
            rung++;
    }
    check("config: a negative limit becomes 1", rung == 1);
    host_destroy(host);

    host = start_limits(0, 2, 0, 0);
    rung = 0;
    for (i = 0; i < 5; i++) {
        a = address_of(92, 0, 2, 1 + i, 4000);
        pass_vanilla(host, &a, 0);
        if (host_state(host, &a) != HOST_STATE_NONE)
            rung++;
    }
    check("config: the block limit of 2 counts the entries that are over", rung == 2);
    host_destroy(host);
}

/* A flood of finished entries from one block does not push out the entries of other blocks. */
static void test_flood_finished(void)
{
    Host *host;
    HostAddress a, real;
    int i, b;

    build_disk();
    host = start(NULL);
    real = address_of(93, 0, 0, 1, 5000);
    pass_vanilla(host, &real, 0);
    for (b = 0; b < 40; b++)
        for (i = 0; i < 40; i++) {
            a = address_of(94, 0, b, 1 + i, 7000);
            pass_vanilla(host, &a, 1 + (uint64_t)(b * 40 + i));
        }
    check("flood: a finished peer of another block stays", host_state(host, &real) == HOST_STATE_PASSED);
    host_destroy(host);
}

/* A flood of joins: the table of peers keeps the entries of other peers. */
static void test_flood(void)
{
    Host *host;
    HostReply reply;
    HostAddress a, real;
    int i, rung = 0, attackers = 0;

    build_disk();
    host = start(NULL);
    /* one network block gets HOST_WAITING_PER_BLOCK waiting entries and no more */
    for (i = 0; i < 100; i++) {
        a = address_of(40, 2, 2, 1 + i, 6000);
        if (join_from(host, &a, 0, &reply) == HOST_PACKET_HOST && reply.length > 0)
            rung++;
    }
    check("flood: one network block is limited", rung == HOST_WAITING_PER_BLOCK);
    a = address_of(40, 2, 3, 1, 6000);
    check("flood: the next block is not limited", join_from(host, &a, 0, &reply) == HOST_PACKET_HOST && reply.length > 0);
    host_destroy(host);

    /* a full table drops the entry of the block with the most entries */
    host = start(NULL);
    for (i = 0; i < HOST_MAX_ENTRIES; i++) {
        a = address_of(50, 0, i / HOST_WAITING_PER_BLOCK, 1 + i % HOST_WAITING_PER_BLOCK, 6000);
        join_from(host, &a, 100 + (uint64_t)i, &reply);
    }
    a = address_of(60, 0, 0, 1, 6000);
    check("flood: a new peer gets a ring in a full table", join_from(host, &a, 1000, &reply) == HOST_PACKET_HOST && reply.length > 0);
    check("flood: the new peer is kept", host_state(host, &a) == HOST_STATE_WAITING);
    a = address_of(50, 0, 0, 1, 6000);
    check("flood: the oldest entry of a full block is gone", host_state(host, &a) == HOST_STATE_NONE);
    a = address_of(50, 0, HOST_MAX_ENTRIES / HOST_WAITING_PER_BLOCK - 1, HOST_WAITING_PER_BLOCK, 6000);
    check("flood: the newest entry stays", host_state(host, &a) == HOST_STATE_WAITING);
    host_destroy(host);

    /* a flood from 80 blocks does not drop a peer that joined before it */
    host = start(NULL);
    real = address_of(70, 0, 0, 1, 5000);
    join_from(host, &real, 0, &reply);
    for (i = 0; i < 3000; i++) {
        a = address_of(60, 1, i % 80, 1 + (i / 80) % 200, 7000 + i % 9);
        join_from(host, &a, 1 + (uint64_t)i, &reply);
        if (host_state(host, &a) == HOST_STATE_WAITING)
            attackers++;
    }
    check("flood: the flood did fill the table", attackers > HOST_MAX_ENTRIES / 2);
    check("flood: a peer that came first is kept", host_state(host, &real) == HOST_STATE_WAITING);
    a = address_of(80, 0, 0, 1, 5000);
    check("flood: a peer that comes in the flood gets a ring", join_from(host, &a, 4000, &reply) == HOST_PACKET_HOST && reply.length > 0);
    check("flood: and it is kept", host_state(host, &a) == HOST_STATE_WAITING && host_state(host, &real) == HOST_STATE_WAITING);
    host_destroy(host);
}

/* ---- the HTTP head ---- */

/* Read a head from a text with a given body length. Return the status that the reader gives. */
static int head_of(const char *text, size_t body, HostHead *head)
{
    char buffer[2048];
    size_t length = strlen(text);

    memcpy(buffer, text, length);
    memset(buffer + length, 'x', body);
    length += body;
    buffer[length] = 0;
    return host_head_parse(buffer, length, 16 * 1024, head);
}

static void test_head(void)
{
    HostHead head;
    char big[600];

    check("head: a good request", head_of("POST /overrosa/v1/offer HTTP/1.1\r\nHost: a\r\nX-OverRosa-Session: abc\r\nContent-Length: 5\r\n\r\n", 5, &head) == 0 &&
                                      strcmp(head.method, "POST") == 0 && strcmp(head.path, "/overrosa/v1/offer") == 0 &&
                                      strcmp(head.session, "abc") == 0 && head.content_length == 5);
    check("head: the size of the head", head_of("GET /a HTTP/1.0\r\n\r\n", 0, &head) == 0 && head.head_size == 19 && head.content_length == 0);
    check("head: no empty line yet", head_of("GET /a HTTP/1.1\r\nHost: a\r\n", 0, &head) == HOST_HEAD_MORE &&
                                         head_of("", 0, &head) == HOST_HEAD_MORE);
    check("head: names are not case sensitive", head_of("GET /a HTTP/1.1\r\nx-overrosa-session: s\r\ncontent-length: 2\r\n\r\n", 2, &head) == 0 &&
                                                   strcmp(head.session, "s") == 0 && head.content_length == 2);
    check("head: HTTP/1.1 keeps the connection", head_of("GET /a HTTP/1.1\r\n\r\n", 0, &head) == 0 && head.close == 0);
    check("head: HTTP/1.0 closes it", head_of("GET /a HTTP/1.0\r\n\r\n", 0, &head) == 0 && head.close == 1);
    check("head: Connection: close", head_of("GET /a HTTP/1.1\r\nConnection: close\r\n\r\n", 0, &head) == 0 && head.close == 1);
    check("head: Connection with no case and a list", head_of("GET /a HTTP/1.1\r\nconnection: TE, Close\r\n\r\n", 0, &head) == 0 && head.close == 1);
    check("head: Connection: keep-alive", head_of("GET /a HTTP/1.1\r\nConnection: keep-alive\r\n\r\n", 0, &head) == 0 && head.close == 0);
    check("head: a word that holds close is not close", head_of("GET /a HTTP/1.1\r\nConnection: closer\r\n\r\n", 0, &head) == 0 && head.close == 0);
    check("head: a bad request line", head_of("GET\r\n\r\n", 0, &head) == 400 && head_of("GET /a\r\n\r\n", 0, &head) == 400 &&
                                          head_of("GET  HTTP/1.1\r\n\r\n", 0, &head) == 400);
    check("head: a bad version", head_of("GET /a HTTP/2\r\n\r\n", 0, &head) == 400 && head_of("GET /a HTTP/1.1 x\r\n\r\n", 0, &head) == 400);
    memset(big, 'a', sizeof big);
    big[sizeof big - 1] = 0;
    {
        char text[800];

        snprintf(text, sizeof text, "GET /%s HTTP/1.1\r\n\r\n", big);
        check("head: a long path", head_of(text, 0, &head) == 400);
        snprintf(text, sizeof text, "GET /a HTTP/1.1\r\nX-OverRosa-Session: %s\r\n\r\n", big);
        check("head: a long session", head_of(text, 0, &head) == 400);
        snprintf(text, sizeof text, "%s /a HTTP/1.1\r\n\r\n", "ABCDEFGH");
        check("head: a long method", head_of(text, 0, &head) == 400);
    }
    check("head: a header with no colon", head_of("GET /a HTTP/1.1\r\nHost\r\n\r\n", 0, &head) == 400);
    check("head: Content-Length twice", head_of("POST /a HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 1\r\n\r\n", 1, &head) == 400);
    check("head: Content-Length that is not a number", head_of("POST /a HTTP/1.1\r\nContent-Length: -1\r\n\r\n", 0, &head) == 400 &&
                                                          head_of("POST /a HTTP/1.1\r\nContent-Length: 1x\r\n\r\n", 0, &head) == 400 &&
                                                          head_of("POST /a HTTP/1.1\r\nContent-Length:\r\n\r\n", 0, &head) == 400);
    check("head: Content-Length too big", head_of("POST /a HTTP/1.1\r\nContent-Length: 16385\r\n\r\n", 0, &head) == 413 &&
                                             head_of("POST /a HTTP/1.1\r\nContent-Length: 99999999999999999999\r\n\r\n", 0, &head) == 413 &&
                                             head_of("POST /a HTTP/1.1\r\nContent-Length: 16384\r\n\r\n", 0, &head) == 0);
    check("head: chunked and Expect are refused", head_of("POST /a HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n", 0, &head) == 400 &&
                                                      head_of("POST /a HTTP/1.1\r\nExpect: 100-continue\r\n\r\n", 0, &head) == 400);
    check("head: more bytes than the body says", head_of("POST /a HTTP/1.1\r\nContent-Length: 2\r\n\r\n", 3, &head) == 400 &&
                                                     head_of("GET /a HTTP/1.1\r\n\r\n", 1, &head) == 400);
    check("head: fewer bytes than the body says is fine", head_of("POST /a HTTP/1.1\r\nContent-Length: 9\r\n\r\n", 2, &head) == 0 &&
                                                              head.content_length == 9);
}

/* ---- the policy ---- */

static void test_policy_calls(void)
{
    Host *host;
    HostReply reply;
    HostAddress a = address_of(10, 0, 0, 1, 5000), b = address_of(10, 0, 0, 2, 5000), c = address_of(10, 0, 0, 3, 5000);
    WireRing ring;
    int i;

    build_disk();

    /* the answer of an OverRosa client: client info */
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_ACCEPT;
    host = start(test_policy);
    check("policy: handshake", handshake(host, &a, 0, 1, &ring));
    check("policy: called once, with the client", policy_log.calls == 1 && policy_log.last.overrosa &&
                                                      policy_log.last.api == 1 && policy_log.last.version[1] == 1 &&
                                                      policy_log.last.can_load_maps);
    check("policy: the address", policy_log.last.address.port == 5000 && policy_log.last.address.ip[3] == 1);
    check("policy: accept lets the join in", join_from(host, &a, 10, &reply) == HOST_PACKET_GAME);
    check("policy: not asked again", policy_log.calls == 1);
    handshake(host, &b, 0, 0, &ring);
    check("policy: no maps", policy_log.calls == 2 && !policy_log.last.can_load_maps);

    /* a vanilla client */
    policy_log.vanilla = HOST_IGNORE;
    for (i = 0; i < HOST_MAX_RINGS; i++)
        join_from(host, &c, (uint64_t)i, &reply);
    check("policy: vanilla not asked during the rings", policy_log.calls == 2);
    check("policy: vanilla ignore lets the join in", join_from(host, &c, 10, &reply) == HOST_PACKET_GAME &&
                                                         policy_log.calls == 3 && !policy_log.last.overrosa);
    host_destroy(host);

    /* HOLD and REFUSE for a vanilla client */
    {
        HostDecision decisions[2] = {HOST_HOLD, HOST_REFUSE};
        HostState states[2] = {HOST_STATE_HELD, HOST_STATE_REFUSED};
        uint8_t game[5] = {'7', 'D', 'F', 'P', 5};
        int k;

        for (k = 0; k < 2; k++) {
            memset(&policy_log, 0, sizeof policy_log);
            policy_log.vanilla = decisions[k];
            host = start(test_policy);
            for (i = 0; i < HOST_MAX_RINGS; i++)
                join_from(host, &a, (uint64_t)i, &reply);
            check("policy: vanilla join dropped", join_from(host, &a, 10, &reply) == HOST_PACKET_HOST && reply.length == 0);
            check("policy: vanilla state", host_state(host, &a) == states[k]);
            check("policy: later joins dropped", join_from(host, &a, 20, &reply) == HOST_PACKET_HOST);
            check("policy: other packets dropped", host_on_packet(host, &a, game, sizeof game, 30, &reply) == HOST_PACKET_HOST);
            host_destroy(host);
        }
    }

    /* a policy that returns a wrong value refuses */
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = (HostDecision)99;
    host = start(test_policy);
    handshake(host, &a, 0, 1, &ring);
    check("policy: a wrong decision refuses", join_from(host, &a, 10, &reply) == HOST_PACKET_HOST);
    host_destroy(host);

    /* a policy and no mod: the host still rings */
    disk_clear();
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.vanilla = HOST_ACCEPT;
    host = start(test_policy);
    check("policy: a policy with no mod rings", join_from(host, &a, 0, &reply) == HOST_PACKET_HOST &&
                                                    reply.length == WIRE_RING_SIZE &&
                                                    (reply.data[6] & WIRE_RING_HAS_MODS) == 0);
    host_destroy(host);
}

/* ---- HTTP ---- */

static void test_http_offer(void)
{
    Host *host;
    HostAddress a = address_of(10, 0, 0, 1, 5000), other = address_of(10, 0, 0, 9, 5000);
    WireRing ring;
    char session[17];
    HostHttpReply reply;
    Offer offer;
    OfferLimits limits = offer_default_limits();
    HostHttpRequest request;

    build_disk();
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_ACCEPT;
    host = start(test_policy);
    check("http: handshake", handshake(host, &a, 0, 1, &ring));
    session_text(&ring, session);

    reply = post_offer(host, &a, NULL, request_all, strlen(request_all));
    check("http: no session header is 403", reply.status == 403);
    reply_free(&reply);
    reply = post_offer(host, &a, "0123456789abcdef", request_all, strlen(request_all));
    check("http: wrong session is 403", reply.status == 403);
    reply_free(&reply);
    reply = post_offer(host, &a, "xyz", request_all, strlen(request_all));
    check("http: bad session text is 403", reply.status == 403);
    reply_free(&reply);
    reply = post_offer(host, &other, session, request_all, strlen(request_all));
    check("http: another IP is 403", reply.status == 403);
    reply_free(&reply);

    reply = post_offer(host, &a, session, request_all, strlen(request_all));
    check("http: offer 200", reply.status == 200 && reply.body != NULL && strcmp(reply.content_type, "application/json") == 0);
    check("http: the offer passes the reader", offer_parse((const char *)reply.body, reply.body_length, &limits, &offer) == OFFER_ERR_NONE);
    check("http: both mods", offer.mod_count == 2 && strcmp(offer.mods[0].id, "cosmetic") == 0 && offer.mods[1].sim);
    offer_free(&offer);
    reply_free(&reply);

    reply = post_offer(host, &a, session, "{", 1);
    check("http: broken JSON is 400", reply.status == 400);
    reply_free(&reply);
    reply = post_offer(host, &a, session, "{\"api\":1}", 9);
    check("http: no limits is 400", reply.status == 400);
    reply_free(&reply);
    {
        static unsigned char big[HOST_REQUEST_MAX_BYTES + 1];

        memset(big, ' ', sizeof big);
        request.method = "POST";
        request.path = "/overrosa/v1/offer";
        request.session = session;
        request.body = big;
        request.body_length = sizeof big;
        request.from = a;
        host_http(host, &request, 1000, &reply);
        check("http: a body that is too big is 413", reply.status == 413);
        reply_free(&reply);
    }

    request.method = "GET";
    request.body_length = 0;
    host_http(host, &request, 1000, &reply);
    check("http: GET on the offer is 405", reply.status == 405);
    reply_free(&reply);
    request.path = "/overrosa/v1/nothing";
    host_http(host, &request, 1000, &reply);
    check("http: unknown path is 404", reply.status == 404);
    reply_free(&reply);
    request.path = "/";
    host_http(host, &request, 1000, &reply);
    check("http: root is 404", reply.status == 404);
    reply_free(&reply);
    request.method = NULL;
    host_http(host, &request, 1000, &reply);
    check("http: no method is 400", reply.status == 400);
    reply_free(&reply);
    host_destroy(host);
}

/* One offer with a request that has other limits. Return the parsed status. */
static OfferStatus offer_for(const char *request_text, Offer *offer, char *reason_out)
{
    Host *host;
    HostAddress a = address_of(10, 0, 0, 1, 5000);
    WireRing ring;
    char session[17];
    HostHttpReply reply;
    OfferLimits limits = offer_default_limits();
    OfferStatus status = OFFER_STATUS_NONE;

    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_ACCEPT;
    host = start(test_policy);
    handshake(host, &a, 0, 1, &ring);
    session_text(&ring, session);
    reply = post_offer(host, &a, session, request_text, strlen(request_text));
    memset(offer, 0, sizeof *offer);
    if (reply.status == 200 && offer_parse((const char *)reply.body, reply.body_length, &limits, offer) == OFFER_ERR_NONE) {
        status = offer->status;
        if (reason_out != NULL)
            strcpy(reason_out, offer->reason);
    } else {
        status = (OfferStatus)99;
    }
    reply_free(&reply);
    host_destroy(host);
    return status;
}

/* A mod needs API 2 (a building of version 1010) or API 4 (a file of records). An older client gets a clear reason, a newer
 * one gets the offer. The offer says the highest API of its mods. */
static void test_api_gate(void)
{
    static const unsigned char version_1010[4] = {0xf2, 3, 0, 0};
    static const char *const requests[] = {
        "{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000},\"kinds\":{\"map\":[\"sbb\"]},\"maps\":true}",
        "{\"api\":2,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000},\"kinds\":{\"map\":[\"sbb\"]},\"maps\":true}",
        "{\"api\":4,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000},\"kinds\":{\"map\":[\"sbb\"]},\"maps\":true}"};
    Offer offer;
    char reason[129] = "";
    OfferStatus status;

    disk_clear();
    disk_text("mods/chunky/mod.ini", "id=chunky\nname=Chunky\nversion=1.0\nformat=2\nrequired=true\n");
    disk_file("mods/chunky/data/building/shop.sbb", version_1010, 4, 472);
    status = offer_for(requests[0], &offer, reason);
    check("api gate: a client of API 1 is told to update", status == OFFER_STATUS_INCOMPATIBLE && strstr(reason, "API 2") != NULL);
    offer_free(&offer);
    status = offer_for(requests[1], &offer, reason);
    check("api gate: a client of API 2 gets the offer, with api 2", status == OFFER_STATUS_OK && offer.api == 2 && offer.mod_count == 1);
    offer_free(&offer);

    disk_text("mods/records/mod.ini", "id=records\nname=Records\nversion=1.0\nformat=2\nrequired=true\n");
    disk_text("mods/records/content/a.ini", "[knife]\ntype=item\nmass=1\nsize=1,1,1\n");
    status = offer_for(requests[1], &offer, reason);
    check("api gate: a client of API 2 gets no records", status == OFFER_STATUS_INCOMPATIBLE && strstr(reason, "API 4") != NULL);
    offer_free(&offer);
    status = offer_for(requests[2], &offer, reason);
    check("api gate: the offer says the highest API of its mods", status == OFFER_STATUS_OK && offer.api == 4 && offer.mod_count == 2 &&
                                                                       offer.records.size > 0);
    offer_free(&offer);
}

/* The records file: a client of the offer gets the bytes by the hash, alone or in a batch, and no other session does. */
static void test_records(void)
{
    static const char text[] = "[knife]\ntype=item\nmass=1\nsize=1,1,1\nprice=77\n";
    Host *host;
    HostAddress a = address_of(10, 0, 0, 1, 5000);
    WireRing ring;
    char session[17], digest[65];
    HostHttpReply reply;
    Offer offer;
    OfferLimits limits = offer_default_limits();

    disk_clear();
    disk_text("mods/records/mod.ini", "id=records\nname=Records\nversion=1.0\nformat=2\nrequired=true\n");
    disk_text("mods/records/content/a.ini", text);
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_ACCEPT;
    host = start(test_policy);
    handshake(host, &a, 0, 1, &ring);
    session_text(&ring, session);
    memset(&offer, 0, sizeof offer);
    sha256_buffer(text, strlen(text), digest);
    reply = get_asset(host, &a, session, digest);
    check("records: no file before the offer", reply.status != 200);
    reply_free(&reply);
    reply = post_offer(host, &a, session, request_all, strlen(request_all));
    check("records: the offer reads", reply.status == 200 &&
                                          offer_parse((const char *)reply.body, reply.body_length, &limits, &offer) == OFFER_ERR_NONE);
    reply_free(&reply);
    check("records: a mod with only records has no file", offer.mod_count == 1 && offer.mods[0].file_count == 0 && offer.records.size > 0);
    reply = get_asset(host, &a, session, offer.records.sha256);
    check("records: the file of the offer", reply.status == 200 && reply.body != NULL && reply.body_length == offer.records.size);
    if (reply.status == 200 && reply.body != NULL) {
        sha256_buffer(reply.body, reply.body_length, digest);
        check("records: the bytes have the hash", strcmp(digest, offer.records.sha256) == 0);
        check("records: the text has a number and a price", memcmp(reply.body, "; ", 2) == 0 && strstr((const char *)reply.body, "number=27") != NULL &&
                                                                 strstr((const char *)reply.body, "price") != NULL);
    }
    reply_free(&reply);
    sha256_buffer(text, strlen(text), digest);
    reply = get_asset(host, &a, session, digest);
    check("records: the file of the mod is not served", reply.status == 404);
    reply_free(&reply);
    reply = get_asset(host, &a, "0123456789abcdef", offer.records.sha256);
    check("records: another session gets nothing", reply.status != 200);
    reply_free(&reply);
    offer_free(&offer);
    host_destroy(host);
}

static void test_client_fit(void)
{
    Offer offer;
    char reason[129] = "";
    OfferStatus status;

    build_disk();
    /* file limit under the world file does not matter (4 bytes), but the model file (300) is above 200 */
    status = offer_for("{\"api\":1,\"limits\":{\"file\":200,\"mod\":1000000,\"total\":1000000},"
                       "\"kinds\":{\"texture\":[\"png\"],\"model\":[\"csm\"],\"map\":[\"sbc\"]},\"maps\":true}",
                       &offer, reason);
    check("fit: a cosmetic mod with a big file is left out", status == OFFER_STATUS_OK && offer.mod_count == 1 &&
                                                                strcmp(offer.mods[0].id, "world") == 0);
    offer_free(&offer);

    status = offer_for("{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000},"
                       "\"kinds\":{\"texture\":[\"png\"],\"map\":[\"sbc\"]},\"maps\":true}",
                       &offer, reason);
    check("fit: a kind that the client cannot load leaves the mod out", status == OFFER_STATUS_OK &&
                                                                          offer.mod_count == 1 &&
                                                                          strcmp(offer.mods[0].id, "world") == 0);
    offer_free(&offer);

    status = offer_for("{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000},"
                       "\"kinds\":{\"texture\":[\"png\"],\"model\":[\"csm\"]},\"maps\":true}",
                       &offer, reason);
    check("fit: a required map the client cannot load is incompatible", status == OFFER_STATUS_INCOMPATIBLE &&
                                                                          strstr(reason, "world") != NULL);

    status = offer_for("{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000},"
                       "\"kinds\":{\"texture\":[\"png\"],\"model\":[\"csm\"],\"map\":[\"sbc\"]},\"maps\":false}",
                       &offer, reason);
    check("fit: a client that loads no maps is incompatible", status == OFFER_STATUS_INCOMPATIBLE);

    status = offer_for("{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":3,\"total\":1000000},"
                       "\"kinds\":{\"texture\":[\"png\"],\"model\":[\"csm\"],\"map\":[\"sbc\"]},\"maps\":true}",
                       &offer, reason);
    check("fit: a client too small for a required mod is incompatible", status == OFFER_STATUS_INCOMPATIBLE);

    status = offer_for("{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":402},"
                       "\"kinds\":{\"texture\":[\"png\"],\"model\":[\"csm\"],\"map\":[\"sbc\"]},\"maps\":true}",
                       &offer, reason);
    check("fit: the total limit leaves the next mod out or refuses", status == OFFER_STATUS_INCOMPATIBLE);

    status = offer_for("{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000}}", &offer, reason);
    check("fit: no kinds and no maps: incompatible (the world mod is required)", status == OFFER_STATUS_INCOMPATIBLE);

    /* only a cosmetic mod: a client that loads nothing gets "none" */
    disk_clear();
    disk_text("mods/cosmetic/mod.ini", "id=cosmetic\nname=Cosmetic\nversion=1.0\nformat=2\n");
    disk_file("mods/cosmetic/texture/desert01.png", png_header, 8, 100);
    status = offer_for("{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000}}", &offer, reason);
    check("fit: nothing fits and nothing is required: none", status == OFFER_STATUS_NONE && offer.mod_count == 0);
    offer_free(&offer);
}

static void test_decisions_in_offer(void)
{
    HostDecision decisions[3] = {HOST_IGNORE, HOST_HOLD, HOST_REFUSE};
    OfferStatus wanted[3] = {OFFER_STATUS_NONE, OFFER_STATUS_NONE, OFFER_STATUS_INCOMPATIBLE};
    int k;

    build_disk();
    for (k = 0; k < 3; k++) {
        Host *host;
        HostAddress a = address_of(10, 0, 0, 1, 5000);
        WireRing ring;
        char session[17];
        HostHttpReply reply;
        Offer offer;
        OfferLimits limits = offer_default_limits();
        HostReply udp;

        memset(&offer, 0, sizeof offer);
        memset(&policy_log, 0, sizeof policy_log);
        policy_log.overrosa = decisions[k];
        policy_log.reason = k == 2 ? "Not on the list." : NULL;
        host = start(test_policy);
        handshake(host, &a, 0, 1, &ring);
        session_text(&ring, session);
        reply = post_offer(host, &a, session, request_all, strlen(request_all));
        check("decision: the offer reads", reply.status == 200 &&
                                               offer_parse((const char *)reply.body, reply.body_length, &limits, &offer) == OFFER_ERR_NONE);
        check("decision: the status", offer.status == wanted[k] && offer.mod_count == 0);
        if (k == 2)
            check("decision: the reason of the policy", strcmp(offer.reason, "Not on the list.") == 0);
        offer_free(&offer);
        reply_free(&reply);
        check("decision: the join", (join_from(host, &a, 10, &udp) == HOST_PACKET_GAME) == (k == 0));
        host_destroy(host);
    }
}

static void test_http_assets(void)
{
    Host *host;
    HostAddress a = address_of(10, 0, 0, 1, 5000);
    WireRing ring;
    char session[17], hash[65], other[65];
    HostHttpReply reply;
    unsigned char *data;
    size_t size;
    const HostFile *file;

    build_disk();
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_ACCEPT;
    host = start(test_policy);
    handshake(host, &a, 0, 1, &ring);
    session_text(&ring, session);
    file = &host_catalog(host)->mods[0].files[0];
    strcpy(hash, file->sha256);

    reply = get_asset(host, &a, session, hash);
    check("asset: before the offer is 404", reply.status == 404);
    reply_free(&reply);

    reply = post_offer(host, &a, session, request_all, strlen(request_all));
    reply_free(&reply);
    reply = get_asset(host, &a, session, hash);
    data = disk_read(NULL, "mods/cosmetic/model/item_ak47.csm", 1000, &size);
    check("asset: 200 with the bytes", reply.status == 200 && reply.body_length == file->size && data != NULL &&
                                           (size_t)reply.body_length == size && memcmp(reply.body, data, size) == 0);
    check("asset: type", reply.content_type != NULL && strcmp(reply.content_type, "application/octet-stream") == 0);
    {
        char again[65];

        sha256_buffer(reply.body, reply.body_length, again);
        check("asset: the hash of the bytes", strcmp(again, hash) == 0);
    }
    free(data);
    reply_free(&reply);

    reply = get_asset(host, &a, session, "0000000000000000000000000000000000000000000000000000000000000000");
    check("asset: unknown hash is 404", reply.status == 404);
    reply_free(&reply);
    reply = get_asset(host, &a, session, "abc");
    check("asset: short hash is 404", reply.status == 404);
    reply_free(&reply);
    strcpy(other, hash);
    other[3] = 'G';
    reply = get_asset(host, &a, session, other);
    check("asset: not hex is 404", reply.status == 404);
    reply_free(&reply);
    strcpy(other, hash);
    other[3] = (char)(other[3] >= 'a' && other[3] <= 'f' ? other[3] - 32 : other[3]);
    if (other[3] >= 'A' && other[3] <= 'F') {
        reply = get_asset(host, &a, session, other);
        check("asset: upper case hex is 404", reply.status == 404);
        reply_free(&reply);
    }
    reply = get_asset(host, &a, "0000000000000000", hash);
    check("asset: wrong session is 403", reply.status == 403);
    reply_free(&reply);
    {
        HostHttpRequest request;

        memset(&request, 0, sizeof request);
        request.method = "POST";
        request.path = "/overrosa/v1/asset/0";
        request.session = session;
        request.from = a;
        host_http(host, &request, 1000, &reply);
        check("asset: POST is 405", reply.status == 405);
        reply_free(&reply);
    }

    /* the file changes on the disk after the offer */
    free(file_data[2]);
    file_data[2] = calloc(1, 301);
    memcpy(file_data[2], "CSMo", 4);
    file_data[2][50] = 7;
    reply = get_asset(host, &a, session, hash);
    check("asset: a file that changed is 404", reply.status == 404);
    reply_free(&reply);

    /* a reload: the old offer is not valid any more */
    build_disk();
    host_reload(host);
    reply = get_asset(host, &a, session, hash);
    check("asset: after a reload the offer is old: 404", reply.status == 404);
    reply_free(&reply);
    reply = post_offer(host, &a, session, request_all, strlen(request_all));
    reply_free(&reply);
    reply = get_asset(host, &a, session, hash);
    check("asset: after a new offer it is 200", reply.status == 200);
    reply_free(&reply);

    /* a mod that the client did not get in its offer is not served */
    reply = post_offer(host, &a, session,
                       "{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000},"
                       "\"kinds\":{\"texture\":[\"png\"],\"map\":[\"sbc\"]},\"maps\":true}",
                       strlen("{\"api\":1,\"limits\":{\"file\":1000000,\"mod\":1000000,\"total\":1000000},"
                              "\"kinds\":{\"texture\":[\"png\"],\"map\":[\"sbc\"]},\"maps\":true}"));
    reply_free(&reply);
    reply = get_asset(host, &a, session, hash);
    check("asset: a file of a mod that was not offered is 404", reply.status == 404);
    reply_free(&reply);
    host_destroy(host);
}

static HostHttpReply post_assets(Host *host, const HostAddress *from, const char *session, const char *body, size_t length)
{
    HostHttpRequest request;
    HostHttpReply reply;

    memset(&request, 0, sizeof request);
    request.method = "POST";
    request.path = "/overrosa/v1/assets";
    request.session = session;
    request.body = (const unsigned char *)body;
    request.body_length = length;
    request.from = *from;
    host_http(host, &request, 1000, &reply);
    return reply;
}

/* POST /overrosa/v1/assets: many files in one answer. */
static void test_batch_assets(void)
{
    Host *host;
    HostAddress a = address_of(10, 0, 0, 1, 5000);
    WireRing ring;
    char session[17], body[65 * 3 + 1], again[65];
    HostHttpReply reply;
    const HostCatalog *catalog;
    const HostFile *first, *second;
    size_t at = 0;
    int i;

    build_disk();
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_ACCEPT;
    host = start(test_policy);
    handshake(host, &a, 0, 1, &ring);
    session_text(&ring, session);
    catalog = host_catalog(host);
    first = &catalog->mods[0].files[0];
    second = &catalog->mods[0].files[1];
    snprintf(body, sizeof body, "%s\n%s", first->sha256, second->sha256);

    reply = post_assets(host, &a, session, body, strlen(body));
    check("batch: before the offer is 404", reply.status == 404);
    reply_free(&reply);
    reply = post_offer(host, &a, session, request_all, strlen(request_all));
    reply_free(&reply);

    reply = post_assets(host, &a, session, body, strlen(body));
    check("batch: 200 and the size of the parts", reply.status == 200 &&
          reply.body_length == 8 + (size_t)first->size + (size_t)second->size);
    for (i = 0; i < 2 && reply.body != NULL; i++) {
        const HostFile *file = i == 0 ? first : second;
        size_t size = (size_t)reply.body[at] | (size_t)reply.body[at + 1] << 8 | (size_t)reply.body[at + 2] << 16 |
                      (size_t)reply.body[at + 3] << 24;

        at += 4;
        sha256_buffer(reply.body + at, size, again);
        check("batch: a part has the size and the hash of its file", size == file->size && strcmp(again, file->sha256) == 0);
        at += size;
    }
    check("batch: the type", reply.content_type != NULL && strcmp(reply.content_type, "application/octet-stream") == 0);
    reply_free(&reply);

    snprintf(body, sizeof body, "%s\n%s\n", first->sha256, second->sha256);
    reply = post_assets(host, &a, session, body, strlen(body));
    check("batch: a line break at the end is a bad request", reply.status == 400);
    reply_free(&reply);
    reply = post_assets(host, &a, session, "", 0);
    check("batch: an empty body is a bad request", reply.status == 400);
    reply_free(&reply);
    reply = post_assets(host, &a, session, "abc", 3);
    check("batch: a short hash is a bad request", reply.status == 400);
    reply_free(&reply);
    snprintf(body, sizeof body, "%s\n%s", first->sha256, "0000000000000000000000000000000000000000000000000000000000000000");
    reply = post_assets(host, &a, session, body, strlen(body));
    check("batch: one unknown hash fails the whole request", reply.status == 404);
    reply_free(&reply);
    snprintf(body, sizeof body, "%s\n%s", first->sha256, second->sha256);
    reply = post_assets(host, &a, "0000000000000000", body, strlen(body));
    check("batch: a wrong session is 403", reply.status == 403);
    reply_free(&reply);
    {
        HostHttpRequest request;

        memset(&request, 0, sizeof request);
        request.method = "GET";
        request.path = "/overrosa/v1/assets";
        request.session = session;
        request.from = a;
        host_http(host, &request, 1000, &reply);
        check("batch: GET is 405", reply.status == 405);
        reply_free(&reply);
    }
    {
        /* More hashes than a batch holds. */
        char *many = malloc((CONTENT_BATCH_FILES + 1) * 65 + 1);
        size_t used = 0;

        for (i = 0; i <= CONTENT_BATCH_FILES; i++)
            used += (size_t)sprintf(many + used, "%s%s", i > 0 ? "\n" : "", first->sha256);
        reply = post_assets(host, &a, session, many, used);
        check("batch: more files than the limit is a bad request", reply.status == 400 || reply.status == 413);
        reply_free(&reply);
        free(many);
    }
    host_destroy(host);
}

/* A disk that counts the reads, to see when the module touches it. */
static int read_count;

static unsigned char *counting_read(void *context, const char *path, size_t max, size_t *size)
{
    read_count++;
    return disk_read(context, path, max, size);
}

static const HostFs counting_fs = {NULL, disk_list, counting_read};

/* The two steps of a request, and the two steps of a reload: the module reads no file in the first step. */
static void test_two_steps(void)
{
    Host *host;
    HostConfig config;
    HostAddress a = address_of(10, 0, 0, 1, 5000);
    WireRing ring;
    char session[17], hash[65];
    HostHttpReply reply;
    HostHttpRequest request;
    HostScan *scan;
    const HostFile *file;
    int before, mods_before;

    build_disk();
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_ACCEPT;
    memset(&config, 0, sizeof config);
    config.fs = &counting_fs;
    config.root = "mods";
    config.limits = offer_default_limits();
    config.policy = test_policy;
    config.policy_user = &policy_log;
    config.random = test_random;
    host = host_create(&config);
    handshake(host, &a, 0, 1, &ring);
    session_text(&ring, session);
    file = &host_catalog(host)->mods[0].files[0];
    strcpy(hash, file->sha256);
    reply = post_offer(host, &a, session, request_all, strlen(request_all));
    reply_free(&reply);

    memset(&request, 0, sizeof request);
    {
        char path[128];

        snprintf(path, sizeof path, "/overrosa/v1/asset/%s", hash);
        request.method = "GET";
        request.path = path;
        request.session = session;
        request.from = a;
        before = read_count;
        host_http_prepare(host, &request, 1000, &reply);
        check("two steps: prepare reads no file", read_count == before);
        check("two steps: prepare says pending, with no status or body",
              reply.pending == 1 && reply.status == 0 && reply.body == NULL && reply.file_size == file->size);
        host_http_finish(host, &reply);
        check("two steps: finish reads the file once", read_count == before + 1);
        check("two steps: finish gives 200 and the bytes", reply.status == 200 && reply.pending == 0 &&
                                                               reply.body != NULL && reply.body_length == file->size);
        host_http_finish(host, &reply);
        check("two steps: a second finish changes nothing", read_count == before + 1 && reply.status == 200);
        reply_free(&reply);

        /* A reload between the steps does not touch a reply that is already prepared. */
        host_http_prepare(host, &request, 1000, &reply);
        host_reload(host);
        host_http_finish(host, &reply);
        check("two steps: a reload between the steps keeps the reply", reply.status == 200);
        reply_free(&reply);

        /* A file that changes between the steps is 404. */
        host_http_prepare(host, &request, 1000, &reply);
        check("two steps: the offer is old after a reload, so 404 at once", reply.pending == 0 && reply.status == 404);
        reply_free(&reply);
        reply = post_offer(host, &a, session, request_all, strlen(request_all));
        reply_free(&reply);
        host_http_prepare(host, &request, 1000, &reply);
        free(file_data[2]);
        file_data[2] = calloc(1, 301);
        memcpy(file_data[2], "CSMo", 4);
        file_data[2][50] = 7;
        host_http_finish(host, &reply);
        check("two steps: a file that changed between the steps is 404", reply.status == 404);
        reply_free(&reply);
    }

    /* A scan needs no host and changes nothing until it is applied. */
    build_disk();
    disk_text("mods/extra/mod.ini", "id=extra\nname=Extra\nversion=1.0\nformat=2\n");
    disk_file("mods/extra/texture/desert02.png", png_header, 8, 120);
    mods_before = host_catalog(host)->mod_count;
    scan = host_scan(&config);
    check("scan: a scan changes nothing", scan != NULL && host_catalog(host)->mod_count == mods_before);
    check("scan: apply takes the new mod in", host_apply(host, scan) == mods_before + 1 &&
                                                  host_catalog(host)->mod_count == mods_before + 1);
    check("scan: apply with no scan changes nothing", host_apply(host, NULL) == mods_before + 1);
    scan = host_scan(&config);
    host_scan_free(scan);
    host_scan_free(NULL);
    check("scan: a scan can be dropped", host_catalog(host)->mod_count == mods_before + 1);
    check("scan: a config with no disk gives no scan", host_scan(NULL) == NULL);
    host_destroy(host);
}

/* The message of the day and the image of the server. */
static void test_info(void)
{
    Host *host;
    HostAddress a = address_of(10, 0, 0, 1, 5000);
    WireRing ring;
    char session[17], hash[65];
    HostHttpReply reply;
    Offer offer;
    OfferLimits limits = offer_default_limits();
    unsigned char image[700];
    size_t i;

    for (i = 0; i < sizeof image; i++)
        image[i] = (unsigned char)(i * 3 + 1);
    memcpy(image, png_header, 8);
    sha256_buffer(image, sizeof image, hash);

    build_disk();
    disk_add("icon.png", image, sizeof image);
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_ACCEPT;
    proto_motd = "Welcome to the test server";
    proto_icon = "icon.png";
    host = start(test_policy);
    handshake(host, &a, 0, 1, &ring);
    session_text(&ring, session);
    reply = post_offer(host, &a, session, request_all, strlen(request_all));
    memset(&offer, 0, sizeof offer);
    check("info: the offer reads", reply.status == 200 &&
                                       offer_parse((const char *)reply.body, reply.body_length, &limits, &offer) == OFFER_ERR_NONE);
    check("info: the message", strcmp(offer.motd, "Welcome to the test server") == 0);
    check("info: the image", offer.has_icon && strcmp(offer.icon_sha256, hash) == 0 && offer.icon_size == sizeof image);
    offer_free(&offer);
    reply_free(&reply);

    reply = get_asset(host, &a, session, hash);
    check("info: the image can be downloaded", reply.status == 200 && reply.body_length == sizeof image &&
                                                   memcmp(reply.body, image, sizeof image) == 0);
    reply_free(&reply);
    reply = get_asset(host, &a, "ffffffffffffffff", hash);
    check("info: the image needs a session", reply.status == 403);
    reply_free(&reply);
    host_destroy(host);

    /* a client that gets no mod still gets the message and the image */
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_IGNORE;
    host = start(test_policy);
    handshake(host, &a, 0, 1, &ring);
    session_text(&ring, session);
    reply = post_offer(host, &a, session, request_all, strlen(request_all));
    check("info: with no mod the offer still has them", reply.status == 200 &&
                                                            offer_parse((const char *)reply.body, reply.body_length, &limits, &offer) == OFFER_ERR_NONE &&
                                                            offer.status == OFFER_STATUS_NONE && offer.has_icon && offer.motd[0] != 0);
    offer_free(&offer);
    reply_free(&reply);
    host_destroy(host);

    /* the file is not a PNG */
    {
        unsigned char junk[100];

        memset(junk, 'j', sizeof junk);
        disk_clear();
        build_disk();
        disk_add("icon.png", junk, sizeof junk);
        host = start(NULL);
        check("info: a file that is not a PNG is left out", host_catalog(host)->issue_count > 0);
        host_destroy(host);
    }
    /* a missing file, a message that is not plain text */
    disk_clear();
    build_disk();
    proto_motd = "bad \x01 text";
    proto_icon = "missing.png";
    host = start(NULL);
    check("info: a missing image and a bad message are left out with two issues", host_catalog(host)->issue_count >= 2);
    host_destroy(host);
    proto_motd = NULL;
    proto_icon = NULL;
}

/* The list of the plugins: the owner of the server decides, and it is on by default. */
static void test_plugins(void)
{
    Host *host;
    HostAddress a = address_of(10, 0, 0, 1, 5000);
    WireRing ring;
    char session[17];
    HostHttpReply reply;
    Offer offer;
    OfferLimits limits = offer_default_limits();
    int hide;

    for (hide = 0; hide < 2; hide++) {
        build_disk();
        memset(&policy_log, 0, sizeof policy_log);
        policy_log.overrosa = HOST_ACCEPT;
        proto_plugins = 2;
        proto_hide = hide;
        host = start(test_policy);
        handshake(host, &a, 0, 1, &ring);
        session_text(&ring, session);
        reply = post_offer(host, &a, session, request_all, strlen(request_all));
        memset(&offer, 0, sizeof offer);
        check("plugins: the offer reads", reply.status == 200 &&
                                              offer_parse((const char *)reply.body, reply.body_length, &limits, &offer) == OFFER_ERR_NONE);
        if (hide)
            check("plugins: hidden by the owner, the offer has none", offer.plugin_count == 0);
        else
            check("plugins: on by default, the offer lists them", offer.plugin_count == 2 && strcmp(offer.plugins[1].name, "Shop") == 0);
        offer_free(&offer);
        reply_free(&reply);
        host_destroy(host);
    }
    proto_plugins = 0;
    proto_hide = 0;
}

/* The information of the server that the client reader would refuse (too long, not plain text) is left out. */
static void test_server_info(void)
{
    static const HostDetail details[4] = {{"Mode", "Round"}, {"A name that is far too long for a line", "x"},
                                          {"Bad", "line\nbreak"}, {"Map", "City"}};
    static const char *const players[4] = {"Ann", "", "123456789012345678901234567890123", "Bob"};
    Host *host;
    HostConfig config;
    HostAddress a = address_of(10, 0, 0, 1, 5000);
    WireRing ring;
    char session[17];
    HostHttpReply reply;
    Offer offer;
    OfferLimits limits = offer_default_limits();

    build_disk();
    memset(&policy_log, 0, sizeof policy_log);
    policy_log.overrosa = HOST_ACCEPT;
    memset(&config, 0, sizeof config);
    config.fs = &fake_fs;
    config.root = "mods";
    config.http_port = 4242;
    config.limits = limits;
    config.policy = test_policy;
    config.policy_user = &policy_log;
    config.random = test_random;
    config.details = details;
    config.detail_count = 4;
    config.players = players;
    config.player_count = 4;
    host = host_create(&config);
    handshake(host, &a, 0, 1, &ring);
    session_text(&ring, session);
    reply = post_offer(host, &a, session, request_all, strlen(request_all));
    memset(&offer, 0, sizeof offer);
    check("server info: the offer reads", reply.status == 200 &&
                                              offer_parse((const char *)reply.body, reply.body_length, &limits, &offer) == OFFER_ERR_NONE);
    check("server info: only the lines that the client takes", offer.detail_count == 2 && strcmp(offer.details[0].name, "Mode") == 0 &&
                                                                    strcmp(offer.details[1].name, "Map") == 0);
    check("server info: only the names that the client takes", offer.player_count == 2 && strcmp(offer.players[0], "Ann") == 0 &&
                                                                    strcmp(offer.players[1], "Bob") == 0);
    offer_free(&offer);
    reply_free(&reply);
    host_destroy(host);
}

/* ---- the offer request ---- */

static void test_request(void)
{
    HostRequest request;
    char text[600];
    size_t length, i;
    unsigned seed = 12345;
    int accepted = 0;

    check("request: good", host_request_parse(request_all, strlen(request_all), &request) == OFFER_ERR_NONE);
    check("request: fields", request.api == 4 && strcmp(request.client, "overrosa test") == 0 &&
                                 request.limits.file == 16777216u && request.limits.mod == 67108864u &&
                                 request.limits.total == 268435456u && request.texture_pixels == 4096 &&
                                 request.sound_seconds == 30 && request.maps &&
                                 request.kinds == (HOST_KIND_PNG | HOST_KIND_WAV | HOST_KIND_CSM | HOST_KIND_SBC |
                                                   HOST_KIND_SBB | HOST_KIND_SBL) &&
                                 request.features == HOST_FEATURE_SKIN);
    {
        /* The records are not a kind: the API says that a client reads them. */
        const char *with_items = "{\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3},\"kinds\":{\"items\":[\"ini\"]}}";

        check("request: items is not a kind", host_request_parse(with_items, strlen(with_items), &request) == OFFER_ERR_NONE &&
                                                  request.kinds == 0);
    }
    check("request: only the needed keys", host_request_parse("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}", strlen("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}"), &request) == OFFER_ERR_NONE &&
                                               request.kinds == 0 && !request.maps);
    check("request: a key that is not known is skipped",
          host_request_parse("{\"x\":[1,{\"y\":null}],\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3,\"z\":\"q\"}}",
                             strlen("{\"x\":[1,{\"y\":null}],\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3,\"z\":\"q\"}}"),
                             &request) == OFFER_ERR_NONE);
    check("request: a format that is not known is skipped",
          host_request_parse("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3},\"kinds\":{\"model\":[\"glb\",\"csm\"]}}",
                             strlen("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3},\"kinds\":{\"model\":[\"glb\",\"csm\"]}}"),
                             &request) == OFFER_ERR_NONE && request.kinds == HOST_KIND_CSM);
    check("request: empty", host_request_parse("", strlen(""), &request) == OFFER_ERR_SIZE);
    check("request: too long", host_request_parse(request_all, HOST_REQUEST_MAX_BYTES + 1, &request) == OFFER_ERR_SIZE);
    check("request: not an object", host_request_parse("[]", strlen("[]"), &request) != OFFER_ERR_NONE);
    check("request: no api", host_request_parse("{\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}", strlen("{\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}"), &request) != OFFER_ERR_NONE);
    check("request: api 0", host_request_parse("{\"api\":0,\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}", strlen("{\"api\":0,\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}"), &request) != OFFER_ERR_NONE);
    check("request: api as text", host_request_parse("{\"api\":\"1\",\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}", strlen("{\"api\":\"1\",\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}"), &request) != OFFER_ERR_NONE);
    check("request: negative", host_request_parse("{\"api\":1,\"limits\":{\"file\":-1,\"mod\":2,\"total\":3}}", strlen("{\"api\":1,\"limits\":{\"file\":-1,\"mod\":2,\"total\":3}}"), &request) != OFFER_ERR_NONE);
    check("request: fraction", host_request_parse("{\"api\":1,\"limits\":{\"file\":1.5,\"mod\":2,\"total\":3}}", strlen("{\"api\":1,\"limits\":{\"file\":1.5,\"mod\":2,\"total\":3}}"), &request) != OFFER_ERR_NONE);
    check("request: a limit is missing", host_request_parse("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2}}", strlen("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2}}"), &request) != OFFER_ERR_NONE);
    check("request: a key twice", host_request_parse("{\"api\":1,\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}", strlen("{\"api\":1,\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3}}"), &request) != OFFER_ERR_NONE);
    check("request: a limit twice", host_request_parse("{\"api\":1,\"limits\":{\"file\":1,\"file\":1,\"mod\":2,\"total\":3}}", strlen("{\"api\":1,\"limits\":{\"file\":1,\"file\":1,\"mod\":2,\"total\":3}}"), &request) != OFFER_ERR_NONE);
    check("request: text after the object", host_request_parse("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3}} x", strlen("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3}} x"), &request) != OFFER_ERR_NONE);
    check("request: maps as a number", host_request_parse("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3},\"maps\":1}", strlen("{\"api\":1,\"limits\":{\"file\":1,\"mod\":2,\"total\":3},\"maps\":1}"), &request) != OFFER_ERR_NONE);
    check("request: a huge number", host_request_parse("{\"api\":1,\"limits\":{\"file\":99999999999999999999,\"mod\":2,\"total\":3}}", strlen("{\"api\":1,\"limits\":{\"file\":99999999999999999999,\"mod\":2,\"total\":3}}"), &request) != OFFER_ERR_NONE);
    memset(text, '[', sizeof text);
    memcpy(text, "{\"x\":", 5);
    check("request: too deep", host_request_parse(text, 200, &request) != OFFER_ERR_NONE);
    check("request: the result is empty after an error", request.api == 0 && request.limits.file == 0);
    check("request: kind of path", host_kind_of_path("a/b.PNG") == HOST_KIND_PNG && host_kind_of_path("a/b.ogg") == HOST_KIND_OGG && host_kind_of_path("a/b.sbl") == HOST_KIND_SBL &&
                                       host_kind_of_path("a/b.txt") == 0 && host_kind_of_path("nodot") == 0);

    /* changed requests: no crash, and most are refused */
    length = strlen(request_all);
    for (i = 0; i < 40000; i++) {
        size_t at, k;

        memcpy(text, request_all, length);
        for (k = 0; k < 1 + (i % 3); k++) {
            seed = seed * 1103515245u + 12345u;
            at = (seed >> 8) % length;
            seed = seed * 1103515245u + 12345u;
            text[at] = (char)(seed >> 16);
        }
        if (host_request_parse(text, i % 7 == 0 ? length - (seed >> 8) % 20 : length, &request) == OFFER_ERR_NONE)
            accepted++;
    }
    printf("request mutations: %d accepted of 40000\n", accepted);
    check("request: many changed requests are refused", accepted < 20000);
}

/* ---- the game packets of slice S2 ---- */

static void test_wire_game(void)
{
    WireSound sound, back;
    WireWidget widget, wback;
    uint8_t data[WIRE_GAME_PACKET_MAX + 1];
    size_t length;

    memset(&sound, 0, sizeof sound);
    sound.sound = ASSET_SOUND_FIRST;
    sound.at_place = 1;
    sound.place[0] = 1024.5f;
    sound.place[1] = -20.0f;
    sound.place[2] = 3.0f;
    sound.gain = 0.5f;
    sound.pitch = 1.0f;
    length = wire_sound_write(data, sizeof data, &sound);
    check("game wire: sound at a place has its size", length == WIRE_SOUND_SIZE + 2 + 12 && data[4] == WIRE_TYPE_SOUND);
    check("game wire: sound at a place roundtrip", wire_sound_read(data, length, &back) && back.sound == ASSET_SOUND_FIRST &&
                                                   back.at_place == 1 && back.place[0] == 1024.5f && back.place[1] == -20.0f &&
                                                   back.gain == 0.5f && back.pitch == 1.0f);
    check("game wire: one byte short", !wire_sound_read(data, length - 1, &back) && back.sound == 0);
    check("game wire: one byte more", !wire_sound_read(data, length + 1, &back));
    check("game wire: no room", wire_sound_write(data, WIRE_SOUND_SIZE + 2 + 12 - 1, &sound) == 0);
    data[4] = 0x51;
    check("game wire: the old type of a sound to the player is free", !wire_sound_read(data, length, &back));
    data[4] = WIRE_TYPE_SOUND;
    data[WIRE_SOUND_SIZE + 2] = 0xff;
    data[WIRE_SOUND_SIZE + 3] = 0xff;
    data[WIRE_SOUND_SIZE + 4] = 0xff;
    data[WIRE_SOUND_SIZE + 5] = 0x7f;
    check("game wire: a place that is not a number", !wire_sound_read(data, length, &back));

    sound.at_place = 0;
    check("game wire: a sound to the player has no place", wire_sound_write(data, sizeof data, &sound) == 0);
    memset(sound.place, 0, sizeof sound.place);
    length = wire_sound_write(data, sizeof data, &sound);
    check("game wire: sound to the player", length == WIRE_SOUND_SIZE && data[4] == WIRE_TYPE_SOUND &&
                                                wire_sound_read(data, length, &back) && back.at_place == 0 && back.gain == 0.5f);
    data[5] = ASSET_SOUND_FIRST - 1;
    check("game wire: a base sound number is not read", !wire_sound_read(data, length, &back));
    data[5] = ASSET_SOUND_TABLE & 255;
    data[6] = ASSET_SOUND_TABLE >> 8;
    check("game wire: a sound number above the table", !wire_sound_read(data, length, &back));
    sound.sound = ASSET_SOUND_FIRST - 1;
    check("game wire: a base sound number is not written", wire_sound_write(data, sizeof data, &sound) == 0);
    sound.sound = ASSET_SOUND_TABLE - 1;
    sound.gain = WIRE_GAIN_MAX * 2;
    check("game wire: gain too high", wire_sound_write(data, sizeof data, &sound) == 0);
    sound.gain = 1.0f;
    sound.pitch = 0.0f;
    check("game wire: pitch 0", wire_sound_write(data, sizeof data, &sound) == 0);
    sound.pitch = WIRE_PITCH_MAX * 2;
    check("game wire: pitch too high", wire_sound_write(data, sizeof data, &sound) == 0);
    sound.pitch = 1.0f;
    sound.at_place = 1;
    sound.place[2] = WIRE_PLACE_MAX * 2;
    check("game wire: place too far", wire_sound_write(data, sizeof data, &sound) == 0);

    memset(&widget, 0, sizeof widget);
    widget.kind = WIRE_WIDGET_MESSAGE;
    widget.slot = WIRE_WIDGET_SLOTS - 1;
    widget.tenths = 50;
    strcpy(widget.text, "Hello");
    length = wire_widget_write(data, sizeof data, &widget);
    check("game wire: widget roundtrip", length == WIRE_WIDGET_SIZE + TEXT_ITEM("Hello") && wire_widget_read(data, length, &wback) &&
                                             memcmp(&widget, &wback, sizeof widget) == 0);
    check("game wire: widget short", !wire_widget_read(data, length - 1, &wback) && wback.kind == 0);
    data[WIRE_WIDGET_SIZE + 2] = 7;
    check("game wire: a control character", !wire_widget_read(data, length, &wback));
    data[WIRE_WIDGET_SIZE + 2] = 0;
    check("game wire: a zero byte in a text", !wire_widget_read(data, length, &wback));
    data[WIRE_WIDGET_SIZE + 2] = 0xe7;
    check("game wire: a text that is not UTF-8", !wire_widget_read(data, length, &wback));
    {
        char text[WIRE_WIDGET_TEXT_SIZE + 1];
        size_t longer;

        memset(text, 'a', sizeof text);
        length = wire_widget_write(data, sizeof data, &widget);
        data[WIRE_WIDGET_SIZE + 1] = 0;
        check("game wire: a text item with no text", !wire_widget_read(data, WIRE_WIDGET_SIZE + 2, &wback));
        longer = wire_item_add(data, sizeof data, WIRE_WIDGET_SIZE, WIRE_WIDGET_SIZE, WIRE_ITEM_TEXT, text, WIRE_WIDGET_TEXT_SIZE);
        check("game wire: a text over the limit", longer > 0 && !wire_widget_read(data, longer, &wback));
        longer = wire_item_add(data, sizeof data, WIRE_WIDGET_SIZE, WIRE_WIDGET_SIZE, WIRE_ITEM_TEXT, text, WIRE_WIDGET_TEXT_SIZE - 1);
        check("game wire: the longest text", longer > 0 && wire_widget_read(data, longer, &wback) &&
                                                 strlen(wback.text) == WIRE_WIDGET_TEXT_SIZE - 1);
        memset(widget.text, 0, sizeof widget.text);
        strcpy(widget.text, "Bom dia, voc\xc3\xaa");
        length = wire_widget_write(data, sizeof data, &widget);
        check("game wire: a text with an accent", length > 0 && wire_widget_read(data, length, &wback) && strcmp(wback.text, widget.text) == 0);
    }
    widget.slot = WIRE_WIDGET_SLOTS;
    check("game wire: slot too high", wire_widget_write(data, sizeof data, &widget) == 0);
    widget.slot = 0;
    widget.tenths = 0;
    check("game wire: a message needs a time", wire_widget_write(data, sizeof data, &widget) == 0);
    widget.tenths = WIRE_WIDGET_TENTHS_MAX + 1;
    check("game wire: time too long", wire_widget_write(data, sizeof data, &widget) == 0);
    widget.tenths = 10;
    widget.kind = WIRE_WIDGET_BAR;
    widget.value = WIRE_WIDGET_BAR_MAX + 1;
    check("game wire: bar too full", wire_widget_write(data, sizeof data, &widget) == 0);
    widget.kind = WIRE_WIDGET_ICON;
    widget.value = ASSET_TEXTURE_FIRST - 1;
    check("game wire: icon of a base texture", wire_widget_write(data, sizeof data, &widget) == 0);
    widget.value = ASSET_TEXTURE_FIRST;
    check("game wire: icon of the registry", wire_widget_write(data, sizeof data, &widget) > WIRE_WIDGET_SIZE);
    widget.kind = WIRE_WIDGET_KIND_COUNT;
    check("game wire: unknown kind", wire_widget_write(data, sizeof data, &widget) == 0);
    widget.kind = WIRE_WIDGET_CLEAR;
    widget.value = 0;
    widget.tenths = 0;
    check("game wire: a clear has no text", wire_widget_write(data, sizeof data, &widget) == 0);
    memset(&widget, 0, sizeof widget);
    check("game wire: clear", wire_widget_write(data, sizeof data, &widget) == WIRE_WIDGET_SIZE &&
                                  wire_widget_read(data, WIRE_WIDGET_SIZE, &wback));
}

/* The handshake of a client with the given answer flags, then its offer as the client reads it. Return 1 for an
 * offer with mods. */
/* The features that the next join_with_offer names in its answer. */
static uint32_t test_features;
static uint8_t last_token[WIRE_TOKEN_SIZE];

static int join_with_offer(Host *host, const HostAddress *from, uint8_t flags, Offer *offer)
{
    HostReply reply;
    WireRing ring;
    WireAnswer answer;
    HostHttpReply http;
    uint8_t packet[WIRE_ANSWER_SIZE + 8];
    OfferLimits limits = offer_default_limits();
    char session[17];
    size_t answer_length;
    int ok;

    memset(offer, 0, sizeof *offer);
    if (join_from(host, from, 0, &reply) != HOST_PACKET_HOST || !wire_ring_read(reply.data, reply.length, &ring))
        return 0;
    answer_for(&ring, &answer, 1);
    answer.wire_api = WIRE_API;
    answer.flags = flags;
    answer.features = test_features;
    answer_length = wire_answer_write(packet, sizeof packet, &answer);
    host_on_packet(host, from, packet, answer_length, 0, &reply);
    memcpy(last_token, wire_session_token(ring.session), sizeof last_token);
    session_text(&ring, session);
    http = post_offer(host, from, session, request_all, strlen(request_all));
    ok = http.status == 200 && offer_parse((const char *)http.body, http.body_length, &limits, offer) == OFFER_ERR_NONE &&
         offer->mod_count > 0;
    reply_free(&http);
    return ok;
}

/* The version of the protocol that a client and the host talk: the lower of the two (docs/protocol.md). */
/* One reader of the scene packets: a good packet, a packet one byte short or long, and a packet of another type. */
static void check_scene_sizes(const char *name, const uint8_t *data, size_t length, int (*read)(const uint8_t *, size_t, void *))
{
    uint8_t bigger[WIRE_GAME_PACKET_MAX + 2];
    uint8_t any[256];
    char text[96];

    memset(any, 0, sizeof any);
    snprintf(text, sizeof text, "scene wire: %s one byte short", name);
    check(text, !read(data, length - 1, any));
    memcpy(bigger, data, length);
    bigger[length] = 0;
    snprintf(text, sizeof text, "scene wire: %s one byte long", name);
    check(text, !read(bigger, length + 1, any));
    memcpy(bigger, data, length);
    bigger[4] = WIRE_TYPE_JOIN;
    snprintf(text, sizeof text, "scene wire: %s another type", name);
    check(text, !read(bigger, length, any));
}

static int read_effect_any(const uint8_t *p, size_t n, void *out) { return wire_effect_read(p, n, out); }
static int read_camera_any(const uint8_t *p, size_t n, void *out) { return wire_camera_read(p, n, out); }
static int read_world_any(const uint8_t *p, size_t n, void *out) { return wire_world_read(p, n, out); }
static int read_marker_any(const uint8_t *p, size_t n, void *out) { return wire_marker_read(p, n, out); }
static int read_status_any(const uint8_t *p, size_t n, void *out) { return wire_status_read(p, n, out); }
static int read_shop_any(const uint8_t *p, size_t n, void *out) { return wire_shop_read(p, n, out); }
static int read_mission_any(const uint8_t *p, size_t n, void *out) { return wire_mission_read(p, n, out); }
static int read_entity_state_any(const uint8_t *p, size_t n, void *out) { return wire_entity_state_read(p, n, out); }
static int read_team_any(const uint8_t *p, size_t n, void *out) { return wire_team_read(p, n, out); }
static int read_tag_any(const uint8_t *p, size_t n, void *out) { return wire_tag_read(p, n, out); }
static int read_text_any(const uint8_t *p, size_t n, void *out) { return wire_text_read(p, n, out); }
static int read_tag_show_any(const uint8_t *p, size_t n, void *out) { return wire_tag_show_read(p, n, out); }
static int read_appearance_any(const uint8_t *p, size_t n, void *out) { return wire_appearance_read(p, n, out); }

/* The bytes between the fields have no value, so a test compares the fields. */
static int same_team(const WireTeam *a, const WireTeam *b)
{
    return a->team == b->team && a->part == b->part && a->has_value == b->has_value && a->base[0] == b->base[0] && a->base[1] == b->base[1] && a->price == b->price;
}

static int same_mission(const WireMission *a, const WireMission *b)
{
    int i;

    for (i = 0; i < a->objective_count; i++)
        if (a->objectives[i].flags != b->objectives[i].flags || a->objectives[i].progress != b->objectives[i].progress || a->objectives[i].goal != b->objectives[i].goal)
            return 0;
    return a->slot == b->slot && a->mission == b->mission && a->role == b->role && a->flags == b->flags && a->partner == b->partner && a->item == b->item &&
           a->reward == b->reward && a->money == b->money && a->end == b->end && a->objective_count == b->objective_count && strcmp(a->location, b->location) == 0 &&
           strcmp(a->destination, b->destination) == 0 && strcmp(a->description, b->description) == 0;
}

static void test_scene_wire(void)
{
    uint8_t data[WIRE_GAME_PACKET_MAX + 1];
    WireEffect effect, effect_back;
    WireAppearance look, look_back;
    WireCamera camera, camera_back;
    WireWorld world, world_back;
    WireMarker marker, marker_back;
    WireStatus status = {3, 7, 120}, status_back;
    WireStateKey status_key;
    unsigned status_tenths = 0;
    size_t length;
    uint32_t nan_bits = 0x7fc00000u;
    float nan;

    memcpy(&nan, &nan_bits, sizeof nan);

    memset(&effect, 0, sizeof effect);
    effect.effect = 14;
    effect.count = 8;
    effect.scale = 2.0f;
    effect.place[0] = 100.0f;
    effect.dir[1] = 1.0f;
    length = wire_effect_write(data, sizeof data, &effect);
    check("scene wire: effect has its size", length == WIRE_EFFECT_SIZE + 14 + 3 + 6 && data[4] == WIRE_TYPE_EFFECT);
    check("scene wire: effect roundtrip", wire_effect_read(data, length, &effect_back) && effect_back.effect == 14 &&
                                              effect_back.count == 8 && effect_back.scale == 2.0f && effect_back.dir[1] == 1.0f);
    memset(&effect_back, 0, sizeof effect_back);
    effect_back.effect = 300;
    effect_back.entity = WIRE_LOOK_ITEM;
    effect_back.index = 7;
    length = wire_effect_write(data, sizeof data, &effect_back);
    check("scene wire: effect with no item is the core", length == WIRE_EFFECT_SIZE);
    check_scene_sizes("effect", data, length, read_effect_any);
    data[7] = WIRE_LOOK_ENTITY_COUNT;
    check("scene wire: effect on an entity that is not known", !wire_effect_read(data, length, &effect_back));
    data[7] = 0;
    check("scene wire: effect at a place with an index", !wire_effect_read(data, length, &effect_back));
    effect.texture = ASSET_TEXTURE_FIRST;
    length = wire_effect_write(data, sizeof data, &effect);
    check("scene wire: effect with a texture", length > WIRE_EFFECT_SIZE && wire_effect_read(data, length, &effect_back) &&
                                                   effect_back.texture == ASSET_TEXTURE_FIRST);
    effect.texture = 5;
    check("scene wire: effect with a base texture number", wire_effect_write(data, sizeof data, &effect) == 0);
    effect.texture = 0;
    effect.count = 0;
    check("scene wire: effect with no count keeps the one of the record",
          (length = wire_effect_write(data, sizeof data, &effect)) == WIRE_EFFECT_SIZE + 14 + 6 && wire_effect_read(data, length, &effect_back) &&
              effect_back.count == 0);
    effect.count = WIRE_EFFECT_COUNT_MAX + 1;
    check("scene wire: effect with too many", wire_effect_write(data, sizeof data, &effect) == 0);
    effect.count = 1;
    effect.entity = WIRE_LOOK_ITEM;
    effect.index = WIRE_LOOK_INDEX_MAX;
    check("scene wire: effect with an index out of the limit", wire_effect_write(data, sizeof data, &effect) == 0);
    effect.entity = 0;
    effect.index = 0;
    effect.scale = nan;
    check("scene wire: effect with a scale that is not a number", wire_effect_write(data, sizeof data, &effect) == 0);
    effect.scale = 1.0f;
    effect.dir[0] = 1.5f;
    check("scene wire: effect with a direction out of the limit", wire_effect_write(data, sizeof data, &effect) == 0);
    effect.dir[0] = 0.0f;
    effect.place[2] = WIRE_PLACE_MAX * 2.0f;
    check("scene wire: effect far away", wire_effect_write(data, sizeof data, &effect) == 0);
    effect.place[2] = 0.0f;
    effect.dir[1] = 0.0f;
    length = wire_effect_write(data, sizeof data, &effect);
    /* The items are the count (3 bytes) and the scale. */
    memset(data + WIRE_EFFECT_SIZE + 5, 0xff, 4);
    check("scene wire: effect with a scale of infinity in the packet", !wire_effect_read(data, length, &effect_back) && effect_back.count == 0);

    memset(&look, 0, sizeof look);
    look.entity = WIRE_LOOK_ITEM;
    look.index = 700;
    look.model = ASSET_MODEL_FIRST;
    look.texture = ASSET_TEXTURE_FIRST;
    length = wire_appearance_write(data, sizeof data, &look);
    check("scene wire: model and texture items", length == WIRE_APPEARANCE_SIZE + 4 + 4 && data[4] == WIRE_TYPE_APPEARANCE);
    check("scene wire: model and texture roundtrip", wire_appearance_read(data, length, &look_back) && look_back.index == 700 &&
                                                         look_back.model == ASSET_MODEL_FIRST && look_back.texture == ASSET_TEXTURE_FIRST);
    look.model = 3;
    check("scene wire: a base model number", wire_appearance_write(data, sizeof data, &look) == 0);
    look.model = 0;
    look.texture = ASSET_TEXTURE_END;
    check("scene wire: a texture over the registry", wire_appearance_write(data, sizeof data, &look) == 0);
    look.texture = 0;
    check("scene wire: nothing but the entity", wire_appearance_write(data, sizeof data, &look) == WIRE_APPEARANCE_SIZE);
    look.entity = WIRE_LOOK_HUMAN;
    look.model = ASSET_MODEL_FIRST;
    check("scene wire: a model for a human", wire_appearance_write(data, sizeof data, &look) == 0);
    look.model = 0;
    look.index = WIRE_LOOK_INDEX_MAX;
    check("scene wire: an index over the limit", wire_appearance_write(data, sizeof data, &look) == 0);

    memset(&camera, 0, sizeof camera);
    camera.kind = WIRE_CAMERA_SHAKE;
    camera.strength = 0.5f;
    camera.tenths = 20;
    length = wire_camera_write(data, sizeof data, &camera);
    check("scene wire: camera has its size", length == WIRE_CAMERA_SIZE && data[4] == WIRE_TYPE_CAMERA);
    check("scene wire: shake roundtrip", wire_camera_read(data, length, &camera_back) && camera_back.kind == WIRE_CAMERA_SHAKE &&
                                             camera_back.strength == 0.5f && camera_back.tenths == 20);
    check_scene_sizes("camera", data, length, read_camera_any);
    camera.tenths = WIRE_CAMERA_TENTHS_MAX + 1;
    check("scene wire: camera for too long", wire_camera_write(data, sizeof data, &camera) == 0);
    camera.tenths = 20;
    camera.strength = 0.0f;
    check("scene wire: shake with no strength", wire_camera_write(data, sizeof data, &camera) == 0);
    camera.strength = 0.5f;
    camera.color[0] = 1;
    check("scene wire: shake with a color", wire_camera_write(data, sizeof data, &camera) == 0);
    camera.kind = WIRE_CAMERA_FADE;
    check("scene wire: fade with a color", wire_camera_write(data, sizeof data, &camera) == WIRE_CAMERA_SIZE);
    camera.pos[0] = 1.0f;
    check("scene wire: fade with a place", wire_camera_write(data, sizeof data, &camera) == 0);
    memset(&camera, 0, sizeof camera);
    camera.kind = WIRE_CAMERA_HOLD;
    camera.tenths = 100;
    camera.pos[1] = 50.0f;
    camera.target[2] = -5.0f;
    length = wire_camera_write(data, sizeof data, &camera);
    check("scene wire: hold roundtrip", length == WIRE_CAMERA_SIZE && wire_camera_read(data, length, &camera_back) &&
                                            camera_back.pos[1] == 50.0f && camera_back.target[2] == -5.0f);
    camera.strength = 0.5f;
    check("scene wire: hold with a strength", wire_camera_write(data, sizeof data, &camera) == 0);
    camera.strength = 0.0f;
    camera.target[0] = nan;
    check("scene wire: hold at a target that is not a number", wire_camera_write(data, sizeof data, &camera) == 0);
    memset(&camera, 0, sizeof camera);
    check("scene wire: camera clear", wire_camera_write(data, sizeof data, &camera) == WIRE_CAMERA_SIZE);
    camera.tenths = 1;
    check("scene wire: camera clear with a time", wire_camera_write(data, sizeof data, &camera) == 0);

    memset(&world, 0, sizeof world);
    world.part = WIRE_WORLD_TINT;
    world.has_value = 1;
    world.color[0] = 255;
    world.color[3] = 100;
    world.tenths = 50;
    length = wire_world_write(data, sizeof data, &world);
    check("scene wire: tint has its size", length == WIRE_WORLD_SIZE + 2 + 4 && data[4] == WIRE_TYPE_WORLD);
    check("scene wire: tint roundtrip", wire_world_read(data, length, &world_back) && world_back.part == WIRE_WORLD_TINT &&
                                            world_back.color[0] == 255 && world_back.color[3] == 100 && world_back.tenths == 50);
    check_scene_sizes("world", data, length, read_world_any);
    world.tenths = 0;
    check("scene wire: a tint with no end", wire_world_write(data, sizeof data, &world) > 0);
    world.tenths = WIRE_SCENE_TENTHS_MAX + 1;
    check("scene wire: a tint for too long", wire_world_write(data, sizeof data, &world) == 0);
    world.tenths = 50;
    world.color[3] = WIRE_TINT_ALPHA_MAX + 1;
    check("scene wire: tint that hides the screen", wire_world_write(data, sizeof data, &world) == 0);
    world.color[3] = 0;
    check("scene wire: tint with a color and no alpha", wire_world_write(data, sizeof data, &world) == 0);
    memset(&world, 0, sizeof world);
    world.part = WIRE_WORLD_TINT;
    check("scene wire: tint clear", wire_world_write(data, sizeof data, &world) == WIRE_WORLD_SIZE);
    world.tenths = 5;
    check("scene wire: tint clear with a time", wire_world_write(data, sizeof data, &world) == 0);
    world.part = 0;
    world.tenths = 0;
    check("scene wire: part 0", wire_world_write(data, sizeof data, &world) == 0);
    world.part = WIRE_WORLD_PART_COUNT;
    check("scene wire: a part that is not known", wire_world_write(data, sizeof data, &world) == 0);

    memset(&world, 0, sizeof world);
    world.part = WIRE_WORLD_FOG;
    world.has_value = 1;
    world.number = 300;
    world.color[2] = 200;
    world.tenths = 600;
    length = wire_world_write(data, sizeof data, &world);
    check("scene wire: fog has its size", length == WIRE_WORLD_SIZE + 2 + 5);
    check("scene wire: fog roundtrip", wire_world_read(data, length, &world_back) && world_back.number == 300 && world_back.color[2] == 200);
    world.number = (unsigned)WIRE_FOG_MIN - 1;
    check("scene wire: fog too close", wire_world_write(data, sizeof data, &world) == 0);
    world.number = (unsigned)WIRE_FOG_MAX + 1;
    check("scene wire: fog too far", wire_world_write(data, sizeof data, &world) == 0);
    memset(&world, 0, sizeof world);
    world.part = WIRE_WORLD_HOUR;
    world.has_value = 1;
    world.number = 2400;
    world.tenths = 600;
    check("scene wire: hour 24", wire_world_write(data, sizeof data, &world) == 0);
    world.number = 1350;
    length = wire_world_write(data, sizeof data, &world);
    check("scene wire: hour", length == WIRE_WORLD_SIZE + 2 + 2 && wire_world_read(data, length, &world_back) && world_back.number == 1350);
    world.color[0] = 1;
    check("scene wire: hour with a color", wire_world_write(data, sizeof data, &world) == 0);
    memset(&world, 0, sizeof world);
    world.part = WIRE_WORLD_AMBIENT;
    world.has_value = 1;
    world.color[1] = 10;
    world.tenths = 600;
    length = wire_world_write(data, sizeof data, &world);
    check("scene wire: ambient", length == WIRE_WORLD_SIZE + 2 + 3 && wire_world_read(data, length, &world_back) && world_back.color[1] == 10);
    world.number = 5;
    check("scene wire: ambient with a number", wire_world_write(data, sizeof data, &world) == 0);
    /* A value of the wrong size for its part is bad. */
    world.number = 0;
    length = wire_world_write(data, sizeof data, &world);
    data[5] = WIRE_WORLD_HOUR; /* the value is 3 bytes: the size of an hour is 2 */
    check("scene wire: a value of the wrong size", !wire_world_read(data, length, &world_back));

    memset(&marker, 0, sizeof marker);
    marker.kind = WIRE_MARKER_ARROW;
    marker.slot = 7;
    marker.tenths = 300;
    marker.place[0] = 12.0f;
    marker.color[0] = 255;
    strcpy(marker.text, "Bank");
    length = wire_marker_write(data, sizeof data, &marker);
    check("scene wire: marker has its size", length == WIRE_MARKER_SIZE + TEXT_ITEM("Bank") && data[4] == WIRE_TYPE_MARKER);
    check("scene wire: marker roundtrip", wire_marker_read(data, length, &marker_back) && marker_back.slot == 7 &&
                                              marker_back.place[0] == 12.0f && strcmp(marker_back.text, "Bank") == 0);
    check_scene_sizes("marker", data, length, read_marker_any);
    marker.slot = WIRE_MARKER_SLOTS;
    check("scene wire: marker in a slot over the limit", wire_marker_write(data, sizeof data, &marker) == 0);
    marker.slot = 0;
    memset(marker.text, 'a', WIRE_MARKER_TEXT_SIZE);
    check("scene wire: marker text with no end", wire_marker_write(data, sizeof data, &marker) == 0);
    memset(marker.text, 0, sizeof marker.text);
    marker.place[1] = nan;
    check("scene wire: marker at a place that is not a number", wire_marker_write(data, sizeof data, &marker) == 0);
    marker.place[1] = 0.0f;
    marker.kind = WIRE_MARKER_CLEAR;
    check("scene wire: marker clear with a time", wire_marker_write(data, sizeof data, &marker) == 0);
    {
        WireShop shop = {7, 2, 2, {{0, WIRE_SHOP_BLOCKED, 0, 60}, {15, 0, WIRE_SHOP_NO_STOCK, 0}}}, shop_back;

        length = wire_shop_write(data, sizeof data, &shop);
        check("scene wire: shop roundtrip", length == WIRE_SHOP_SIZE + 2 + 2 * WIRE_SHOP_ROW_SIZE && data[4] == WIRE_TYPE_SHOP &&
                                                wire_shop_read(data, length, &shop_back) && memcmp(&shop, &shop_back, sizeof shop) == 0);
        check("scene wire: the key of a shop is its part", wire_state_info(data, length, &status_key, &status_tenths) && status_key.type == WIRE_TYPE_SHOP &&
                                                               status_key.entity == 0 && status_key.index == 2 && status_tenths == 0);
        shop.rows[1].place = 0;
        check("scene wire: shop with a row twice", wire_shop_write(data, sizeof data, &shop) == 0);
        shop.rows[1].place = 16;
        check("scene wire: shop with a row outside the part", wire_shop_write(data, sizeof data, &shop) == 0);
        shop.rows[1].place = 1;
        shop.rows[1].price = -1;
        check("scene wire: shop with a negative price", wire_shop_write(data, sizeof data, &shop) == 0);
        shop.rows[1].price = 0;
        shop.rows[1].flags = 8;
        check("scene wire: shop with an unknown flag", wire_shop_write(data, sizeof data, &shop) == 0);
        shop.count = 0;
        shop.shop = 0;
        check("scene wire: shop with no number", wire_shop_write(data, sizeof data, &shop) == 0);
        shop.shop = 7;
        length = wire_shop_write(data, sizeof data, &shop);
        check("scene wire: shop with no change", length == WIRE_SHOP_SIZE && wire_shop_read(data, length, &shop_back) && shop_back.count == 0);
        check_scene_sizes("shop", data, length, read_shop_any);
    }
    {
        WireTeam team = {200, WIRE_TEAM_BASE, 1, {100.5f, -3.0f}, 0}, team_back;

        length = wire_team_write(data, sizeof data, &team);
        check("scene wire: team roundtrip", length == WIRE_TEAM_SIZE + 2 + 8 && data[4] == WIRE_TYPE_TEAM && wire_team_read(data, length, &team_back) &&
                                                same_team(&team, &team_back));
        check("scene wire: the key of a team is the part and the team", wire_state_info(data, length, &status_key, &status_tenths) &&
                                                                             status_key.type == WIRE_TYPE_TEAM && status_key.entity == WIRE_TEAM_BASE &&
                                                                             status_key.index == 200 && status_tenths == 0);
        data[7] = WIRE_TEAM_PRICE;
        check("scene wire: team with the value of another part", !wire_team_read(data, length, &team_back));
        team.base[0] = nan;
        check("scene wire: team at a place that is not a number", wire_team_write(data, sizeof data, &team) == 0);
        team.base[0] = 0.0f;
        team.price = 5;
        check("scene wire: team with two values", wire_team_write(data, sizeof data, &team) == 0);
        team = (WireTeam){WIRE_TEAMS, WIRE_TEAM_BASE, 0, {0.0f, 0.0f}, 0};
        check("scene wire: team over the teams", wire_team_write(data, sizeof data, &team) == 0);
        team = (WireTeam){1, WIRE_TEAM_PARTS, 0, {0.0f, 0.0f}, 0};
        check("scene wire: team with an unknown part", wire_team_write(data, sizeof data, &team) == 0);
        team = (WireTeam){9, WIRE_TEAM_PRICE, 1, {0.0f, 0.0f}, -1};
        check("scene wire: team with a negative price", wire_team_write(data, sizeof data, &team) == 0);
        team.price = 0x7fffffff;
        length = wire_team_write(data, sizeof data, &team);
        check("scene wire: team with the largest price", wire_team_read(data, length, &team_back) && team_back.price == 0x7fffffff);
        team = (WireTeam){9, WIRE_TEAM_PRICE, 0, {0.0f, 0.0f}, 0};
        length = wire_team_write(data, sizeof data, &team);
        check("scene wire: team with no value", length == WIRE_TEAM_SIZE && wire_team_read(data, length, &team_back) && !team_back.has_value);
        check_scene_sizes("team", data, length, read_team_any);
    }
    {
        WireEntityState state = {WIRE_LOOK_OBJECT, 300, 0x80000001u, WIRE_ENTITY_STATE_BRAKE}, back;

        length = wire_entity_state_write(data, sizeof data, &state);
        check("scene wire: entity state roundtrip", length == WIRE_ENTITY_STATE_SIZE && data[4] == WIRE_TYPE_ENTITY_STATE && wire_entity_state_read(data, length, &back) &&
                                                        back.entity == state.entity && back.index == 300 && back.own == state.own && back.game == state.game);
        check("scene wire: the key of an entity state is the entity", wire_state_info(data, length, &status_key, &status_tenths) &&
                                                                          status_key.entity == WIRE_LOOK_OBJECT && status_key.index == 300 && status_tenths == 0);
        data[12] = 4;
        check("scene wire: entity state with an unknown flag", !wire_entity_state_read(data, length, &back));
        state.entity = WIRE_LOOK_HUMAN;
        check("scene wire: a human has no entity state", wire_entity_state_write(data, sizeof data, &state) == 0);
        state.entity = WIRE_LOOK_ITEM;
        state.index = WIRE_LOOK_INDEX_MAX;
        check("scene wire: entity state over the table", wire_entity_state_write(data, sizeof data, &state) == 0);
        state.index = 0;
        length = wire_entity_state_write(data, sizeof data, &state);
        check_scene_sizes("entity state", data, length, read_entity_state_any);
    }
    {
        static const WireMission full = {5, 7, 1, WIRE_MISSION_HAS_END | WIRE_MISSION_HAS_ITEM, 0, 17, 100, 0, 600, 2, {{1, 1, 1}, {0, 2, 3}}, "7th Street", "", "Go"};
        WireMission mission = full, back;
        int i;

        length = wire_mission_write(data, sizeof data, &mission);
        check("scene wire: mission roundtrip", length > WIRE_MISSION_SIZE && data[4] == WIRE_TYPE_MISSION && wire_mission_read(data, length, &back) &&
                                                   same_mission(&mission, &back));
        mission.objectives[1].flags = WIRE_OBJECTIVE_HIDDEN;
        mission.objectives[1].progress = 0;
        length = wire_mission_write(data, sizeof data, &mission);
        check("scene wire: mission with a hidden objective", length > 0 && wire_mission_read(data, length, &back) && same_mission(&mission, &back));
        mission = full;
        length = wire_mission_write(data, sizeof data, &mission);
        check("scene wire: the key of a mission is the slot", wire_state_info(data, length, &status_key, &status_tenths) && status_key.type == WIRE_TYPE_MISSION &&
                                                                  status_key.index == 5 && status_tenths == 0);
        check_scene_sizes("mission", data, length, read_mission_any);
        data[5] = WIRE_MISSION_SLOTS;
        check("scene wire: mission over the slots", !wire_mission_read(data, length, &back));
        data[5] = 5;
        data[6] = data[7] = 0xff;
        check("scene wire: no mission with values", !wire_mission_read(data, length, &back));
        mission.objectives[1].progress = 4;
        check("scene wire: mission with too much progress", wire_mission_write(data, sizeof data, &mission) == 0);
        mission = full;
        mission.partner = 1;
        check("scene wire: mission with a partner and no flag", wire_mission_write(data, sizeof data, &mission) == 0);
        mission = full;
        mission.objective_count = WIRE_MISSION_OBJECTIVES + 1;
        check("scene wire: mission with too many objectives", wire_mission_write(data, sizeof data, &mission) == 0);
        mission = full;
        memset(mission.description, 'a', sizeof mission.description);
        check("scene wire: mission with a text that has no end", wire_mission_write(data, sizeof data, &mission) == 0);
        memset(&mission, 0, sizeof mission);
        mission.slot = 9;
        mission.mission = WIRE_NO_MISSION;
        length = wire_mission_write(data, sizeof data, &mission);
        check("scene wire: a slot with no mission", length == WIRE_MISSION_SIZE && wire_mission_read(data, length, &back) && back.mission == WIRE_NO_MISSION);
        /* All the texts at their most must fit in a packet. */
        mission = full;
        mission.objective_count = WIRE_MISSION_OBJECTIVES;
        for (i = 0; i < WIRE_MISSION_OBJECTIVES; i++)
            mission.objectives[i] = (WireMissionObjective){0, 0, 1};
        memset(mission.location, 'a', sizeof mission.location - 1);
        memset(mission.destination, 'a', sizeof mission.destination - 1);
        memset(mission.description, 'a', sizeof mission.description - 1);
        check("scene wire: the largest mission", wire_mission_write(data, sizeof data, &mission) > 0);
    }
    length = wire_status_write(data, sizeof data, &status);
    check("scene wire: status roundtrip", length == WIRE_STATUS_SIZE && data[4] == WIRE_TYPE_STATUS && wire_status_read(data, length, &status_back) &&
                                              status_back.slot == 3 && status_back.status == 7 && status_back.seconds == 120);
    check("scene wire: the key of a status is its slot", wire_state_info(data, length, &status_key, &status_tenths) && status_key.type == WIRE_TYPE_STATUS &&
                                                             status_key.entity == 0 && status_key.index == 3 && status_tenths == 1200);
    check_scene_sizes("status", data, length, read_status_any);
    status.status = 0;
    check("scene wire: status clear with a time", wire_status_write(data, sizeof data, &status) == 0);
    status.seconds = 0;
    check("scene wire: status clear", wire_status_write(data, sizeof data, &status) == WIRE_STATUS_SIZE);
    status = (WireStatus){WIRE_STATUS_SLOTS - 1, 65535, WIRE_STATUS_SECONDS_MAX};
    length = wire_status_write(data, sizeof data, &status);
    check("scene wire: the largest status", wire_status_read(data, length, &status_back) && status_back.slot == 255 && status_back.status == 65535 &&
                                                status_back.seconds == 365u * 24u * 60u * 60u);
    check("scene wire: its key", wire_state_info(data, length, &status_key, &status_tenths) && status_key.index == 255 && status_tenths == 315360000u);
    data[11] = 255;
    check("scene wire: status with a time over the limit", !wire_status_read(data, length, &status_back));
    status.seconds++;
    check("scene wire: status with a time over the limit is not written", wire_status_write(data, sizeof data, &status) == 0);
    memset(&marker, 0, sizeof marker);
    marker.slot = 3;
    check("scene wire: marker clear", wire_marker_write(data, sizeof data, &marker) == WIRE_MARKER_SIZE);

    {
        WireTag tag, tag_back;

        memset(&tag, 0, sizeof tag);
        tag.style.size = 16;
        tag.style.alpha = 255;
        tag.kind = WIRE_TAG_HUMAN;
        tag.slot = 15;
        tag.index = 12;
        tag.tenths = 100;
        tag.color[1] = 200;
        strcpy(tag.text, "Sheriff");
        length = wire_tag_write(data, sizeof data, &tag);
        check("scene wire: tag has its size", length == WIRE_TAG_SIZE + TEXT_ITEM("Sheriff") && data[4] == WIRE_TYPE_TAG);
        check("scene wire: tag roundtrip", wire_tag_read(data, length, &tag_back) && tag_back.index == 12 && tag_back.slot == 15 &&
                                               strcmp(tag_back.text, "Sheriff") == 0);
        check_scene_sizes("tag", data, length, read_tag_any);
        tag.place[0] = 1.0f;
        check("scene wire: a tag of an entity with a place", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.place[0] = 0.0f;
        tag.index = WIRE_LOOK_INDEX_MAX;
        check("scene wire: a tag of an entity over the limit", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.index = 3;
        tag.slot = WIRE_TAG_SLOTS;
        check("scene wire: a tag in a slot over the limit", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.slot = 0;
        memset(tag.text, 0, sizeof tag.text);
        check("scene wire: a tag with no text", wire_tag_write(data, sizeof data, &tag) == 0);
        strcpy(tag.text, "Bank");
        tag.kind = WIRE_TAG_PLACE;
        check("scene wire: a tag of a place with an entity", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.index = 0;
        tag.place[1] = 50.0f;
        check("scene wire: a tag of a place", wire_tag_write(data, sizeof data, &tag) == WIRE_TAG_SIZE + TEXT_ITEM("Bank"));
        tag.place[2] = nan;
        check("scene wire: a tag at a place that is not a number", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.place[2] = 0.0f;
        memset(tag.text, 'a', WIRE_TAG_TEXT_SIZE);
        check("scene wire: a tag text with no end", wire_tag_write(data, sizeof data, &tag) == 0);
        memset(&tag, 0, sizeof tag);
        check("scene wire: tag clear", wire_tag_write(data, sizeof data, &tag) == WIRE_TAG_SIZE);
        tag.tenths = 1;
        check("scene wire: tag clear with a time", wire_tag_write(data, sizeof data, &tag) == 0);

        /* The style, the rules of show and hide, the last slot. */
        memset(&tag, 0, sizeof tag);
        tag.kind = WIRE_TAG_ITEM;
        tag.slot = WIRE_TAG_SLOTS - 1;
        tag.index = WIRE_LOOK_INDEX_MAX - 1;
        tag.tenths = 600;
        tag.style.font = 1;
        tag.style.size = WIRE_STYLE_SIZE_MAX;
        tag.style.flags = WIRE_STYLE_SHADOW | WIRE_STYLE_OUTLINE | WIRE_STYLE_BOX | WIRE_STYLE_BLINK | WIRE_STYLE_BOB | WIRE_STYLE_PULSE;
        tag.style.alpha = 1;
        tag.style.box_alpha = 128;
        tag.near_units = 2;
        tag.far_units = 100;
        tag.cone = WIRE_TAG_CONE_MAX;
        tag.fade = WIRE_TAG_FADE_MAX;
        tag.hidden = 1;
        strcpy(tag.text, "Last slot, every style");
        length = wire_tag_write(data, sizeof data, &tag);
        check("scene wire: a tag with every style", length == WIRE_TAG_SIZE + TEXT_ITEM("Last slot, every style") && wire_tag_read(data, length, &tag_back) &&
                                                        tag_back.slot == WIRE_TAG_SLOTS - 1 && tag_back.style.box_alpha == 128 &&
                                                        tag_back.far_units == 100 && tag_back.hidden == 1);
        tag.style.box_alpha = 0;
        check("scene wire: a box with no alpha", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.style.box_alpha = 128;
        tag.style.flags = WIRE_STYLE_SHADOW;
        check("scene wire: a box alpha with no box", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.style.flags = 1 << WIRE_STYLE_ALIGN_SHIFT;
        tag.style.box_alpha = 0;
        check("scene wire: a tag with a screen align", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.style.flags = 0x1000;
        check("scene wire: an unknown style flag", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.style.flags = 0;
        tag.style.font = WIRE_STYLE_FONTS;
        check("scene wire: an unknown font", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.style.font = 0;
        tag.style.size = WIRE_STYLE_SIZE_MAX + 1;
        check("scene wire: a size over the limit", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.style.size = WIRE_STYLE_SIZE_MIN - 1;
        check("scene wire: a size under the limit", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.style.size = 16;
        tag.style.alpha = 0;
        check("scene wire: a style with no alpha", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.style.alpha = 255;
        tag.near_units = 200;
        check("scene wire: a near distance past the far distance", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.near_units = 2;
        tag.cone = WIRE_TAG_CONE_MAX + 1;
        check("scene wire: a cone over the limit", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.cone = 0;
        tag.fade = WIRE_TAG_FADE_MAX + 1;
        check("scene wire: a fade over the limit", wire_tag_write(data, sizeof data, &tag) == 0);
        tag.fade = 0;
        tag.hidden = 2;
        check("scene wire: a hidden flag over one", wire_tag_write(data, sizeof data, &tag) == 0);
    }

    {
        WireTagShow show, show_back;

        memset(&show, 0, sizeof show);
        show.first = WIRE_TAG_SLOTS - 4;
        show.count = 4;
        show.hidden = 1;
        length = wire_tag_show_write(data, sizeof data, &show);
        check("scene wire: tag show", length == WIRE_TAG_SHOW_SIZE && wire_tag_show_read(data, length, &show_back) &&
                                          show_back.first == WIRE_TAG_SLOTS - 4 && show_back.hidden == 1);
        check_scene_sizes("tag show", data, length, read_tag_show_any);
        show.count = 5;
        check("scene wire: tag show past the last slot", wire_tag_show_write(data, sizeof data, &show) == 0);
        show.count = 0;
        check("scene wire: tag show of no slot", wire_tag_show_write(data, sizeof data, &show) == 0);
        show.count = 1;
        show.hidden = 2;
        check("scene wire: tag show with a flag over one", wire_tag_show_write(data, sizeof data, &show) == 0);
    }
    {
        WireAppearance a, back;

        memset(&a, 0, sizeof a);
        a.entity = WIRE_LOOK_ITEM;
        a.index = WIRE_LOOK_INDEX_MAX - 1;
        a.body = WIRE_APPEARANCE_BODIES;
        a.skin = WIRE_APPEARANCE_SKINS - 1;
        a.has_parts = 1;
        a.parts = 0xffffffffu;
        a.scale = WIRE_APPEARANCE_SCALE_MAX;
        length = wire_appearance_write(data, sizeof data, &a);
        check("scene wire: appearance", length == WIRE_APPEARANCE_SIZE + 6 + 3 && wire_appearance_read(data, length, &back) &&
                                            memcmp(&a, &back, sizeof a) == 0);
        check_scene_sizes("appearance", data, length, read_appearance_any);
        memset(&a, 0, sizeof a);
        a.entity = WIRE_LOOK_HUMAN;
        check("scene wire: appearance that takes the body away", wire_appearance_write(data, sizeof data, &a) == WIRE_APPEARANCE_SIZE);
        a.entity = 0;
        check("scene wire: appearance of no kind", wire_appearance_write(data, sizeof data, &a) == 0);
        a.entity = WIRE_LOOK_ENTITY_COUNT;
        check("scene wire: appearance of a kind that does not exist", wire_appearance_write(data, sizeof data, &a) == 0);
        a.entity = WIRE_LOOK_HUMAN;
        a.index = WIRE_LOOK_INDEX_MAX;
        check("scene wire: appearance past the last index", wire_appearance_write(data, sizeof data, &a) == 0);
        a.index = 0;
        a.body = WIRE_APPEARANCE_BODIES + 1;
        check("scene wire: appearance with a body past the catalog", wire_appearance_write(data, sizeof data, &a) == 0);
        a.body = 1;
        a.skin = WIRE_APPEARANCE_SKINS;
        check("scene wire: appearance with a skin past the sets", wire_appearance_write(data, sizeof data, &a) == 0);
        a.skin = 0;
        a.parts = 1;
        check("scene wire: a mask with no item is not canonical", wire_appearance_write(data, sizeof data, &a) == 0);
        a.parts = 0;
        a.scale = WIRE_APPEARANCE_SCALE_MIN - 1;
        check("scene wire: appearance with a scale under the range", wire_appearance_write(data, sizeof data, &a) == 0);
        a.scale = WIRE_APPEARANCE_SCALE_MAX + 1;
        check("scene wire: appearance with a scale over the range", wire_appearance_write(data, sizeof data, &a) == 0);
        a.scale = 0;
        /* A reader skips an item that it does not know, so a later server can add one (the color of the entity). */
        memset(&a, 0, sizeof a);
        a.entity = WIRE_LOOK_HUMAN;
        a.body = 1;
        length = wire_appearance_write(data, sizeof data, &a);
        check("scene wire: a bare appearance is the core", length == WIRE_APPEARANCE_SIZE);
        data[length] = 50;
        data[length + 1] = 3;
        data[length + 2] = 255;
        data[length + 3] = 0;
        data[length + 4] = 0;
        check("scene wire: an appearance with a later item is read", wire_appearance_read(data, length + 5, &back) && back.body == 1);
        data[length] = WIRE_APPEARANCE_ITEM_SCALE;
        data[length + 1] = 2;
        check("scene wire: a scale item of two bytes is bad", !wire_appearance_read(data, length + 4, &back));
        data[length + 1] = 1;
        data[length + 2] = 0;
        check("scene wire: a scale item of 0 is bad", !wire_appearance_read(data, length + 3, &back));
        /* The body of the game has nothing else. */
        memset(&a, 0, sizeof a);
        a.entity = WIRE_LOOK_HUMAN;
        a.body = WIRE_APPEARANCE_BODY_GAME;
        length = wire_appearance_write(data, sizeof data, &a);
        check("scene wire: the body of the game", length == WIRE_APPEARANCE_SIZE && wire_appearance_read(data, length, &back) &&
                                                       back.body == WIRE_APPEARANCE_BODY_GAME);
        a.skin = 1;
        check("scene wire: the body of the game with a skin", wire_appearance_write(data, sizeof data, &a) == 0);
        a.skin = 0;
        a.has_parts = 1;
        check("scene wire: the body of the game with parts", wire_appearance_write(data, sizeof data, &a) == 0);
        a.has_parts = 0;
        a.scale = 64;
        check("scene wire: the body of the game with a scale", wire_appearance_write(data, sizeof data, &a) == 0);
    }

    {
        WireText message, message_back;

        memset(&message, 0, sizeof message);
        message.kind = WIRE_TEXT_TITLE;
        message.tenths = 30;
        message.color[0] = 255;
        message.style.size = 16;
        message.style.alpha = 255;
        message.style.flags = (2 << WIRE_STYLE_ALIGN_SHIFT) | WIRE_STYLE_SHADOW;
        strcpy(message.text, "A line for the screen");
        length = wire_text_write(data, sizeof data, &message);
        check("scene wire: text", length == WIRE_TEXT_SIZE + TEXT_ITEM("A line for the screen") && data[4] == WIRE_TYPE_TEXT &&
                                      wire_text_read(data, length, &message_back) && strcmp(message_back.text, message.text) == 0);
        check_scene_sizes("text", data, length, read_text_any);
        message.style.flags = 3 << WIRE_STYLE_ALIGN_SHIFT;
        check("scene wire: text with an unknown align", wire_text_write(data, sizeof data, &message) == 0);
        message.style.flags = 0;
        message.tenths = WIRE_TEXT_TENTHS_MAX + 1;
        check("scene wire: text over the time limit", wire_text_write(data, sizeof data, &message) == 0);
        message.tenths = 30;
        message.kind = WIRE_TEXT_KIND_COUNT;
        check("scene wire: text of an unknown kind", wire_text_write(data, sizeof data, &message) == 0);
        message.kind = WIRE_TEXT_FEED;
        message.text[0] = 0;
        check("scene wire: text with no characters", wire_text_write(data, sizeof data, &message) == 0);
        memset(message.text, 'a', WIRE_TEXT_TEXT_SIZE);
        check("scene wire: text with no end", wire_text_write(data, sizeof data, &message) == 0);
        strcpy(message.text, "tab\there");
        message.text[3] = 9;
        check("scene wire: text with a control character", wire_text_write(data, sizeof data, &message) == 0);
        memset(&message, 0, sizeof message);
        check("scene wire: text clear", wire_text_write(data, sizeof data, &message) == WIRE_TEXT_SIZE);
        message.tenths = 1;
        check("scene wire: text clear with a time", wire_text_write(data, sizeof data, &message) == 0);
    }
}

/* The token of the last session that a client got. */
typedef struct Token {
    uint8_t token[WIRE_TOKEN_SIZE];
} Token;

/* An ack as a client sends it. */
static size_t sent_ack(uint8_t packet[WIRE_PACKET_MAX], const WireStateAcks *acks, const Token *token)
{
    WireStamp stamp;

    memset(&stamp, 0, sizeof stamp);
    stamp.token = token->token;
    return wire_stamp(packet, WIRE_PACKET_MAX, wire_state_ack_write(packet, WIRE_PACKET_MAX, acks), &stamp);
}

/* The rule of the texts (utf8.h). */
static void test_utf8(void)
{
    static const struct { const char *name, *text; int good; } texts[] = {
        {"plain", "Hello", 1},
        {"accents", "a\xc3\xa7\xc3\xa3o", 1},
        {"three and four bytes", "\xe2\x82\xac \xf0\x9f\x98\x80", 1},
        {"a cut letter", "a\xc3", 0},
        {"a loose second byte", "\x80", 0},
        {"an overlong slash", "\xc0\xaf", 0},
        {"an overlong slash of three bytes", "\xe0\x80\xaf", 0},
        {"a surrogate", "\xed\xa0\x80", 0},
        {"a number past the last", "\xf4\x90\x80\x80", 0},
        {"a new line", "a\nb", 0},
        {"a control character of two bytes", "\xc2\x85", 0},
        {"a mark that turns the text", "\xe2\x80\xae" "abc", 0},
        {"a mark that isolates the text", "\xe2\x81\xa6" "abc", 0},
    };
    char name[96];
    size_t i;

    for (i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        snprintf(name, sizeof name, "utf8: %s", texts[i].name);
        check(name, utf8_text_ok(texts[i].text, strlen(texts[i].text)) == texts[i].good);
    }
}

/* The wire of the ack of a state, and the host that keeps the states until the client confirms them. */
static void test_state_ack(void)
{
    static Offer offer;
    HostAddress a = address_of(10, 0, 1, 1, 5000), b = address_of(10, 0, 1, 2, 5000), to;
    HostAppearance ap;
    HostWorld tint;
    WireStateAcks acks, back;
    Token a_token, b_token;
    WireStateKey key;
    WireItems items = {0};
    uint8_t out[WIRE_GAME_PACKET_MAX], again[WIRE_GAME_PACKET_MAX], packet[WIRE_PACKET_MAX];
    HostReply reply;
    unsigned tenths;
    size_t length, resent;
    Host *host;
    int i;

    /* The wire. */
    memset(&acks, 0, sizeof acks);
    acks.count = 2;
    acks.entry[0].key.type = WIRE_TYPE_APPEARANCE;
    acks.entry[0].key.entity = WIRE_LOOK_HUMAN;
    acks.entry[0].key.index = 5;
    acks.entry[0].sequence = 7;
    acks.entry[1].key.type = WIRE_TYPE_WORLD;
    acks.entry[1].sequence = 65535;
    length = wire_state_ack_write(packet, sizeof packet, &acks);
    check("ack wire: size", length == WIRE_STATE_ACK_SIZE + 2 + 12 && packet[4] == WIRE_TYPE_STATE_ACK);
    check("ack wire: round trip", wire_state_ack_read(packet, length, &back) && back.count == 2 && memcmp(&back, &acks, sizeof acks) == 0);
    check("ack wire: one byte short", !wire_state_ack_read(packet, length - 1, &back));
    acks.count = 0;
    check("ack wire: an ack with no entry is not written", wire_state_ack_write(packet, sizeof packet, &acks) == 0);
    acks.count = WIRE_STATE_ACK_MAX;
    for (i = 0; i < WIRE_STATE_ACK_MAX; i++) {
        acks.entry[i].key.type = WIRE_TYPE_TAG;
        acks.entry[i].key.index = (uint16_t)i;
        acks.entry[i].sequence = (uint16_t)(i + 1);
    }
    length = wire_state_ack_write(packet, sizeof packet, &acks);
    check("ack wire: the most entries", length == WIRE_STATE_ACK_SIZE + 2 + WIRE_STATE_ACK_MAX * WIRE_STATE_ACK_ENTRY_SIZE &&
                                            wire_state_ack_read(packet, length, &back) && back.count == WIRE_STATE_ACK_MAX);
    acks.count = 1;
    acks.entry[0].key.type = WIRE_TYPE_EFFECT;
    check("ack wire: only a state type is acked", wire_state_ack_write(packet, sizeof packet, &acks) == 0);
    memset(&acks, 0, sizeof acks);
    acks.count = 1;
    acks.entry[0].key.type = WIRE_TYPE_WORLD;
    length = wire_state_ack_write(packet, sizeof packet, &acks);
    packet[WIRE_STATE_ACK_SIZE + 1] = 5; /* the list is not a whole number of entries */
    check("ack wire: half an entry is bad", !wire_state_ack_read(packet, length - 1, &back));
    packet[WIRE_STATE_ACK_SIZE + 1] = WIRE_STATE_ACK_ENTRY_SIZE;
    packet[WIRE_STATE_ACK_SIZE + 2] = WIRE_TYPE_EFFECT;
    check("ack wire: an entry of an event type is bad", !wire_state_ack_read(packet, length, &back));

    /* The key of each state packet. */
    memset(&ap, 0, sizeof ap);
    ap.entity = WIRE_LOOK_ITEM;
    ap.index = 300;
    ap.body = 2;
    {
        WireAppearance wa;

        memset(&wa, 0, sizeof wa);
        wa.entity = WIRE_LOOK_ITEM;
        wa.index = 300;
        wa.body = 2;
        length = wire_appearance_write(out, sizeof out, &wa);
        check("ack key: appearance", wire_state_info(out, length, &key, &tenths) && key.type == WIRE_TYPE_APPEARANCE &&
                                         key.entity == WIRE_LOOK_ITEM && key.index == 300 && tenths == 0);
    }
    check("ack key: not a state", !wire_state_info(out, 4, &key, &tenths));
    out[4] = WIRE_TYPE_EFFECT;
    check("ack key: an event is not a state", !wire_state_info(out, WIRE_EFFECT_SIZE, &key, &tenths));

    /* The host. */
    disk_clear();
    disk_text("mods/alpha/mod.ini", "id=alpha\nname=Alpha\nversion=1.0\nformat=2\n");
    disk_file("mods/alpha/sound/alarm.wav", wav_header, sizeof wav_header, 100);
    host = start(NULL);
    test_features = WIRE_FEATURE_APPEARANCE | WIRE_FEATURE_STATE_ACK;
    check("ack host: a client with the feature", join_with_offer(host, &a, WIRE_ANSWER_CAN_LOAD_MAPS | WIRE_ANSWER_GAME_PACKETS, &offer));
    memcpy(a_token.token, last_token, sizeof last_token);
    test_features = WIRE_FEATURE_APPEARANCE;
    check("ack host: a client with no feature", join_with_offer(host, &b, WIRE_ANSWER_CAN_LOAD_MAPS | WIRE_ANSWER_GAME_PACKETS, &offer));
    memcpy(b_token.token, last_token, sizeof last_token);
    test_features = 0;
    memset(&ap, 0, sizeof ap);
    ap.entity = WIRE_LOOK_HUMAN;
    ap.index = 5;
    ap.body = 1;
    length = host_set_appearance(host, &a, &ap, 1000, out);
    check("ack host: the packet has a sequence", length == WIRE_APPEARANCE_SIZE + 4 + TOKEN_ITEM && wire_packet_items(out, length, &items) &&
                                                     items.has_sequence && items.sequence == 1);
    check("ack host: the packet has the token of the session", items.has_token && memcmp(items.token, a_token.token, WIRE_TOKEN_SIZE) == 0);
    check("ack host: a server that gave no point sends none", !items.has_point);
    check("ack host: the packet still reads", wire_appearance_read(out, length, (WireAppearance[1]){0}));
    check("ack host: a client with no feature gets no sequence", host_set_appearance(host, &b, &ap, 1000, again) == WIRE_APPEARANCE_SIZE + TOKEN_ITEM);
    check("ack host: nothing is due at once", host_poll_states(host, 1100, &to, again) == 0);
    resent = host_poll_states(host, 1250, &to, again);
    check("ack host: the state comes again after 250 ms to the same client",
          resent == length && memcmp(again, out, length) == 0 && memcmp(&to, &a, sizeof a) == 0);
    check("ack host: the wait grows", host_poll_states(host, 1300, &to, again) == 0 && host_poll_states(host, 1750, &to, again) == length);
    check("ack host: only one state is due", host_poll_states(host, 1750, &to, again) == 0);

    /* A new value of the same key replaces the old one and takes the next sequence number. */
    ap.body = 2;
    length = host_set_appearance(host, &a, &ap, 2000, out);
    check("ack host: a new value gets the next sequence", wire_packet_items(out, length, &items) && items.sequence == 2);
    resent = host_poll_states(host, 2250, &to, again);
    check("ack host: the new value is the one that comes again", resent == length && memcmp(again, out, length) == 0);
    check("ack host: the old value is gone", host_poll_states(host, 2250, &to, again) == 0);

    /* An ack of the old sequence changes nothing. The ack of the new one stops the resend. */
    memset(&acks, 0, sizeof acks);
    acks.count = 1;
    acks.entry[0].key.type = WIRE_TYPE_APPEARANCE;
    acks.entry[0].key.entity = WIRE_LOOK_HUMAN;
    acks.entry[0].key.index = 5;
    acks.entry[0].sequence = 1;
    length = sent_ack(packet, &acks, &a_token);
    check("ack host: an ack is for the host", host_on_packet(host, &a, packet, length, 2300, &reply) == HOST_PACKET_HOST);
    check("ack host: an old sequence does not confirm", host_poll_states(host, 4300, &to, again) > 0);
    acks.entry[0].sequence = 2;
    length = sent_ack(packet, &acks, &b_token);
    host_on_packet(host, &b, packet, length, 4400, &reply);
    check("ack host: the ack of another client does not confirm", host_poll_states(host, 9000, &to, again) > 0);
    host_on_packet(host, &a, packet, length, 9050, &reply);
    host_on_packet(host, &a, packet, wire_state_ack_write(packet, sizeof packet, &acks), 9060, &reply);
    check("ack host: an ack with a wrong token or no token does not confirm", host_poll_states(host, 14000, &to, again) > 0);
    length = sent_ack(packet, &acks, &a_token);
    host_on_packet(host, &a, packet, length, 14100, &reply);
    check("ack host: the ack stops the resend", host_poll_states(host, 20000, &to, again) == 0);

    /* A state with a time stops when the time is over, and the host gives up after a minute. */
    memset(&tint, 0, sizeof tint);
    tint.part = WIRE_WORLD_TINT;
    tint.color[0] = 255;
    tint.color[3] = 100;
    tint.tenths = 5;
    length = host_set_world(host, &a, &tint, 30000, out);
    check("ack host: a tint is kept", length == WIRE_WORLD_SIZE + 2 + 4 + 4 + TOKEN_ITEM);
    check("ack host: a tint comes again", host_poll_states(host, 30250, &to, again) == length);
    check("ack host: a tint stops at the end of its time", host_poll_states(host, 30600, &to, again) == 0);
    ap.index = 6;
    host_set_appearance(host, &a, &ap, 40000, out);
    check("ack host: the host gives up after 60 s", host_poll_states(host, 100001, &to, again) == 0);

    /* Two hides of tags are for other slots, so both come again. */
    host_show_tags(host, &a, 0, 10, 1, 101000, out);
    host_show_tags(host, &a, 0, 4, 0, 101000, out);
    check("ack host: a tag show never takes the place of another", host_poll_states(host, 101250, &to, again) > 0 &&
                                                                       host_poll_states(host, 101250, &to, again) > 0 &&
                                                                       host_poll_states(host, 101250, &to, again) == 0);

    /* The point of the game: in a packet about an entity, and in no other packet. */
    host_set_game_point(host, 0x10002, 0x1fffe);
    length = host_set_appearance(host, &b, &ap, 110000, out);
    check("point: an appearance has it", wire_packet_items(out, length, &items) && items.has_point && items.point.round == 2 &&
                                             items.point.event == 0xfffe);
    length = host_set_world(host, &b, &tint, 110000, out);
    check("point: the world has none", wire_packet_items(out, length, &items) && !items.has_point);
    {
        HostTag tag = {WIRE_TAG_HUMAN, 1, 7, 50, {0.0f, 0.0f, 0.0f}, {255, 255, 255}, NULL, 0, 0, 0, 0, 0, "Sheriff"};

        length = host_set_tag(host, &b, &tag, 110000, out);
        check("point: the tag of a human has it", wire_packet_items(out, length, &items) && items.has_point);
        tag.kind = WIRE_TAG_PLACE;
        tag.index = 0;
        length = host_set_tag(host, &b, &tag, 110000, out);
        check("point: the tag of a place has none", length > 0 && wire_packet_items(out, length, &items) && !items.has_point);
    }

    /* The share of one client. */
    for (i = 0; i < CONTENT_STATES_PER_CLIENT + 6; i++) {
        ap.index = (int)(100 + i);
        host_set_appearance(host, &a, &ap, 200000 + (uint64_t)i * 20, out);
    }
    for (i = 0, length = 0; i < CONTENT_STATES_PER_CLIENT + 100; i++) {
        size_t n = host_poll_states(host, 215000, &to, again);

        if (n == 0)
            break;
        length++;
    }
    check("ack host: a client holds at most CONTENT_STATES_PER_CLIENT states", length == CONTENT_STATES_PER_CLIENT);
    host_destroy(host);
}

static void test_peer_api(void)
{
    static const HostAddress older = {{10, 0, 0, 1}, 4, 3001}, same = {{10, 0, 0, 2}, 4, 3002},
                             newer = {{10, 0, 0, 3}, 4, 3003}, vanilla = {{10, 0, 0, 4}, 4, 3004};
    const struct { const HostAddress *address; int answer_api; int expected; } peers[] = {
        {&older, 1, 1}, {&same, WIRE_API, WIRE_API}, {&newer, WIRE_API + 5, WIRE_API}};
    Host *host;
    HostReply reply;
    WireRing ring;
    WireAnswer answer;
    uint8_t packet[WIRE_ANSWER_SIZE];
    size_t i;

    disk_clear();
    disk_text("mods/alpha/mod.ini", "id=alpha\nname=Alpha\nversion=1.0\nformat=2\n");
    disk_file("mods/alpha/sound/alarm.wav", wav_header, sizeof wav_header, 100);
    host = start(NULL);
    check("api: an unknown address has no version", host_peer_api(host, &older) == 0);
    check("api: the host rings with its own version", join_from(host, &older, 0, &reply) == HOST_PACKET_HOST &&
                                                       wire_ring_read(reply.data, reply.length, &ring) && ring.wire_api == WIRE_API);
    check("api: no version before the answer", host_peer_api(host, &older) == 0);
    for (i = 0; i < sizeof peers / sizeof peers[0]; i++) {
        char label[64];

        join_from(host, peers[i].address, 0, &reply);
        wire_ring_read(reply.data, reply.length, &ring);
        answer_for(&ring, &answer, 1);
        answer.wire_api = (uint8_t)peers[i].answer_api;
        wire_answer_write(packet, sizeof packet, &answer);
        host_on_packet(host, peers[i].address, packet, sizeof packet, 0, &reply);
        snprintf(label, sizeof label, "api: the lower version is used (answer %d)", peers[i].answer_api);
        check(label, host_state(host, peers[i].address) == HOST_STATE_READY &&
                         host_peer_api(host, peers[i].address) == peers[i].expected);
    }
    check("api: the wide item types need version 2", WIRE_API >= WIRE_API_WIDE_ITEMS && host_peer_api(host, &older) < WIRE_API_WIDE_ITEMS);
    check("api: a vanilla client sent no answer and has no version", join_from(host, &vanilla, 0, &reply) == HOST_PACKET_HOST &&
                                                                       host_peer_api(host, &vanilla) == 0);
    host_destroy(host);
}

static void test_game_packets(void)
{
    static Offer offer;
    static AssetRegistry client_sounds, client_textures;
    AssetRegistryMod order[OFFER_MAX_MODS];
    HostAddress a = address_of(10, 0, 0, 1, 5000), b = address_of(10, 0, 0, 2, 5000), c = address_of(10, 0, 0, 3, 5000);
    HostReply reply;
    HostWidget widget;
    WireSound sound;
    WireWidget shown;
    uint8_t out[WIRE_GAME_PACKET_MAX];
    float place[3] = {10.0f, 20.0f, 30.0f};
    size_t length;
    Host *host;
    int m;

    disk_clear();
    disk_text("mods/alpha/mod.ini", "id=alpha\nname=Alpha\nversion=1.0\nformat=2\n");
    disk_file("mods/alpha/sound/zz_beep.wav", wav_header, sizeof wav_header, 100);
    disk_file("mods/alpha/sound/alarm.wav", wav_header, sizeof wav_header, 100);
    disk_file("mods/alpha/sound/44magnum.wav", wav_header, sizeof wav_header, 100);
    disk_file("mods/alpha/texture/flag.png", png_header, sizeof png_header, 100);
    disk_text("mods/beta/mod.ini", "id=beta\nname=Beta\nversion=1.0\nformat=2\n");
    disk_file("mods/beta/sound/alarm.wav", wav_header, sizeof wav_header, 100);
    host = start(NULL);
    check("game: two mods", host_catalog(host)->mod_count == 2);
    check("game: no packet before the handshake", host_play_sound(host, &a, "alpha:alarm", NULL, 1.0f, 1.0f, 0, out) == 0);
    test_features = WIRE_FEATURE_APPEARANCE;
    check("game: offer for a client that reads game packets",
          join_with_offer(host, &a, WIRE_ANSWER_CAN_LOAD_MAPS | WIRE_ANSWER_GAME_PACKETS, &offer));
    test_features = 0;

    /* The client counts the mods of its offer as session_activate does. */
    for (m = 0; m < offer.mod_count; m++) {
        order[m].id = offer.mods[m].id;
        order[m].paths = offer.mods[m].files;
        order[m].stride = sizeof *offer.mods[m].files;
        order[m].count = offer.mods[m].file_count;
    }
    asset_registry_build(&client_sounds, ASSET_KIND_SOUND, order, offer.mod_count);
    asset_registry_build(&client_textures, ASSET_KIND_TEXTURE, order, offer.mod_count);

    memset(&sound, 0, sizeof sound);
    memset(&shown, 0, sizeof shown);
    length = host_play_sound(host, &a, "alpha:alarm", place, 0.5f, 1.0f, 10, out);
    check("game: a sound at a place", length == WIRE_SOUND_SIZE + 2 + 12 + TOKEN_ITEM && wire_sound_read(out, length, &sound) &&
                                          sound.at_place && sound.place[1] == 20.0f && sound.gain == 0.5f);
    check("game: the host and the client give the same number",
          sound.sound == asset_registry_find(&client_sounds, "alpha", "alarm") && sound.sound == ASSET_SOUND_FIRST);
    length = host_play_sound(host, &a, "alpha:zz_beep", NULL, 1.0f, 1.0f, 10, out);
    check("game: a sound to the player", length == WIRE_SOUND_SIZE + TOKEN_ITEM && wire_sound_read(out, length, &sound) &&
                                             !sound.at_place && sound.sound == asset_registry_find(&client_sounds, "alpha", "zz_beep"));
    length = host_play_sound(host, &a, "beta:alarm", NULL, 1.0f, 1.0f, 10, out);
    check("game: the same file name in another mod", length > 0 && wire_sound_read(out, length, &sound) &&
                                                         sound.sound == asset_registry_find(&client_sounds, "beta", "alarm") &&
                                                         sound.sound == ASSET_SOUND_FIRST + 2);
    check("game: a base slot has no number", host_play_sound(host, &a, "alpha:44magnum", NULL, 1.0f, 1.0f, 10, out) == 0);
    check("game: an unknown key", host_play_sound(host, &a, "gamma:alarm", NULL, 1.0f, 1.0f, 10, out) == 0);
    check("game: a key with no mod", host_play_sound(host, &a, "alarm", NULL, 1.0f, 1.0f, 10, out) == 0);
    check("game: gain out of the limits", host_play_sound(host, &a, "alpha:alarm", NULL, 2.0f, 1.0f, 10, out) == 0);
    check("game: a texture key is not a sound", host_play_sound(host, &a, "alpha:flag", NULL, 1.0f, 1.0f, 10, out) == 0);

    memset(&widget, 0, sizeof widget);
    widget.kind = WIRE_WIDGET_ICON;
    widget.slot = 1;
    widget.tenths = 30;
    widget.icon = "alpha:flag";
    widget.text = "Flag";
    length = host_show_widget(host, &a, &widget, 10, out);
    check("game: an icon", length == WIRE_WIDGET_SIZE + TEXT_ITEM("Flag") + TOKEN_ITEM && wire_widget_read(out, length, &shown) &&
                               shown.value == asset_registry_find(&client_textures, "alpha", "flag") &&
                               shown.value == ASSET_TEXTURE_FIRST && strcmp(shown.text, "Flag") == 0);
    widget.icon = "alpha:alarm";
    check("game: an icon needs a picture", host_show_widget(host, &a, &widget, 10, out) == 0);
    widget.kind = WIRE_WIDGET_BAR;
    widget.bar = 750;
    widget.text = "Health";
    length = host_show_widget(host, &a, &widget, 10, out);
    check("game: a bar", length == WIRE_WIDGET_SIZE + TEXT_ITEM("Health") + TOKEN_ITEM && wire_widget_read(out, length, &shown) && shown.value == 750);
    widget.kind = WIRE_WIDGET_MESSAGE;
    widget.text = "A text that is longer than the ninety five bytes of a widget, so the host does not make a packet!";
    check("game: a text too long", host_show_widget(host, &a, &widget, 10, out) == 0);
    widget.text = "Line\nbreak";
    check("game: a text with a control character", host_show_widget(host, &a, &widget, 10, out) == 0);
    widget.text = "Welcome";
    widget.bar = 0;
    check("game: a message", host_show_widget(host, &a, &widget, 10, out) == WIRE_WIDGET_SIZE + TEXT_ITEM("Welcome") + TOKEN_ITEM);

    /* The budget of one second: the calls above made 3 sounds and 3 widgets at the time 10. */
    length = 1;
    for (m = 3; m < WIRE_SOUNDS_PER_SECOND; m++)
        length = length && host_play_sound(host, &a, "alpha:alarm", NULL, 1.0f, 1.0f, 20, out) == WIRE_SOUND_SIZE + TOKEN_ITEM;
    check("game: the sounds of the budget", length != 0);
    check("game: a sound above the budget", host_play_sound(host, &a, "alpha:alarm", NULL, 1.0f, 1.0f, 20, out) == 0);
    length = 1;
    for (m = 3; m < WIRE_WIDGETS_PER_SECOND; m++)
        length = length && host_show_widget(host, &a, &widget, 20, out) > 0;
    check("game: the widgets of the budget", length != 0);
    check("game: a widget above the budget", host_show_widget(host, &a, &widget, 20, out) == 0);
    check("game: a new second has a new budget",
          host_play_sound(host, &a, "alpha:alarm", NULL, 1.0f, 1.0f, 10 + WIRE_BUDGET_MS, out) > 0 &&
              host_show_widget(host, &a, &widget, 10 + WIRE_BUDGET_MS, out) > 0);

    /* The scene packets (S2b). The budget second of the sounds and the widgets does not count for them. */
    {
        HostEffect effect;
        HostAppearance look;
        HostCamera camera;
        HostWorld tint;
        HostWorld sky;
        HostMarker marker;
        WireEffect effect_read;
        WireAppearance look_read;
        WireWorld tint_read;
        const uint64_t at = 5000;

        memset(&effect, 0, sizeof effect);
        effect.effect = "overrosa:dust";
        effect.count = 4;
        effect.scale = 1.0f;
        length = host_show_effect(host, &a, &effect, at, out);
        check("scene: an effect", length == WIRE_EFFECT_SIZE + 3 + 6 + TOKEN_ITEM && wire_effect_read(out, length, &effect_read) && effect_read.count == 4);
        effect.texture = "alpha:flag";
        length = host_show_effect(host, &a, &effect, at, out);
        check("scene: an effect with a texture key", length == WIRE_EFFECT_SIZE + 3 + 6 + 4 + TOKEN_ITEM && wire_effect_read(out, length, &effect_read) &&
                                                         effect_read.texture == asset_registry_find(&client_textures, "alpha", "flag"));
        effect.texture = "alpha:alarm";
        check("scene: an effect with a sound key", host_show_effect(host, &a, &effect, at, out) == 0);
        effect.texture = NULL;
        effect.effect = "alpha:nothing";
        check("scene: an effect that no record has", host_show_effect(host, &a, &effect, at, out) == 0);
        effect.effect = "overrosa:dust";
        effect.count = 256;
        check("scene: an effect with a count over a byte", host_show_effect(host, &a, &effect, at, out) == 0);

        memset(&look, 0, sizeof look);
        look.entity = WIRE_LOOK_ITEM;
        look.index = 3;
        look.texture = "alpha:flag";
        length = host_set_appearance(host, &a, &look, at, out);
        check("scene: a look by a texture key", length > 0 && wire_appearance_read(out, length, &look_read) &&
                                                     look_read.texture == asset_registry_find(&client_textures, "alpha", "flag") &&
                                                     look_read.model == 0);
        look.texture = "alpha:alarm";
        check("scene: a look by a sound key", host_set_appearance(host, &a, &look, at, out) == 0);
        look.texture = "gamma:flag";
        check("scene: a look by a key of no mod", host_set_appearance(host, &a, &look, at, out) == 0);
        look.texture = NULL;
        length = host_set_appearance(host, &a, &look, at, out);
        check("scene: a look taken away", length == WIRE_APPEARANCE_SIZE + TOKEN_ITEM && wire_appearance_read(out, length, &look_read) &&
                                              look_read.model == 0 && look_read.texture == 0);

        memset(&camera, 0, sizeof camera);
        camera.kind = WIRE_CAMERA_FADE;
        camera.strength = 1.0f;
        camera.tenths = 10;
        camera.color[1] = 255;
        check("scene: a fade", host_set_camera(host, &a, &camera, at, out) == WIRE_CAMERA_SIZE + TOKEN_ITEM);
        camera.color[1] = 256;
        check("scene: a color over a byte", host_set_camera(host, &a, &camera, at, out) == 0);
        camera.color[1] = -1;
        check("scene: a color under zero", host_set_camera(host, &a, &camera, at, out) == 0);

        memset(&tint, 0, sizeof tint);
        tint.part = WIRE_WORLD_TINT;
        tint.color[2] = 255;
        tint.color[3] = 80;
        tint.tenths = 100;
        length = host_set_world(host, &a, &tint, at, out);
        check("scene: a tint", length > 0 && wire_world_read(out, length, &tint_read) && tint_read.color[3] == 80);
        tint.color[3] = 255;
        check("scene: a tint that hides the screen", host_set_world(host, &a, &tint, at, out) == 0);

        memset(&sky, 0, sizeof sky);
        sky.part = WIRE_WORLD_HOUR;
        sky.value = 6.0f;
        sky.tenths = 600;
        length = host_set_world(host, &a, &sky, at, out);
        check("scene: an hour", length > 0 && wire_world_read(out, length, &tint_read) && tint_read.number == 600);
        sky.tenths = 0;
        check("scene: an hour with no end", host_set_world(host, &a, &sky, at, out) > 0);
        sky.clear = 1;
        length = host_set_world(host, &a, &sky, at, out);
        check("scene: an hour taken away", length == WIRE_WORLD_SIZE + TOKEN_ITEM && wire_world_read(out, length, &tint_read) && !tint_read.has_value);

        memset(&marker, 0, sizeof marker);
        marker.kind = WIRE_MARKER_PLACE;
        marker.tenths = 100;
        marker.text = "A text that is too long for a marker";
        check("scene: a marker text too long", host_set_marker(host, &a, &marker, at, out) == 0);
        marker.text = "Goal";
        check("scene: a marker", host_set_marker(host, &a, &marker, at, out) == WIRE_MARKER_SIZE + TEXT_ITEM("Goal") + TOKEN_ITEM);
        {
            HostStyle style = {1, 24, WIRE_STYLE_SHADOW, 200, 0};
            HostTag tag = {WIRE_TAG_ITEM, 2, 40, 50, {0.0f, 0.0f, 0.0f}, {255, 255, 255}, &style, 0, 0, 0, 0, 0, "Sword"};
            HostText text = {WIRE_TEXT_TOAST, 30, {255, 255, 255}, NULL, "A toast"};
            WireText text_read = {0};
            WireTag tag_read = {0};

            length = host_set_tag(host, &a, &tag, at, out);
            check("scene: a tag", length == WIRE_TAG_SIZE + TEXT_ITEM("Sword") + TOKEN_ITEM && wire_tag_read(out, length, &tag_read) && tag_read.index == 40 &&
                                      strcmp(tag_read.text, "Sword") == 0);
            check("scene: a tag keeps its style", tag_read.style.font == 1 && tag_read.style.size == 24 && tag_read.style.alpha == 200);
            tag.style = NULL;
            length = host_set_tag(host, &a, &tag, at, out);
            check("scene: a tag with no style gets the plain one", wire_tag_read(out, length, &tag_read) && tag_read.style.size == 16 &&
                                                                       tag_read.style.alpha == 255);
            tag.slot = WIRE_TAG_SLOTS;
            check("scene: a tag slot over the limit", host_set_tag(host, &a, &tag, at, out) == 0);
            tag.slot = 4095;
            check("scene: the last tag slot", host_set_tag(host, &a, &tag, at, out) > 0);
            check("scene: hide tags", host_show_tags(host, &a, 4000, 96, 1, at, out) == WIRE_TAG_SHOW_SIZE + TOKEN_ITEM);
            check("scene: hide tags past the last slot", host_show_tags(host, &a, 4000, 97, 1, at, out) == 0);
            length = host_set_text(host, &a, &text, at, out);
            check("scene: a text message", length == WIRE_TEXT_SIZE + TEXT_ITEM("A toast") + TOKEN_ITEM && wire_text_read(out, length, &text_read) &&
                                               text_read.kind == WIRE_TEXT_TOAST && text_read.style.size == 16);
            text.text = "";
            check("scene: a text message with no text", host_set_text(host, &a, &text, at, out) == 0);
            text.text = "A toast";
            text.color[2] = 256;
            check("scene: a text color over a byte", host_set_text(host, &a, &text, at, out) == 0);
            tag.color[0] = 300;
            check("scene: a tag color over a byte", host_set_tag(host, &a, &tag, at, out) == 0);
            tag.color[0] = 255;
            tag.text = "A text that is longer than the sixty three bytes that a tag can have";
            check("scene: a tag text too long", host_set_tag(host, &a, &tag, at, out) == 0);
        }

        /* The scene bucket holds WIRE_SCENE_BURST packets: 8 calls above made 8 (look x2, fade, tint, hour x3, marker). Tags and texts have budgets of their own. */
        length = 1;
        for (m = 8; m < WIRE_SCENE_BURST; m++)
            length = length && host_set_marker(host, &a, &marker, at, out) > 0;
        check("scene: the packets of the budget", length != 0);
        check("scene: a packet above the budget", host_set_marker(host, &a, &marker, at, out) == 0);
        check("scene: a second gives back the rate of the bucket", host_set_marker(host, &a, &marker, at + WIRE_BUDGET_MS, out) > 0);
        length = 1;
        for (m = 1; m < WIRE_SCENE_PER_SECOND; m++)
            length = length && host_set_marker(host, &a, &marker, at + WIRE_BUDGET_MS, out) > 0;
        check("scene: a second gives exactly the rate", length != 0 && host_set_marker(host, &a, &marker, at + WIRE_BUDGET_MS, out) == 0);
        {
            HostStatus status = {1, 4, 300};
            WireStatus status_read;

            length = host_set_status(host, &a, &status, at + 3 * WIRE_BUDGET_MS, out);
            check("scene: a status", length == WIRE_STATUS_SIZE + TOKEN_ITEM && wire_status_read(out, length, &status_read) && status_read.status == 4 &&
                                         status_read.seconds == 300);
            status.slot = WIRE_STATUS_SLOTS;
            check("scene: a status over the slots", host_set_status(host, &a, &status, at + 3 * WIRE_BUDGET_MS, out) == 0);
        }
        {
            const WireShopRow row = {3, 0, 0, 60};
            HostShop shop = {2, 1, 1, &row};
            WireShop shop_read;

            length = host_set_shop(host, &a, &shop, at + 3 * WIRE_BUDGET_MS, out);
            check("scene: a shop", length > 0 && wire_shop_read(out, length, &shop_read) && shop_read.shop == 2 && shop_read.part == 1 &&
                                       shop_read.count == 1 && shop_read.rows[0].place == 3 && shop_read.rows[0].stock == 0);
            shop.part = WIRE_SHOP_PARTS;
            check("scene: a shop over the parts", host_set_shop(host, &a, &shop, at + 3 * WIRE_BUDGET_MS, out) == 0);
            shop.part = 0;
            shop.rows = NULL;
            check("scene: a shop with no rows to read", host_set_shop(host, &a, &shop, at + 3 * WIRE_BUDGET_MS, out) == 0);
        }
        {
            HostMission mission = {3, 5, 0, 0, 0, 0, 250};
            WireMission mission_read;
            HostTeam team = {9, WIRE_TEAM_PRICE, 1, {0.0f, 0.0f}, 120};
            WireTeam team_read;
            HostEntityState state = {WIRE_LOOK_ITEM, 20, 3, 0};
            WireEntityState state_read;
            WireItems state_items;

            host_set_game_point(host, 4, 77);
            length = host_set_entity_state(host, &a, &state, at + 3 * WIRE_BUDGET_MS, out);
            check("scene: an entity state", length > 0 && wire_entity_state_read(out, length, &state_read) && state_read.index == 20 && state_read.own == 3);
            check("scene: an entity state has the point of the game", wire_packet_items(out, length, &state_items) && state_items.has_point && state_items.point.event == 77);
            state.game = 8;
            check("scene: an entity state with an unknown flag", host_set_entity_state(host, &a, &state, at + 3 * WIRE_BUDGET_MS, out) == 0);
            state.game = 0;
            state.index = -1;
            check("scene: an entity state with no entity", host_set_entity_state(host, &a, &state, at + 3 * WIRE_BUDGET_MS, out) == 0);

            length = host_set_mission(host, &a, &mission, at + 3 * WIRE_BUDGET_MS, out);
            check("scene: a mission", length > 0 && wire_mission_read(out, length, &mission_read) && mission_read.mission == 5 && mission_read.reward == 250);
            mission.slot = WIRE_MISSION_SLOTS;
            check("scene: a mission over the slots", host_set_mission(host, &a, &mission, at + 3 * WIRE_BUDGET_MS, out) == 0);
            length = host_set_team(host, &a, &team, at + 3 * WIRE_BUDGET_MS, out);
            check("scene: a team", length > 0 && wire_team_read(out, length, &team_read) && team_read.team == 9 && team_read.price == 120);
            team.part = WIRE_TEAM_PARTS;
            check("scene: a team over the parts", host_set_team(host, &a, &team, at + 3 * WIRE_BUDGET_MS, out) == 0);
            team.part = WIRE_TEAM_PRICE;
            team.team = WIRE_TEAMS;
            check("scene: a team over the teams", host_set_team(host, &a, &team, at + 3 * WIRE_BUDGET_MS, out) == 0);
        }
        effect.count = 1;
        length = 1;
        for (m = 0; m < WIRE_EFFECTS_PER_SECOND; m++)
            length = length && host_show_effect(host, &a, &effect, at + WIRE_BUDGET_MS, out) > 0;
        check("scene: the effects of the budget", length != 0);
        check("scene: an effect above the budget", host_show_effect(host, &a, &effect, at + WIRE_BUDGET_MS, out) == 0);
    }

    /* A client that does not set the flag, for example an older OverRosa, gets nothing. */
    offer_free(&offer);
    check("game: offer for a client with no flag", join_with_offer(host, &b, WIRE_ANSWER_CAN_LOAD_MAPS, &offer));
    check("game: no sound for a client with no flag", host_play_sound(host, &b, "alpha:alarm", NULL, 1.0f, 1.0f, 10, out) == 0);
    check("game: no widget for a client with no flag", host_show_widget(host, &b, &widget, 10, out) == 0);
    {
        HostEffect effect = {"overrosa:smoke", 0, 0, {0}, {0}, 0, 0.0f, NULL};
        HostWorld tint = {WIRE_WORLD_TINT, 1, 0, 0.0f, {0, 0, 0, 0}};

        check("game: no effect for a client with no flag", host_show_effect(host, &b, &effect, 10, out) == 0);
        check("game: no tint for a client with no flag", host_set_world(host, &b, &tint, 10, out) == 0);
    }
    /* A vanilla client never answers. */
    for (m = 0; m <= HOST_MAX_RINGS; m++)
        join_from(host, &c, (uint64_t)m * 100, &reply);
    check("game: a vanilla client", host_state(host, &c) == HOST_STATE_PASSED &&
                                        host_play_sound(host, &c, "alpha:alarm", NULL, 1.0f, 1.0f, 600, out) == 0);
    check("game: a widget packet for the test", (length = host_show_widget(host, &a, &widget, 20, out)) > 0);
    check("game: a game packet from a peer never reaches the game",
          host_on_packet(host, &a, out, length, 20, &reply) == HOST_PACKET_HOST);
    /* After a reload the offer of the client is old: its numbers can be wrong. */
    host_reload(host);
    check("game: no packet after a reload", host_play_sound(host, &a, "alpha:alarm", NULL, 1.0f, 1.0f, 30, out) == 0);
    offer_free(&offer);
    host_destroy(host);
}

/* A model of version 2 with one triangle: the parts of a body on the fake disk. */
static void disk_part(const char *path)
{
    static const unsigned char model[] = {
        'C', 'S', 'M', 'o', 2, 0, 0, 0, 'V', 'E', 'R', 'T', 36, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 128, 63, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 128, 63, 0, 0, 0, 0, 'T', 'R', 'I', 'S', 12, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0};

    disk_add(path, model, sizeof model);
}

/* The server gives a human a choice of variants (S5d): the names become the mask of the packet. */
static void test_variants(void)
{
    HostAddress a = address_of(10, 0, 0, 4, 5000);
    uint8_t out[WIRE_GAME_PACKET_MAX];
    char why[BODY_CHOICE_ISSUE_SIZE] = "";
    HostAppearance look;
    WireAppearance back;
    const BodyCatalog *bodies;
    Offer offer;
    Host *host;
    size_t length;
    int i, found = 0;

    disk_clear();
    disk_text("mods/avatar/mod.ini", "id=avatar\nname=Avatar\nversion=1.0\nformat=2\nrequired=true\n");
    disk_text("mods/avatar/content/body.ini", "[ds]\ntype=body\nmodel=ds\ngroup.clothes=dress:1,jacket:2,both:1+2\n\n"
                                              "[broken]\ntype=body\nmodel=ds\ngroup.hat=none,on:3\n\n[ghost]\ntype=body\nmodel=ghost\n");
    disk_part("mods/avatar/model/ds_0.csm");
    disk_part("mods/avatar/model/ds_1.csm");
    disk_part("mods/avatar/model/ds_2.csm");
    host = start(NULL);
    for (i = 0; i < host_catalog(host)->issue_count; i++)
        found |= strstr(host_catalog(host)->issues[i], "[broken]") != NULL ? 1 : (strstr(host_catalog(host)->issues[i], "[ghost]") != NULL ? 2 : 0);
    check("variants: a body that does not fit its model is an issue", found == 3);
    bodies = host_bodies(host);
    check("variants: the bodies of the host", bodies != NULL && body_catalog_count(bodies, BODY_FOR_HUMAN) == 3 &&
                                                  body_catalog_number(bodies, BODY_FOR_HUMAN, "avatar:ds") == 1 &&
                                                  body_catalog_find(bodies, BODY_FOR_HUMAN, 1)->record.groups[0].count == 3);
    test_features = WIRE_FEATURE_APPEARANCE;
    check("variants: a client joins", join_with_offer(host, &a, WIRE_ANSWER_CAN_LOAD_MAPS | WIRE_ANSWER_GAME_PACKETS, &offer));
    test_features = 0;
    memset(&look, 0, sizeof look);
    look.entity = WIRE_LOOK_HUMAN;
    look.index = 4;
    look.body = 1;
    look.variants = "clothes=jacket";
    length = host_set_appearance(host, &a, &look, 1000, out);
    check("variants: the mask of a choice", length > 0 && wire_appearance_read(out, length, &back) && back.has_parts && back.parts == ~(uint32_t)2);
    look.variants = "clothes=dress";
    length = host_set_appearance(host, &a, &look, 1000, out);
    check("variants: the default choice needs no mask", length > 0 && wire_appearance_read(out, length, &back) && !back.has_parts);
    look.variants = "clothes=coat";
    check("variants: a name that is not there sends nothing", host_set_appearance(host, &a, &look, 1000, out) == 0);
    check("variants: the reason", !host_check_variants(host, BODY_FOR_HUMAN, 1, "clothes=coat", why, sizeof why) && strstr(why, "coat") != NULL &&
                                      host_check_variants(host, BODY_FOR_HUMAN, 1, "clothes=both", why, sizeof why));
    look.variants = "clothes=jacket";
    look.body = 0;
    check("variants: no default body has no variants", host_set_appearance(host, &a, &look, 1000, out) == 0 &&
                                                           !host_check_variants(host, BODY_FOR_HUMAN, 0, "clothes=both", NULL, 0));
    look.variants = NULL;
    look.body = WIRE_APPEARANCE_BODY_GAME;
    length = host_set_appearance(host, &a, &look, 1000, out);
    check("variants: the body of the game", length > 0 && wire_appearance_read(out, length, &back) && back.body == WIRE_APPEARANCE_BODY_GAME);
    disk_clear();
    host_reload(host);
    check("variants: a reload drops the bodies", body_catalog_count(host_bodies(host), BODY_FOR_HUMAN) == 0);
    offer_free(&offer);
    host_destroy(host);
}

int main(void)
{
    test_wire();
    test_flow();
    test_tables();
    test_flood();
    test_many_players();
    test_limit_config();
    test_flood_finished();
    test_head();
    test_policy_calls();
    test_http_offer();
    test_api_gate();
    test_client_fit();
    test_variants();
    test_records();
    test_decisions_in_offer();
    test_http_assets();
    test_batch_assets();
    test_two_steps();
    test_info();
    test_plugins();
    test_server_info();
    test_request();
    test_wire_game();
    test_scene_wire();
    test_game_packets();
    test_utf8();
    test_state_ack();
    test_peer_api();
    disk_clear();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
