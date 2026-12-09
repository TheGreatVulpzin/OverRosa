/* join_probe: the join flow of the client (src/client/overrosa/join_flow.c) against a real host on the loopback
 * address. It plays the game side: it sends the join while the flow allows it, gives each UDP packet to
 * the flow, asks for the offer, takes every mod, downloads the files into the cache of the current
 * folder, and checks the session layer. Run it in an empty folder: it makes overrosa/cache there.
 *
 * Usage: join_probe <port> [ready|none|incompatible] [maps 0|1] [message of the day or -]
 * Exit code 0 means that the flow ended in the expected state and every check passed.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "asset_cache.h"
#include "asset_core.h"
#include "cache_disk.h"
#include "fetch_winsock.h"
#include "join_flow.h"

static int failures;

static void check(const char *what, int ok)
{
    printf("JOIN PROBE %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}

static SOCKET udp;
static struct sockaddr_in server;

static void send_udp(void *context, const void *data, size_t length)
{
    (void)context;
    sendto(udp, (const char *)data, (int)length, 0, (struct sockaddr *)&server, sizeof server);
}

static void sleep_ms(void *context, unsigned ms)
{
    (void)context;
    Sleep(ms);
}

static int core_exists(void *context, const char *path)
{
    (void)context;
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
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

static int progress(void *user, uint64_t done, uint64_t total, int file)
{
    (void)user;
    (void)file;
    printf("JOIN PROBE progress %llu of %llu bytes\n", (unsigned long long)done, (unsigned long long)total);
    return 0;
}

static const char *state_name(JoinState state)
{
    switch (state) {
    case JOIN_OFF: return "off";
    case JOIN_WAITING: return "waiting";
    case JOIN_ANSWERED: return "answered";
    case JOIN_CONSENT: return "consent";
    case JOIN_NONE: return "none";
    case JOIN_INCOMPATIBLE: return "incompatible";
    case JOIN_READY: return "ready";
    case JOIN_VANILLA: return "vanilla";
    default: return "failed";
    }
}

int main(int argc, char **argv)
{
    WSADATA wsa;
    unsigned port;
    const char *expect = "ready";
    int maps = 1, tries, got;
    JoinHooks hooks;
    JoinFlow flow;
    AssetFs core;
    uint8_t join[WIRE_JOIN_SIZE], packet[2048];
    DWORD timeout = 100;
    DWORD started = GetTickCount();

    if (argc < 2) {
        fprintf(stderr, "usage: join_probe <port> [ready|none|incompatible] [maps 0|1]\n");
        return 2;
    }
    port = (unsigned)atoi(argv[1]);
    if (argc > 2)
        expect = argv[2];
    if (argc > 3)
        maps = atoi(argv[3]);
    WSAStartup(MAKEWORD(2, 2), &wsa);
    udp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    memset(&server, 0, sizeof server);
    server.sin_family = AF_INET;
    server.sin_port = htons((u_short)port);
    server.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(udp, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);

    core.context = NULL;
    core.exists = core_exists;
    core.read_text = core_read_text;
    core.list = core_list;
    asset_core_init(&core);
    cache_init(cache_disk_fs(), ASSET_CACHE_ROOT, CACHE_DEFAULT_LIMIT);

    memset(&hooks, 0, sizeof hooks);
    hooks.send_udp = send_udp;
    hooks.sleep_ms = sleep_ms;
    hooks.fetch_io = fetch_winsock_io();
    hooks.run_workers = fetch_winsock_run_workers;
    hooks.client_name = "overrosa join_probe";
    hooks.client_version[1] = 1;
    hooks.can_load_maps = maps;
    hooks.limits = offer_default_limits();
    if (hooks.fetch_io == NULL || !join_flow_start(&flow, &hooks, "127.0.0.1", 1)) {
        fprintf(stderr, "cannot start the flow\n");
        return 1;
    }
    memset(join, 0, sizeof join);
    memcpy(join, "7DFP", 4);
    join[4] = WIRE_TYPE_JOIN;

    /* The game side: send the join each 100 ms while the flow allows it, and read the packets. */
    for (tries = 0; tries < 100 && flow.state != JOIN_READY && flow.state != JOIN_NONE && flow.state != JOIN_INCOMPATIBLE &&
                    flow.state != JOIN_FAILED;
         tries++) {
        if (join_flow_join_allowed(&flow))
            send_udp(NULL, join, sizeof join);
        got = recvfrom(udp, (char *)packet, sizeof packet, 0, NULL, NULL);
        if (got > 0)
            join_flow_packet(&flow, 1, packet, (size_t)got);
        if (flow.state == JOIN_ANSWERED) {
            printf("JOIN PROBE ring answered after %lu ms\n", (unsigned long)(GetTickCount() - started));
            join_flow_get_offer(&flow);
        }
        if (flow.state == JOIN_CONSENT) {
            SessionChoice choice = session_take_all(&flow.offer);

            check("the offer is in, with mods", flow.offer.mod_count > 0);
            join_flow_download(&flow, &choice, progress, NULL);
        }
    }
    printf("JOIN PROBE final state: %s%s%s\n", state_name(flow.state), flow.error[0] != 0 ? ", " : "", flow.error);
    check("the final state is the expected one", strcmp(state_name(flow.state), expect) == 0);

    if (flow.state == JOIN_READY) {
        int m, f, files = 0;

        check("the session layer is on", asset_core_session_active() && asset_core_session_mod_count() == flow.offer.mod_count);
        for (m = 0; m < flow.offer.mod_count; m++)
            for (f = 0; f < flow.offer.mods[m].file_count; f++) {
                char path[256];
                char label[300];
                const OfferFile *file = &flow.offer.mods[m].files[f];

                snprintf(label, sizeof label, "%s/%s gives a file of the cache that passes the check", flow.offer.mods[m].id, file->path);
                check(label, asset_core_path(file->path, path, sizeof path) == 1 && strncmp(path, ASSET_CACHE_ROOT "/", 15) == 0 &&
                                 cache_verify(file->sha256, file->size));
                files++;
            }
        printf("JOIN PROBE files in use: %d\n", files);
    }
    if (flow.state == JOIN_INCOMPATIBLE)
        check("the reason of the server is shown", flow.error[0] != 0);
    if (argc > 4 && strcmp(argv[4], "-") != 0)
        check("the message of the day is the one of the server", flow.have_offer && strcmp(flow.offer.motd, argv[4]) == 0);
    if (flow.have_offer && flow.offer.has_icon) {
        char icon_path[256];

        printf("JOIN PROBE image of the server: %u bytes\n", (unsigned)flow.offer.icon_size);
        check("the image of the server is in the cache and passes the check",
              join_flow_icon_path(&flow, icon_path, sizeof icon_path) && cache_verify(flow.offer.icon_sha256, flow.offer.icon_size));
    }
    if (join_flow_join_allowed(&flow)) {
        /* The game joins now. The host log must show whether the join went to the game. */
        send_udp(NULL, join, sizeof join);
        Sleep(200);
    }
    join_flow_end(&flow);
    check("the session layer is off at the end", !asset_core_session_active());
    printf(failures == 0 ? "JOIN PROBE PASS\n" : "JOIN PROBE FAILED: %d checks\n", failures);
    WSACleanup();
    return failures != 0;
}
