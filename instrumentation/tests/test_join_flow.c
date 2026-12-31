/* Tests of the join flow of the client (src/client/overrosa/join_flow.c): the answer to the ring, the offer, the
 * download and the start of the session layer. The server is a fake: a function that answers each HTTP
 * request, with modes for a lost answer, a bad offer, a bad file and a refusal. The UDP packets go to a
 * list. The cache is a fake disk. It needs no socket, no game file and no window. Exit code 0 means
 * that every check passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>

#include "fake_cache_fs.h"
#include "../../src/client/overrosa/asset_cache.h"
#include "../../src/common/asset_core.h"
#include "../../src/client/overrosa/join_flow.h"
#include "../../src/client/overrosa/join_task.h"
#include "../../src/common/sha256.h"
#include "../../src/host/host_request.h"

static int checks, failures;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", name);
    }
}

/* ---- the files and the offers of the fake server ---- */

static unsigned char tex[200], snd[300], model[400], city[100];
static char h_tex[65], h_snd[65], h_model[65], h_city[65];
static char offer_ok[2048], offer_urls[3072], offer_records[2300];
static const char records_text[] = "format=1\n[map:rock]\ntype=item\nnumber=27\nmass=1\nsize=1,1,1\n";
static char h_records[65];
static const char offer_none[] = "{\"api\":1,\"status\":\"none\",\"mods\":[]}";
static const char offer_incompatible[] =
    "{\"api\":1,\"status\":\"incompatible\",\"reason\":\"Needs a client that loads maps.\",\"mods\":[]}";

static void make_data(void)
{
    size_t i;

    for (i = 0; i < sizeof tex; i++) tex[i] = (unsigned char)(i + 1);
    for (i = 0; i < sizeof snd; i++) snd[i] = (unsigned char)(i * 3);
    for (i = 0; i < sizeof model; i++) model[i] = (unsigned char)(i * 7 + 2);
    for (i = 0; i < sizeof city; i++) city[i] = (unsigned char)(255 - i);
    sha256_buffer(tex, sizeof tex, h_tex);
    sha256_buffer(snd, sizeof snd, h_snd);
    sha256_buffer(model, sizeof model, h_model);
    sha256_buffer(city, sizeof city, h_city);
    snprintf(offer_ok, sizeof offer_ok,
             "{\"api\":1,\"status\":\"ok\",\"mods\":["
             "{\"id\":\"look\",\"name\":\"Look\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":["
             "{\"path\":\"texture/desert01.png\",\"sha256\":\"%s\",\"size\":%u},"
             "{\"path\":\"sound/shot.wav\",\"sha256\":\"%s\",\"size\":%u}]},"
             "{\"id\":\"gun\",\"name\":\"Gun\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":["
             "{\"path\":\"model/item_ak47.csm\",\"sha256\":\"%s\",\"size\":%u},"
             "{\"path\":\"texture/desert01.png\",\"sha256\":\"%s\",\"size\":%u}]},"
             "{\"id\":\"map\",\"name\":\"Map\",\"version\":\"1\",\"required\":true,\"sim\":true,\"files\":["
             "{\"path\":\"data/city.sbc\",\"sha256\":\"%s\",\"size\":%u}]}]}",
             h_tex, (unsigned)sizeof tex, h_snd, (unsigned)sizeof snd, h_model, (unsigned)sizeof model, h_tex,
             (unsigned)sizeof tex, h_city, (unsigned)sizeof city);
    /* The same offer with a records file. */
    sha256_buffer(records_text, sizeof records_text - 1, h_records);
    snprintf(offer_records, sizeof offer_records, "{\"api\":4,\"records\":{\"sha256\":\"%s\",\"size\":%u},%s", h_records, (unsigned)sizeof records_text - 1,
             offer_ok + strlen("{\"api\":1,"));
    /* The same offer with addresses: the texture is on a trusted host, the sound has an address on a host that is
     * not trusted and then one with a changed file, the model has an address that answers 404. */
    snprintf(offer_urls, sizeof offer_urls,
             "{\"api\":1,\"status\":\"ok\",\"mods\":["
             "{\"id\":\"look\",\"name\":\"Look\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":["
             "{\"path\":\"texture/desert01.png\",\"sha256\":\"%s\",\"size\":%u,\"urls\":[\"https://github.com/a/tex.png\"]},"
             "{\"path\":\"sound/shot.wav\",\"sha256\":\"%s\",\"size\":%u,\"urls\":[\"https://untrusted.example/snd.wav\","
             "\"https://github.com/a/snd.wav\"]}]},"
             "{\"id\":\"gun\",\"name\":\"Gun\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":["
             "{\"path\":\"model/item_ak47.csm\",\"sha256\":\"%s\",\"size\":%u,\"urls\":[\"https://github.com/a/model.csm\"]},"
             "{\"path\":\"texture/desert01.png\",\"sha256\":\"%s\",\"size\":%u}]},"
             "{\"id\":\"map\",\"name\":\"Map\",\"version\":\"1\",\"required\":true,\"sim\":true,\"files\":["
             "{\"path\":\"data/city.sbc\",\"sha256\":\"%s\",\"size\":%u}]}]}",
             h_tex, (unsigned)sizeof tex, h_snd, (unsigned)sizeof snd, h_model, (unsigned)sizeof model, h_tex,
             (unsigned)sizeof tex, h_city, (unsigned)sizeof city);
}

/* ---- the fake server ---- */

enum { OFFER_GOOD, OFFER_NONE, OFFER_INCOMPATIBLE, OFFER_BROKEN, OFFER_ERROR_500, OFFER_URLS, OFFER_RECORDS };

static struct {
    int offer_mode;
    int offer_403_first; /* answer 403 to this many offer requests, then the offer */
    int offer_requests;
    int asset_requests;
    int asset_404;
    const char *bad_file_hash; /* serve one changed byte for this hash */
    int wrong_session;
    int blackhole; /* the host takes the request and never answers */
    int busy_first; /* answer 503 to this many requests (the offer or a file), then serve */
    int busy_seen;
    char expect_session[17];
    char last_request_body[2048];
} server;

static void server_reset(void)
{
    memset(&server, 0, sizeof server);
}

typedef struct Reply {
    int status;
    const void *body;
    size_t length;
} Reply;

static unsigned char changed_copy[1000];

static Reply respond(const char *method, const char *path, const char *session, const char *body)
{
    Reply reply = {404, "no", 2};

    if (session == NULL || strcmp(session, server.expect_session) != 0) {
        server.wrong_session++;
        reply.status = 403;
        return reply;
    }
    if (server.busy_first > 0) {
        server.busy_first--;
        server.busy_seen++;
        reply.status = 503;
        return reply;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/overrosa/v1/offer") == 0) {
        server.offer_requests++;
        snprintf(server.last_request_body, sizeof server.last_request_body, "%s", body);
        if (server.offer_requests <= server.offer_403_first) {
            reply.status = 403;
            return reply;
        }
        reply.status = 200;
        switch (server.offer_mode) {
        case OFFER_NONE: reply.body = offer_none; reply.length = strlen(offer_none); break;
        case OFFER_INCOMPATIBLE: reply.body = offer_incompatible; reply.length = strlen(offer_incompatible); break;
        case OFFER_BROKEN: reply.body = "{\"api\":1,"; reply.length = 9; break;
        case OFFER_ERROR_500: reply.status = 500; break;
        case OFFER_RECORDS: reply.body = offer_records; reply.length = strlen(offer_records); break;
        case OFFER_URLS: reply.body = offer_urls; reply.length = strlen(offer_urls); break;
        default: reply.body = offer_ok; reply.length = strlen(offer_ok); break;
        }
        return reply;
    }
    if (strcmp(method, "GET") == 0 && strncmp(path, "/overrosa/v1/asset/", 19) == 0) {
        const char *hash = path + 19;
        const unsigned char *data = NULL;
        size_t length = 0;

        server.asset_requests++;
        if (server.asset_404)
            return reply;
        if (strcmp(hash, h_tex) == 0) { data = tex; length = sizeof tex; }
        else if (strcmp(hash, h_snd) == 0) { data = snd; length = sizeof snd; }
        else if (strcmp(hash, h_model) == 0) { data = model; length = sizeof model; }
        else if (strcmp(hash, h_city) == 0) { data = city; length = sizeof city; }
        else if (strcmp(hash, h_records) == 0) { data = (const unsigned char *)records_text; length = sizeof records_text - 1; }
        if (data == NULL)
            return reply;
        if (server.bad_file_hash != NULL && strcmp(server.bad_file_hash, hash) == 0) {
            memcpy(changed_copy, data, length);
            changed_copy[length / 2] ^= 0x55;
            data = changed_copy;
        }
        reply.status = 200;
        reply.body = data;
        reply.length = length;
    }
    return reply;
}

/* ---- the fake connections ---- */

typedef struct Conn {
    char request[4096];
    size_t request_length;
    unsigned char response[1500];
    size_t response_length, response_pos;
    int responded;
} Conn;

static Conn conns[256];
static int conn_count;
static uint64_t now_ms;
static int sleeps;

static void *io_open(void *context, const char *host, unsigned port, unsigned timeout_ms)
{
    (void)context;
    (void)host;
    (void)port;
    (void)timeout_ms;
    if (conn_count >= 256)
        return NULL;
    memset(&conns[conn_count], 0, sizeof conns[0]);
    return &conns[conn_count++];
}

/* A response with the head and the body. A body above the buffer is cut at a Content-Length that says the
 * truth, so the response buffer is made on demand. */
static unsigned char *response_big;

static void make_response(Conn *conn, Reply reply)
{
    char head[200];
    int n = snprintf(head, sizeof head, "HTTP/1.1 %d X\r\nContent-Length: %u\r\nConnection: close\r\n\r\n", reply.status,
                     (unsigned)reply.length);

    free(response_big);
    response_big = malloc((size_t)n + reply.length + 1);
    memcpy(response_big, head, (size_t)n);
    if (reply.length > 0)
        memcpy(response_big + n, reply.body, reply.length);
    conn->response_length = (size_t)n + reply.length;
    conn->response_pos = 0;
    conn->responded = 1;
}

static int io_send(void *connection, const void *data, size_t length)
{
    Conn *conn = connection;
    char *blank;

    if (conn->request_length + length >= sizeof conn->request)
        return -1;
    memcpy(conn->request + conn->request_length, data, length);
    conn->request_length += length;
    conn->request[conn->request_length] = 0;
    blank = strstr(conn->request, "\r\n\r\n");
    if (blank != NULL && !conn->responded) {
        const char *cl = strstr(conn->request, "Content-Length: ");
        size_t body_length = cl != NULL ? (size_t)atoi(cl + 16) : 0;

        if (conn->request_length >= (size_t)(blank + 4 - conn->request) + body_length) {
            char method[8] = "", path[200] = "", session[40] = "";
            const char *s = strstr(conn->request, "X-OverRosa-Session: ");

            sscanf(conn->request, "%7s %199s", method, path);
            if (s != NULL)
                sscanf(s + 20, "%39s", session);
            if (!server.blackhole)
                make_response(conn, respond(method, path, s != NULL ? session : NULL, blank + 4));
        }
    }
    return (int)length;
}

static int io_recv(void *connection, void *data, size_t length, unsigned timeout_ms)
{
    Conn *conn = connection;
    size_t n;

    (void)timeout_ms;
    if (!conn->responded)
        return -1;
    if (conn->response_pos >= conn->response_length)
        return 0;
    n = conn->response_length - conn->response_pos;
    if (n > length)
        n = length;
    memcpy(data, response_big + conn->response_pos, n);
    conn->response_pos += n;
    return (int)n;
}

static void io_close(void *connection)
{
    (void)connection;
}

static uint64_t io_now(void *context)
{
    (void)context;
    return now_ms;
}

static const FetchIo fetch_io = {NULL, io_open, io_send, io_recv, io_close, io_now};

/* ---- the UDP hooks ---- */

static uint8_t sent[32][64];
static size_t sent_length[32];
static int sent_count;

static void hook_send(void *context, const void *data, size_t length)
{
    (void)context;
    if (sent_count < 32 && length <= 64) {
        memcpy(sent[sent_count], data, length);
        sent_length[sent_count] = length;
        sent_count++;
    }
}

static void hook_sleep(void *context, unsigned ms)
{
    (void)context;
    sleeps++;
    now_ms += ms;
}

/* ---- the core of the assets, on the same fake disk ---- */

static int core_exists(void *context, const char *path)
{
    (void)context;
    return find(path) != NULL;
}

static int core_read_text(void *context, const char *path, char *text, int size)
{
    (void)context;
    (void)path;
    (void)text;
    (void)size;
    return -1;
}

static void core_list(void *context, const char *folder, void (*visit)(void *, const char *), void *user)
{
    (void)context;
    (void)folder;
    (void)visit;
    (void)user;
}

/* ---- helpers ---- */

static JoinFlow flow;

/* ---- the fake web (the addresses of the offer) ---- */

static int url_calls;
static char url_hosts[8][64];
static uint64_t url_clock;
static unsigned char url_changed[400];

static FetchError web_get(void *context, const char *host, const char *path, size_t max_body, int64_t expected_size, unsigned total_ms,
                          int (*progress)(void *, size_t, size_t), void *progress_user, UrlReply *reply)
{
    const unsigned char *data = NULL;
    size_t length = 0;

    (void)context;
    (void)max_body;
    (void)expected_size;
    (void)total_ms;
    (void)progress;
    (void)progress_user;
    if (url_calls < 8)
        snprintf(url_hosts[url_calls], sizeof url_hosts[0], "%s%s", host, path);
    url_calls++;
    reply->status = 404;
    if (strcmp(host, "github.com") == 0 && strcmp(path, "/a/tex.png") == 0) {
        data = tex;
        length = sizeof tex;
    } else if (strcmp(host, "github.com") == 0 && strcmp(path, "/a/snd.wav") == 0) {
        memcpy(url_changed, snd, sizeof snd);
        url_changed[10] ^= 0x33;
        data = url_changed;
        length = sizeof snd;
    }
    if (data != NULL) {
        reply->status = 200;
        reply->body = malloc(length + 1);
        memcpy(reply->body, data, length);
        reply->body[length] = 0;
        reply->length = length;
    }
    return FETCH_OK;
}

static uint64_t web_now(void *context)
{
    (void)context;
    return url_clock += 10;
}

static const UrlIo url_io = {NULL, web_get, web_now};
static int use_urls;

static JoinHooks hooks(void)
{
    JoinHooks h;

    memset(&h, 0, sizeof h);
    h.send_udp = hook_send;
    h.sleep_ms = hook_sleep;
    h.fetch_io = &fetch_io;
    h.client_name = "overrosa 0.1.0";
    h.client_version[0] = 0;
    h.client_version[1] = 1;
    h.client_version[2] = 0;
    h.can_load_maps = 1;
    h.limits = offer_default_limits();
    h.url_io = use_urls ? &url_io : NULL;
    return h;
}

static void reset_all(void)
{
    AssetFs core;
    int i;

    if (flow.state != JOIN_OFF || flow.have_offer)
        join_flow_end(&flow);
    server_reset();
    disk_reset();
    cache_init(&fake_fs, ASSET_CACHE_ROOT, CACHE_DEFAULT_LIMIT);
    core.context = NULL;
    core.exists = core_exists;
    core.read_text = core_read_text;
    core.list = core_list;
    asset_core_init(&core);
    conn_count = 0;
    sent_count = 0;
    sleeps = 0;
    now_ms = 1000;
    for (i = 0; i < 256; i++)
        memset(&conns[i], 0, sizeof conns[i]);
}

/* The version of the protocol that the fake host puts in its rings. */
static int ring_api = 1;

static void make_ring(uint8_t out[WIRE_RING_SIZE], uint32_t number, int port, int flags)
{
    WireRing ring;
    int i;

    memset(&ring, 0, sizeof ring);
    ring.wire_api = (uint8_t)ring_api;
    ring.flags = (uint8_t)flags;
    ring.number = number;
    for (i = 0; i < WIRE_SESSION_SIZE; i++)
        ring.session[i] = (uint8_t)(number + i * 17);
    ring.http_port = (uint16_t)port;
    wire_ring_write(out, WIRE_RING_SIZE, &ring);
}

/* Start a flow and give it a ring. Set the session that the fake server expects. */
static void start_with_ring(void)
{
    uint8_t ring[WIRE_RING_SIZE];
    JoinHooks h = hooks();

    reset_all();
    join_flow_start(&flow, &h, "10.0.0.5", 1);
    make_ring(ring, 0x11223344u, 4242, 1);
    join_flow_packet(&flow, 1, ring, sizeof ring);
    snprintf(server.expect_session, sizeof server.expect_session, "%s", flow.session);
}

static int progress_calls, progress_stop_at;
static uint64_t progress_last_done, progress_last_total;

static int on_progress(void *user, uint64_t done, uint64_t total, int file)
{
    (void)user;
    (void)file;
    progress_calls++;
    progress_last_done = done;
    progress_last_total = total;
    return progress_stop_at > 0 && progress_calls >= progress_stop_at;
}

/* ---- the tests ---- */

static void test_start(void)
{
    JoinHooks h = hooks();
    JoinHooks broken = hooks();

    reset_all();
    check("start: ok", join_flow_start(&flow, &h, "10.0.0.5", 1) && flow.state == JOIN_WAITING);
    check("start: the game may join", join_flow_join_allowed(&flow));
    join_flow_end(&flow);
    broken.fetch_io = NULL;
    check("start: a missing hook", !join_flow_start(&flow, &broken, "10.0.0.5", 1));
    broken = hooks();
    broken.send_udp = NULL;
    check("start: no send function", !join_flow_start(&flow, &broken, "10.0.0.5", 1));
    check("start: a host that is too long", !join_flow_start(&flow, &h, "1234567890123456789012345678901234567890123456789012345678901234567890", 1));
    check("start: the option is off", join_flow_start(&flow, &h, "10.0.0.5", 0) && flow.state == JOIN_OFF && join_flow_join_allowed(&flow));
    {
        uint8_t ring[WIRE_RING_SIZE];

        make_ring(ring, 5, 4242, 1);
        check("off: the ring is used up and ignored", join_flow_packet(&flow, 1, ring, sizeof ring) == 1 && sent_count == 0 &&
                                                          flow.state == JOIN_OFF);
    }
    join_flow_end(&flow);
}

static void test_ring(void)
{
    uint8_t ring[WIRE_RING_SIZE], other[WIRE_RING_SIZE], game_packet[8] = {'7', 'D', 'F', 'P', 6, 0, 0, 0};
    JoinHooks h = hooks();
    WireAnswer answer;

    reset_all();
    join_flow_start(&flow, &h, "10.0.0.5", 1);
    make_ring(ring, 0xAABBCCDDu, 4242, 1);

    check("ring: a game packet is not used", join_flow_packet(&flow, 1, game_packet, sizeof game_packet) == 0 && sent_count == 0);
    check("ring: from another sender it is used up and ignored", join_flow_packet(&flow, 0, ring, sizeof ring) == 1 && sent_count == 0 &&
                                                                    flow.state == JOIN_WAITING);
    check("ring: a ring with the wrong size", join_flow_packet(&flow, 1, ring, sizeof ring - 1) == 0 || sent_count == 0);
    check("ring: no answer for a short ring", sent_count == 0 && flow.state == JOIN_WAITING);
    {
        uint8_t zero_port[WIRE_RING_SIZE];

        make_ring(zero_port, 7, 0, 1);
        check("ring: a ring with port 0 is ignored", join_flow_packet(&flow, 1, zero_port, sizeof zero_port) == 1 && sent_count == 0);
    }
    check("ring: from the server", join_flow_packet(&flow, 1, ring, sizeof ring) == 1 && flow.state == JOIN_ANSWERED && sent_count == 1);
    check("ring: the answer", sent_length[0] == WIRE_ANSWER_SIZE && wire_answer_read(sent[0], sent_length[0], &answer) &&
                                  answer.wire_api == 1 && answer.client[1] == 1 && (answer.flags & WIRE_ANSWER_CAN_LOAD_MAPS) &&
                                  answer.number == 0xAABBCCDDu);
    check("ring: the answer repeats the session", memcmp(answer.session, flow.ring.session, WIRE_SESSION_SIZE) == 0);
    check("ring: the game may not join now", !join_flow_join_allowed(&flow));
    check("ring: the HTTP port is kept", flow.ring.http_port == 4242 && strlen(flow.session) == 16);

    /* the host rings again: the answer goes again */
    join_flow_packet(&flow, 1, ring, sizeof ring);
    check("ring: the same ring again sends the answer again", sent_count == 2 && memcmp(sent[0], sent[1], WIRE_ANSWER_SIZE) == 0);
    /* another ring (another number) is ignored */
    make_ring(other, 0x01010101u, 4242, 1);
    join_flow_packet(&flow, 1, other, sizeof other);
    check("ring: another ring is ignored", sent_count == 2 && flow.ring.number == 0xAABBCCDDu);

    /* an answer packet from the network is used up and does nothing */
    join_flow_packet(&flow, 1, sent[0], sent_length[0]);
    check("ring: an answer packet does nothing", flow.state == JOIN_ANSWERED && sent_count == 2);

    /* the client with no maps */
    join_flow_end(&flow);
    reset_all();
    h.can_load_maps = 0;
    join_flow_start(&flow, &h, "10.0.0.5", 1);
    join_flow_packet(&flow, 1, ring, sizeof ring);
    wire_answer_read(sent[0], sent_length[0], &answer);
    check("ring: the maps flag follows the client", (answer.flags & WIRE_ANSWER_CAN_LOAD_MAPS) == 0);
    check("ring: no game packet flag by default", (answer.flags & WIRE_ANSWER_GAME_PACKETS) == 0);
    join_flow_end(&flow);

    /* the client that reads the game packets of slice S2 */
    reset_all();
    h.reads_game_packets = 1;
    join_flow_start(&flow, &h, "10.0.0.5", 1);
    join_flow_packet(&flow, 1, ring, sizeof ring);
    wire_answer_read(sent[0], sent_length[0], &answer);
    check("ring: the game packet flag follows the client", (answer.flags & WIRE_ANSWER_GAME_PACKETS) != 0);
    h.reads_game_packets = 0;
    join_flow_end(&flow);
}

static void test_vanilla(void)
{
    uint8_t ring[WIRE_RING_SIZE];
    JoinHooks h = hooks();

    reset_all();
    join_flow_start(&flow, &h, "10.0.0.5", 1);
    join_flow_game_reply(&flow);
    check("vanilla: a reply with no ring", flow.state == JOIN_VANILLA && join_flow_join_allowed(&flow));
    make_ring(ring, 3, 4242, 1);
    join_flow_packet(&flow, 1, ring, sizeof ring);
    check("vanilla: a ring that comes late is ignored", flow.state == JOIN_VANILLA && sent_count == 0);
    join_flow_end(&flow);

    start_with_ring();
    join_flow_game_reply(&flow);
    check("vanilla: a reply after the ring changes nothing", flow.state == JOIN_ANSWERED);
}

static void test_offer(void)
{
    HostRequest request;
    char text[1024];

    /* the good offer */
    start_with_ring();
    check("offer: the state is consent", join_flow_get_offer(&flow) == JOIN_CONSENT && flow.have_offer && flow.offer.mod_count == 3);
    check("offer: one request was made", server.offer_requests == 1 && server.wrong_session == 0);
    check("offer: the game may not join before the choice", !join_flow_join_allowed(&flow));
    check("offer: the request is what the host reads",
          host_request_parse(server.last_request_body, strlen(server.last_request_body), &request) == OFFER_ERR_NONE &&
              request.api == ASSET_API && request.maps && request.limits.file == 16u * 1024u * 1024u &&
              (request.kinds & (HOST_KIND_PNG | HOST_KIND_WAV | HOST_KIND_OGG | HOST_KIND_CSM | HOST_KIND_SBC)) ==
                  (HOST_KIND_PNG | HOST_KIND_WAV | HOST_KIND_OGG | HOST_KIND_CSM | HOST_KIND_SBC) &&
              request.features == (HOST_FEATURE_SKIN | HOST_FEATURE_CLIP | HOST_FEATURE_SPRING));
    check("offer: asking again does nothing", join_flow_get_offer(&flow) == JOIN_CONSENT && server.offer_requests == 1);
    join_flow_end(&flow);

    /* the text of the request alone */
    {
        JoinHooks h = hooks();

        reset_all();
        join_flow_start(&flow, &h, "10.0.0.5", 1);
        check("request text: made", join_flow_request_text(&flow, text, sizeof text) > 0);
        check("request text: a buffer that is too short", join_flow_request_text(&flow, text, 20) == 0);
        join_flow_end(&flow);
    }

    /* no files for this client */
    start_with_ring();
    server.offer_mode = OFFER_NONE;
    check("offer: none", join_flow_get_offer(&flow) == JOIN_NONE && join_flow_join_allowed(&flow));
    join_flow_end(&flow);

    /* incompatible */
    start_with_ring();
    server.offer_mode = OFFER_INCOMPATIBLE;
    check("offer: incompatible", join_flow_get_offer(&flow) == JOIN_INCOMPATIBLE && strcmp(flow.error, "Needs a client that loads maps.") == 0);
    check("offer: incompatible: the game may not join", !join_flow_join_allowed(&flow));
    join_flow_end(&flow);

    /* broken JSON */
    start_with_ring();
    server.offer_mode = OFFER_BROKEN;
    check("offer: a broken offer fails", join_flow_get_offer(&flow) == JOIN_FAILED && strstr(flow.error, "not valid") != NULL &&
                                              !join_flow_join_allowed(&flow));
    join_flow_end(&flow);

    /* an error status */
    start_with_ring();
    server.offer_mode = OFFER_ERROR_500;
    check("offer: a 500 fails with a text", join_flow_get_offer(&flow) == JOIN_FAILED && strstr(flow.error, "Cannot get the list") != NULL);
    join_flow_end(&flow);

    /* the answer was lost: the host says 403 twice, the client sends the answer again */
    start_with_ring();
    server.offer_403_first = 2;
    check("offer: a lost answer is sent again", join_flow_get_offer(&flow) == JOIN_CONSENT && server.offer_requests == 3);
    check("offer: two more answers went out, with a wait each", sent_count == 3 && sleeps == 2 && memcmp(sent[0], sent[2], WIRE_ANSWER_SIZE) == 0);
    join_flow_end(&flow);

    /* the host never knows the session: the client gives up after the tries */
    start_with_ring();
    server.offer_403_first = 100;
    check("offer: it gives up after the tries", join_flow_get_offer(&flow) == JOIN_FAILED && server.offer_requests == JOIN_OFFER_RETRIES);
    check("offer: the answer was sent for each try", sent_count == 1 + JOIN_OFFER_RETRIES);
    join_flow_end(&flow);

    /* a busy host (503): the client waits and asks again, and the tries do not use the tries of the lost answer */
    start_with_ring();
    server.busy_first = 8;
    sleeps = 0;
    check("offer: a busy host is asked again until it serves",
          join_flow_get_offer(&flow) == JOIN_CONSENT && server.busy_seen == 8 && server.offer_requests == 1 && sleeps == 8);
    join_flow_end(&flow);

    /* a host that stays busy: the client gives up after the busy tries */
    start_with_ring();
    server.busy_first = 1000;
    check("offer: a host that stays busy ends in a failure",
          join_flow_get_offer(&flow) == JOIN_FAILED && server.busy_seen == JOIN_BUSY_RETRIES + 1);
    join_flow_end(&flow);

    /* get_offer outside the state ANSWERED does nothing */
    {
        JoinHooks h = hooks();

        reset_all();
        join_flow_start(&flow, &h, "10.0.0.5", 1);
        check("offer: before the ring it does nothing", join_flow_get_offer(&flow) == JOIN_WAITING && conn_count == 0);
        join_flow_end(&flow);
    }

    /* a name of the client with a quote breaks the JSON: refused */
    {
        JoinHooks h = hooks();
        uint8_t ring[WIRE_RING_SIZE];

        reset_all();
        h.client_name = "bad\"name";
        join_flow_start(&flow, &h, "10.0.0.5", 1);
        make_ring(ring, 9, 4242, 1);
        join_flow_packet(&flow, 1, ring, sizeof ring);
        check("offer: a client name with a quote", join_flow_get_offer(&flow) == JOIN_FAILED && conn_count == 0);
        join_flow_end(&flow);
    }
}

static void test_download(void)
{
    SessionChoice choice;
    char path[300], expect[300];

    /* everything */
    start_with_ring();
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    progress_calls = 0;
    progress_stop_at = 0;
    check("download: ready", join_flow_download(&flow, &choice, on_progress, NULL) == JOIN_READY);
    check("download: the shared texture came once (4 files)", server.asset_requests == 4);
    check("download: the progress ends at the full size", progress_calls > 0 && progress_last_done > 0 && progress_last_total == sizeof tex + sizeof snd + sizeof model + sizeof city);
    check("download: the game may join", join_flow_join_allowed(&flow));
    check("download: the session is on with 3 mods", asset_core_session_active() && asset_core_session_mod_count() == 3);
    snprintf(expect, sizeof expect, "overrosa/cache/%s", h_model);
    check("download: the game path gives the cache file", asset_core_path("model/item_ak47.csm", path, sizeof path) == 1 && strcmp(path, expect) == 0);
    check("download: the cache has every file", cache_verify(h_tex, sizeof tex) && cache_verify(h_snd, sizeof snd) &&
                                                    cache_verify(h_model, sizeof model) && cache_verify(h_city, sizeof city));
    join_flow_end(&flow);
    check("end: the session is off", !asset_core_session_active());

    /* the cache has the files: no download */
    start_with_ring();
    cache_store(h_tex, tex, sizeof tex);
    cache_store(h_snd, snd, sizeof snd);
    cache_store(h_model, model, sizeof model);
    cache_store(h_city, city, sizeof city);
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    check("download: with a full cache it is ready at once", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_READY && server.asset_requests == 0);
    join_flow_end(&flow);

    /* the player leaves out the optional mods */
    start_with_ring();
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    choice.take[0] = 0;
    choice.take[1] = 0;
    check("download: only the required mod", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_READY && server.asset_requests == 1 &&
                                                 asset_core_session_mod_count() == 1);
    join_flow_end(&flow);

    /* a required mod that is not chosen */
    start_with_ring();
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    choice.take[2] = 0;
    check("download: a required mod must be chosen", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_CONSENT && server.asset_requests == 0 &&
                                                        flow.error[0] != 0);
    join_flow_end(&flow);

    /* download before the offer does nothing */
    start_with_ring();
    choice = session_take_all(&flow.offer);
    check("download: before the offer it does nothing", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_ANSWERED && server.asset_requests == 0);
    join_flow_end(&flow);
}

/* The host gives only GitHub addresses (offer_url_github) and the client trusts only GitHub (url_default_trusted).
 * The two lists must be the same. */
/* The records file of the offer: the client gets it by its hash, and the session starts with it. */
static void test_records(void)
{
    SessionChoice choice;
    char path[300], expect[300];

    start_with_ring();
    server.offer_mode = OFFER_RECORDS;
    check("records: the offer is read", join_flow_get_offer(&flow) == JOIN_CONSENT && flow.offer.records.size == sizeof records_text - 1);
    choice = session_take_all(&flow.offer);
    server.bad_file_hash = h_records;
    check("records: a changed file does not pass", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_CONSENT && !asset_core_session_active() &&
                                                       flow.failed_mod == SESSION_RECORDS && flow.failed_file == 0);
    server.bad_file_hash = NULL;
    server.asset_requests = 0;
    check("records: ready", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_READY && server.asset_requests >= 1);
    snprintf(expect, sizeof expect, "overrosa/cache/%s", h_records);
    check("records: the session has the file of the cache", asset_core_records_file(path, sizeof path) && strcmp(path, expect) == 0);
    join_flow_end(&flow);
    check("records: they go at the end", !asset_core_records_file(path, sizeof path));
}

static void test_github_lists(void)
{
    int count, i;
    const char *const *trusted = url_default_trusted(&count);
    char url[300];

    check("github: the client trusts four hosts", count == 4);
    for (i = 0; i < count; i++) {
        snprintf(url, sizeof url, "https://%s/a/b", trusted[i]);
        check("github: each trusted host passes the host rule", offer_url_github(url));
    }
    check("github: the host name is not case sensitive", offer_url_github("https://GitHub.com/a/b"));
    check("github: a query after the host is fine", offer_url_github("https://github.com?x=1"));
    check("github: another website is refused", !offer_url_github("https://cdn.example.org/a") && !offer_url_github("https://githubusercontent.com/a"));
    check("github: no suffix and no prefix match", !offer_url_github("https://evilgithub.com/a") && !offer_url_github("https://github.com.evil.org/a") &&
                                                       !offer_url_github("https://sub.github.com/a"));
    check("github: a port is refused", !offer_url_github("https://github.com:8443/a"));
    check("github: http and a user name are refused", !offer_url_github("http://github.com/a") && !offer_url_github("https://user@github.com/a"));
}

/* The files that have addresses: a trusted address is used, one that is not trusted is skipped, a bad or missing
 * file falls back to the server. The server never sees the addresses and the web never sees the session. */
static void test_urls(void)
{
    SessionChoice choice;
    int i;

    use_urls = 1;
    url_calls = 0;
    start_with_ring();
    server.offer_mode = OFFER_URLS;
    join_flow_get_offer(&flow);
    check("urls: the offer reads", flow.state == JOIN_CONSENT && flow.offer.mods[0].files[0].url_count == 1 && flow.offer.mods[0].files[1].url_count == 2);
    choice = session_take_all(&flow.offer);
    check("urls: ready", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_READY);
    check("urls: the web was asked 3 times (texture, changed sound, missing model)", url_calls == 3);
    check("urls: the host that is not trusted was never asked", strcmp(url_hosts[0], "github.com/a/tex.png") == 0 &&
                                                                   strcmp(url_hosts[1], "github.com/a/snd.wav") == 0 &&
                                                                   strcmp(url_hosts[2], "github.com/a/model.csm") == 0);
    check("urls: the server gave the sound, the model and the map", server.asset_requests == 3);
    check("urls: every file is in the cache", cache_verify(h_tex, sizeof tex) && cache_verify(h_snd, sizeof snd) &&
                                                  cache_verify(h_model, sizeof model) && cache_verify(h_city, sizeof city));
    check("urls: the sound in the cache is the good one", cache_verify(h_snd, sizeof snd));
    for (i = 0; i < 3; i++)
        check("urls: no session token in an address", strstr(url_hosts[i], flow.session) == NULL);
    join_flow_end(&flow);

    /* A cache that has the texture: the web is not asked for it. */
    url_calls = 0;
    start_with_ring();
    server.offer_mode = OFFER_URLS;
    cache_store(h_tex, tex, sizeof tex);
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    check("urls: a file in the cache is not asked", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_READY && url_calls == 2);
    join_flow_end(&flow);

    /* A client with no web I/O: the server gives everything. */
    use_urls = 0;
    url_calls = 0;
    start_with_ring();
    server.offer_mode = OFFER_URLS;
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    check("urls: with no web I/O the server gives every file", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_READY && url_calls == 0 &&
                                                                 server.asset_requests == 4);
    join_flow_end(&flow);
    use_urls = 0;
}

static void test_download_errors(void)
{
    SessionChoice choice;

    /* a file with a bad hash: the state stays retryable and says which file */
    start_with_ring();
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    server.bad_file_hash = h_model;
    check("bad hash: it stays in consent", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_CONSENT && !asset_core_session_active());
    check("bad hash: the text says what failed", strstr(flow.error, "failed") != NULL && strstr(flow.error, "item_ak47.csm") != NULL);
    check("bad hash: the file is known", flow.failed_mod == 1 && flow.failed_file == 0);
    check("bad hash: the bad file is not in the cache", !cache_verify(h_model, sizeof model));
    check("bad hash: the game may not join", !join_flow_join_allowed(&flow));
    {
        int before = server.asset_requests;

        server.bad_file_hash = NULL;
        check("bad hash: Try again works", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_READY);
        /* The texture and the sound were saved before the failure. Only the model and the city are asked now. */
        check("bad hash: the files that were good are not downloaded again", server.asset_requests - before == 2);
        check("bad hash: the error is clear after a good try", flow.failed_mod == -1 && flow.error[0] == 0);
    }
    join_flow_end(&flow);

    /* a busy host (503) for the files: the client waits and asks again, and the files come */
    start_with_ring();
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    server.busy_first = 5;
    check("busy: the files come after the host stops being busy",
          join_flow_download(&flow, &choice, NULL, NULL) == JOIN_READY && server.busy_seen == 5 && asset_core_session_active());
    join_flow_end(&flow);

    /* the server answers 404 for a file */
    start_with_ring();
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    server.asset_404 = 1;
    check("404: it stays in consent with a text", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_CONSENT && flow.error[0] != 0 &&
                                                      !asset_core_session_active());
    join_flow_end(&flow);

    /* the player cancels */
    start_with_ring();
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    progress_calls = 0;
    progress_stop_at = 2;
    check("cancel: the state stays in consent", join_flow_download(&flow, &choice, on_progress, NULL) == JOIN_CONSENT &&
                                                    strcmp(flow.error, "Canceled.") == 0 && !asset_core_session_active());
    progress_stop_at = 0;
    check("cancel: the player can choose again", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_READY);
    join_flow_end(&flow);

    /* the disk of the cache fails */
    start_with_ring();
    join_flow_get_offer(&flow);
    choice = session_take_all(&flow.offer);
    write_fails = 1;
    check("disk: a cache that cannot save", join_flow_download(&flow, &choice, NULL, NULL) == JOIN_CONSENT && strstr(flow.error, "Cannot save") != NULL);
    write_fails = 0;
    join_flow_end(&flow);
}

/* ---- the thread of the network ---- */

/* Run a task to its end, sending what it queues, like the game does each frame. */
static void run_task(JoinTask *task)
{
    while (join_task_running(task)) {
        join_task_pump(task);
        Sleep(1);
    }
    join_task_wait(task);
}

static void test_tasks(void)
{
    JoinTask *task;
    SessionChoice choice;
    uint64_t done = 0, total = 0;
    int file = 0, i;
    char text[64];

    task = NULL;

    /* the offer and the download in threads */
    start_with_ring();
    task = join_task_start(&flow, JOIN_TASK_OFFER, NULL);
    check("task: the offer starts", task != NULL);
    run_task(task);
    check("task: the offer is in", flow.state == JOIN_CONSENT && flow.offer.mod_count == 3);
    check("task: the task is not running after the wait", !join_task_running(task));
    join_task_wait(task);
    check("task: a second wait is safe", flow.state == JOIN_CONSENT);

    choice = session_take_all(&flow.offer);
    check("task: a file that two mods share counts once", session_chosen_bytes(&flow.offer, &choice) ==
          sizeof tex + sizeof snd + sizeof model + sizeof city);
    join_task_free(task);
    task = join_task_start(&flow, JOIN_TASK_DOWNLOAD, &choice);
    check("task: the download starts", task != NULL);
    run_task(task);
    join_task_progress(task, &done, &total, &file);
    check("task: the progress reached the end", done == total && total == sizeof tex + sizeof snd + sizeof model + sizeof city);
    check("task: the files are in the cache, the session is not on yet", flow.files_ready && !asset_core_session_active() && flow.state == JOIN_CONSENT);
    check("task: the thread of the game activates", join_flow_activate(&flow) == JOIN_READY && asset_core_session_active());
    check("task: the flow has its own hooks again", flow.hooks.send_udp == hook_send && flow.hooks.cancel == NULL);
    join_flow_end(&flow);

    /* a lost answer: the flow queues the answer again, the game sends it */
    start_with_ring();
    server.offer_403_first = 2;
    join_task_free(task);
    task = join_task_start(&flow, JOIN_TASK_OFFER, NULL);
    run_task(task);
    check("task: the offer comes after two lost answers", flow.state == JOIN_CONSENT);
    check("task: the queued answers went out from the thread of the game", sent_count == 3 && memcmp(sent[0], sent[2], WIRE_ANSWER_SIZE) == 0);
    join_flow_end(&flow);

    /* The answer of the game has a list of features after its fixed fields. It must go out whole. */
    {
        uint8_t ring[WIRE_RING_SIZE];
        JoinHooks h = hooks();
        WireAnswer answer;

        reset_all();
        h.reads_game_packets = 1;
        join_flow_start(&flow, &h, "10.0.0.5", 1);
        make_ring(ring, 0x11223344u, 4242, 1);
        join_flow_packet(&flow, 1, ring, sizeof ring);
        snprintf(server.expect_session, sizeof server.expect_session, "%s", flow.session);
        server.offer_403_first = 2;
        join_task_free(task);
        task = join_task_start(&flow, JOIN_TASK_OFFER, NULL);
        run_task(task);
        check("task: an answer with features goes out again", flow.state == JOIN_CONSENT && sent_count == 3 &&
              sent_length[0] > WIRE_ANSWER_SIZE && sent_length[2] == sent_length[0] && memcmp(sent[0], sent[2], sent_length[0]) == 0);
        check("task: the features are in it", wire_answer_read(sent[2], sent_length[2], &answer) &&
              (answer.features & WIRE_FEATURE_STATE_ACK) != 0);
        join_flow_end(&flow);
    }

    /* Cancel while the host says nothing */
    start_with_ring();
    server.blackhole = 1;
    join_task_free(task);
    task = join_task_start(&flow, JOIN_TASK_OFFER, NULL);
    Sleep(50);
    check("task: the task waits for the host", join_task_running(task));
    join_task_cancel(task);
    for (i = 0; i < 500 && join_task_running(task); i++)
        Sleep(10);
    check("task: Cancel stops the wait", !join_task_running(task));
    join_task_wait(task);
    check("task: a canceled offer is a failure with the text Canceled", flow.state == JOIN_FAILED && strcmp(flow.error, "Canceled.") == 0);
    join_flow_end(&flow);

    /* Cancel during the download: the state stays in consent and the player can try again */
    start_with_ring();
    join_task_free(task);
    task = join_task_start(&flow, JOIN_TASK_OFFER, NULL);
    run_task(task);
    choice = session_take_all(&flow.offer);
    server.blackhole = 1;
    join_task_free(task);
    task = join_task_start(&flow, JOIN_TASK_DOWNLOAD, &choice);
    Sleep(50);
    join_task_cancel(task);
    for (i = 0; i < 500 && join_task_running(task); i++)
        Sleep(10);
    join_task_wait(task);
    check("task: a canceled download stays in consent", flow.state == JOIN_CONSENT && strcmp(flow.error, "Canceled.") == 0 && !flow.files_ready);
    check("task: nothing is activated after a Cancel", join_flow_activate(&flow) == JOIN_CONSENT && !asset_core_session_active());
    server.blackhole = 0;
    join_task_free(task);
    task = join_task_start(&flow, JOIN_TASK_DOWNLOAD, &choice);
    run_task(task);
    check("task: the player can try again", join_flow_activate(&flow) == JOIN_READY);
    join_flow_end(&flow);

    /* a download without a choice does not start */
    start_with_ring();
    snprintf(text, sizeof text, "x");
    check("task: a download needs a choice", join_task_start(&flow, JOIN_TASK_DOWNLOAD, NULL) == NULL);
    join_task_free(task);
    join_flow_end(&flow);
}

/* The version of the protocol that the game connection talks (docs/protocol.md). */
static void test_api(void)
{
    static const struct { int ring; int answered; } cases[] = {{1, 1}, {2, 2}, {7, WIRE_API}};
    uint8_t ring[WIRE_RING_SIZE];
    JoinHooks h = hooks();
    WireAnswer answer;
    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        char label[64];

        reset_all();
        ring_api = cases[i].ring;
        join_flow_start(&flow, &h, "10.0.0.5", 1);
        make_ring(ring, 5, 4242, 1);
        join_flow_packet(&flow, 1, ring, sizeof ring);
        snprintf(label, sizeof label, "api: the answer names the lower version (ring %d)", cases[i].ring);
        check(label, wire_answer_read(sent[0], sent_length[0], &answer) && answer.wire_api == cases[i].answered &&
                         flow.api == cases[i].answered);
        check("api: no version for the game before the files are in use", join_flow_api(&flow) == 0);
        flow.state = JOIN_READY;
        check("api: the game talks the version of the answer once it may join", join_flow_api(&flow) == cases[i].answered);
        flow.state = JOIN_NONE;
        check("api: also when the player joins with no files", join_flow_api(&flow) == cases[i].answered);
        join_flow_end(&flow);
    }
    ring_api = 1;
    reset_all();
    join_flow_start(&flow, &h, "10.0.0.5", 1);
    join_flow_game_reply(&flow);
    check("api: a server with no ring has no version", flow.state == JOIN_VANILLA && join_flow_api(&flow) == 0);
    join_flow_end(&flow);
    check("api: the wide item types need version 2", WIRE_API >= WIRE_API_WIDE_ITEMS);
}

int main(void)
{
    make_data();
    test_start();
    test_ring();
    test_vanilla();
    test_api();
    test_offer();
    test_download();
    test_records();
    test_github_lists();
    test_urls();
    test_download_errors();
    test_tasks();
    join_flow_end(&flow);
    free(response_big);
    disk_reset();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
