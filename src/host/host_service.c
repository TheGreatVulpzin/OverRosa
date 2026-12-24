/* overrosa_host: a small program that serves a folder of mods with the host module. It is the
 * proof that the module works over real sockets, and a tool for a test. A game server does not use
 * it: the server links the module and gives it the packets of its own socket (docs/host.md).
 *
 * Each HTTP connection has its own thread, with time limits and a cap on the connections (host_net.h),
 * so a slow peer holds only its own thread. A server that has real players needs its own network code.
 *
 * Usage: overrosa_host <folder with the mods> [port] [accept|ignore|hold|refuse] [seconds]
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>

#include "host.h"
#include "host_net.h"

/* ---- the lock ---- */

/* The packets come from the main thread, and each HTTP connection has its own thread (the pool of host_net.c).
 * Every call of the module that touches its state goes through this lock. */
static CRITICAL_SECTION module_guard;

static void module_lock(void *user)
{
    (void)user;
    EnterCriticalSection(&module_guard);
}

static void module_unlock(void *user)
{
    (void)user;
    LeaveCriticalSection(&module_guard);
}

/* ---- the policy ---- */

static HostDecision policy_decision = HOST_ACCEPT;

static HostDecision policy(void *user, const HostClient *client, char reason[HOST_REASON_SIZE])
{
    (void)user;
    printf("policy: %s %u.%u.%u.%u:%u api %d version %u.%u.%u maps %d -> %d\n", client->overrosa ? "overrosa" : "vanilla",
           client->address.ip[0], client->address.ip[1], client->address.ip[2], client->address.ip[3],
           client->address.port, client->api, client->version[0], client->version[1], client->version[2],
           client->can_load_maps, (int)policy_decision);
    fflush(stdout);
    snprintf(reason, HOST_REASON_SIZE, "This server does not take this client.");
    return policy_decision;
}

/* ---- the plugins that the offer lists ---- */

/* OVERROSA_HOST_PLUGINS holds "Name:version" entries separated by commas. They are information only. */
static HostPlugin plugin_list[8];
static char plugin_text[512];

static int read_plugins(void)
{
    const char *text = getenv("OVERROSA_HOST_PLUGINS");
    char *at, *next;
    int count = 0;

    if (text == NULL || strlen(text) >= sizeof plugin_text)
        return 0;
    strcpy(plugin_text, text);
    for (at = plugin_text; at != NULL && *at != 0 && count < 8; at = next) {
        char *colon;

        next = strchr(at, ',');
        if (next != NULL)
            *next++ = 0;
        colon = strchr(at, ':');
        if (colon == NULL)
            continue;
        *colon++ = 0;
        plugin_list[count].id = at;
        plugin_list[count].name = at;
        plugin_list[count].version = colon;
        count++;
    }
    return count;
}

/* ---- the information of the server ---- */

/* OVERROSA_HOST_DETAILS holds "Name:value" entries and OVERROSA_HOST_PLAYERS holds names, both separated
 * by commas. They are for tests and small hosts. */
static HostDetail detail_list[OFFER_MAX_DETAILS];
static char detail_text[512];
static const char *player_list[OFFER_MAX_PLAYERS];
static char player_text[512];

static int read_details(void)
{
    const char *text = getenv("OVERROSA_HOST_DETAILS");
    char *at, *next;
    int count = 0;

    if (text == NULL || strlen(text) >= sizeof detail_text)
        return 0;
    strcpy(detail_text, text);
    for (at = detail_text; at != NULL && *at != 0 && count < OFFER_MAX_DETAILS; at = next) {
        char *colon;

        next = strchr(at, ',');
        if (next != NULL)
            *next++ = 0;
        colon = strchr(at, ':');
        if (colon == NULL)
            continue;
        *colon++ = 0;
        detail_list[count].name = at;
        detail_list[count].value = colon;
        count++;
    }
    return count;
}

static int read_players(void)
{
    const char *text = getenv("OVERROSA_HOST_PLAYERS");
    char *at, *next;
    int count = 0;

    if (text == NULL || strlen(text) >= sizeof player_text)
        return 0;
    strcpy(player_text, text);
    for (at = player_text; at != NULL && *at != 0 && count < OFFER_MAX_PLAYERS; at = next) {
        next = strchr(at, ',');
        if (next != NULL)
            *next++ = 0;
        player_list[count++] = at;
    }
    return count;
}

/* ---- the server list ---- */

/* The client lists a server by its answer to a query (type 0): the version, the game type, the players, the
 * name and the account key. The bits go from the low end of each byte. The service answers it so that a
 * client can find the service in its list, as it finds a game server. */
static void answer_query(SOCKET udp, const struct sockaddr_in *from, const uint8_t *packet, int length)
{
    uint8_t reply[64];
    const char *name = getenv("OVERROSA_HOST_NAME");
    int at = 0, game_type = 3, players = 0, max_players = 16;

    if (length < 10 || packet[4] != 0)
        return;
    memcpy(reply, packet, 4);
    at = 4;
    reply[at++] = 1;
    reply[at++] = 24;
    memcpy(reply + at, packet + 6, 4);
    at += 4;
    reply[at++] = (uint8_t)(game_type | (players & 15) << 4);
    reply[at++] = (uint8_t)((players >> 4) | (max_players & 15) << 4);
    reply[at++] = (uint8_t)(max_players >> 4);
    memset(reply + at, 0, 32);
    strncpy((char *)reply + at, name != NULL ? name : "OverRosa Host", 31);
    at += 32;
    if (packet[5] > 6) {
        memset(reply + at, 0x5a, 4);
        at += 4;
    }
    sendto(udp, (const char *)reply, at, 0, (const struct sockaddr *)from, sizeof *from);
}

/* ---- main ---- */

int main(int argc, char **argv)
{
    WSADATA wsa;
    HostConfig config;
    Host *host;
    SOCKET udp, tcp;
    HostNetPool *pool;
    static const HostNetLock lock = {module_lock, module_unlock, NULL};
    struct sockaddr_in bind_address;
    unsigned port = 27584, seconds = 0;
    uint64_t stop_at = 0;
    const HostCatalog *catalog;
    int i;

    if (argc < 2) {
        fprintf(stderr, "usage: overrosa_host <mod folder> [port] [accept|ignore|hold|refuse] [seconds]\n");
        return 2;
    }
    if (argc > 2)
        port = (unsigned)atoi(argv[2]);
    if (argc > 3) {
        if (strcmp(argv[3], "accept") == 0) policy_decision = HOST_ACCEPT;
        else if (strcmp(argv[3], "ignore") == 0) policy_decision = HOST_IGNORE;
        else if (strcmp(argv[3], "hold") == 0) policy_decision = HOST_HOLD;
        else if (strcmp(argv[3], "refuse") == 0) policy_decision = HOST_REFUSE;
        else { fprintf(stderr, "unknown policy %s\n", argv[3]); return 2; }
    }
    if (argc > 4)
        seconds = (unsigned)atoi(argv[4]);
    if (port == 0 || port > 65535)
        return 2;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return 1;
    InitializeCriticalSection(&module_guard);

    memset(&config, 0, sizeof config);
    config.fs = &host_net_fs;
    config.root = argv[1];
    config.http_port = (uint16_t)port;
    config.limits = offer_default_limits();
    config.policy = policy;
    config.random = host_net_random;
    config.plugin_count = read_plugins();
    config.plugins = plugin_list;
    config.hide_plugins = getenv("OVERROSA_HOST_HIDE_PLUGINS") != NULL;
    config.detail_count = read_details();
    config.details = detail_list;
    config.player_count = read_players();
    config.players = player_list;
    config.motd = getenv("OVERROSA_HOST_MOTD");
    config.icon_path = getenv("OVERROSA_HOST_ICON");
    host = host_create(&config);
    if (host == NULL) {
        fprintf(stderr, "cannot start the host module\n");
        return 1;
    }
    catalog = host_catalog(host);
    printf("overrosa_host: %d mods in %s\n", catalog->mod_count, argv[1]);
    if (config.motd != NULL)
        printf("  message of the day: %s\n", config.motd);
    if (config.icon_path != NULL)
        printf("  image: %s\n", config.icon_path);
    for (i = 0; i < catalog->mod_count; i++)
        printf("  mod %s %s: %d files, %u bytes%s%s\n", catalog->mods[i].id, catalog->mods[i].version,
               catalog->mods[i].file_count, (unsigned)catalog->mods[i].bytes, catalog->mods[i].required ? ", required" : "",
               catalog->mods[i].sim ? ", world" : "");
    for (i = 0; i < catalog->issue_count; i++)
        printf("  skipped: %s\n", catalog->issues[i]);
    for (i = 0; i < catalog->warning_count; i++)
        printf("  warning: %s\n", catalog->warnings[i]);

    udp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    tcp = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    memset(&bind_address, 0, sizeof bind_address);
    bind_address.sin_family = AF_INET;
    bind_address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (getenv("OVERROSA_HOST_ANY") != NULL)
        bind_address.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_address.sin_port = htons((u_short)port);
    if (udp == INVALID_SOCKET || tcp == INVALID_SOCKET || bind(udp, (struct sockaddr *)&bind_address, sizeof bind_address) != 0 ||
        bind(tcp, (struct sockaddr *)&bind_address, sizeof bind_address) != 0 || listen(tcp, 8) != 0) {
        fprintf(stderr, "cannot open port %u (UDP and TCP)\n", port);
        return 1;
    }
    pool = host_net_pool_create(host, tcp, &lock, 1);
    if (pool != NULL && getenv("OVERROSA_HOST_PER_IP") != NULL)
        host_net_pool_limits(pool, 0, atoi(getenv("OVERROSA_HOST_PER_IP")));
    if (pool == NULL) {
        fprintf(stderr, "no memory for the connections\n");
        return 1;
    }
    printf("listening on %s port %u (UDP and TCP). Set OVERROSA_HOST_ANY=1 to listen on every address.\n",
           getenv("OVERROSA_HOST_ANY") != NULL ? "every address," : "127.0.0.1,", port);
    fflush(stdout);
    if (seconds > 0)
        stop_at = GetTickCount64() + (uint64_t)seconds * 1000u;

    while (stop_at == 0 || GetTickCount64() < stop_at) {
        fd_set set;
        struct timeval wait = {0, 100000};

        FD_ZERO(&set);
        FD_SET(udp, &set);
        FD_SET(tcp, &set);
        if (select(0, &set, NULL, NULL, &wait) <= 0)
            continue;
        if (FD_ISSET(udp, &set)) {
            uint8_t packet[2048];
            struct sockaddr_in from;
            int from_size = sizeof from;
            int got = recvfrom(udp, (char *)packet, sizeof packet, 0, (struct sockaddr *)&from, &from_size);

            if (got > 0) {
                HostAddress address;
                HostReply reply;
                HostVerdict verdict;

                host_net_address(&from, &address);
                module_lock(NULL);
                verdict = host_on_packet(host, &address, packet, (size_t)got, GetTickCount64(), &reply);
                module_unlock(NULL);
                if (reply.length > 0)
                    sendto(udp, (const char *)reply.data, (int)reply.length, 0, (struct sockaddr *)&from, from_size);
                if (verdict == HOST_PACKET_GAME && got >= 5 && packet[4] == 0)
                    answer_query(udp, &from, packet, got);
                else if (verdict == HOST_PACKET_GAME)
                    printf("udp: %d bytes from %u.%u.%u.%u:%u go to the game\n", got, address.ip[0], address.ip[1],
                           address.ip[2], address.ip[3], address.port);
                fflush(stdout);
            }
        }
        if (FD_ISSET(tcp, &set))
            host_net_pool_poll(pool, 0);
    }
    if (host_net_pool_close(pool, 5000))
        host_destroy(host);
    closesocket(udp);
    closesocket(tcp);
    DeleteCriticalSection(&module_guard);
    WSACleanup();
    return 0;
}
