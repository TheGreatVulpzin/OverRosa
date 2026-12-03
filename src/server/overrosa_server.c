#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "overrosa_server.h"
#include "host.h"
#include "host_net.h"
#include "packet.h"
#include "sr_os.h"
#include "sr_runtime.h"

#define MODS_FOLDER "overrosa\\mods"
#define MOTD_FILE "overrosa\\motd.txt"
#define ICON_FILE "overrosa\\icon.png"
#define MOTD_MAX 256

static Host *g_host;
static CRITICAL_SECTION g_lock;
static int g_lock_ready;
static SOCKET g_tcp = INVALID_SOCKET;
static HANDLE g_thread;
static volatile LONG g_stop;
static char g_motd[MOTD_MAX + 1];

/* Every call into the module goes through this lock: the game thread gives the packets, and the HTTP thread
 * gives the requests. */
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

/* The server takes every client for now: a client with OverRosa gets the mods, and a client without it joins
 * with the default files. */
static HostDecision policy(void *user, const HostClient *client, char reason[HOST_REASON_SIZE])
{
    (void)user;
    sv_log("OverRosa: %s client %u.%u.%u.%u:%u", client->overrosa ? "OverRosa" : "vanilla", client->address.ip[0],
           client->address.ip[1], client->address.ip[2], client->address.ip[3], (unsigned)client->address.port);
    reason[0] = 0;
    return HOST_ACCEPT;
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
    verdict = host_on_packet(g_host, &peer, packet, (size_t)length, GetTickCount64(), &reply);
    if (reply.length > 0)
        os_sendto(socket, (const char *)reply.data, (int)reply.length, 0, from, from_length);
    unlock_module(NULL);
    return verdict == HOST_PACKET_HOST;
}

/* The HTTP thread: one connection at a time, with time limits (host_net.c). */
static DWORD WINAPI http_thread(void *unused)
{
    static const HostNetLock lock = {lock_module, unlock_module, NULL};

    (void)unused;
    while (!g_stop) {
        fd_set set;
        struct timeval wait = {0, 100000};

        FD_ZERO(&set);
        FD_SET(g_tcp, &set);
        if (select(0, &set, NULL, NULL, &wait) > 0)
            host_net_serve(g_host, g_tcp, &lock, 0);
    }
    return 0;
}

/* The message of the day comes from a text file, when there is one. The module checks it again. */
static const char *read_motd(void)
{
    FILE *file = fopen(MOTD_FILE, "rb");
    size_t got;

    if (file == NULL)
        return NULL;
    got = fread(g_motd, 1, MOTD_MAX, file);
    fclose(file);
    while (got > 0 && (g_motd[got - 1] == '\n' || g_motd[got - 1] == '\r'))
        got--;
    g_motd[got] = 0;
    return got > 0 ? g_motd : NULL;
}

int overrosa_server_start(uint16_t port)
{
    HostConfig config;
    struct sockaddr_in bind_address;
    const HostCatalog *catalog;
    DWORD attributes = GetFileAttributesA(MODS_FOLDER);
    int i;

    if (g_host != NULL)
        return 1;
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        sv_log("OverRosa: no folder " MODS_FOLDER ", the host is off.");
        return 0;
    }
    memset(&config, 0, sizeof config);
    config.fs = &host_net_fs;
    config.root = MODS_FOLDER;
    config.http_port = port;
    config.limits = offer_default_limits();
    config.policy = policy;
    config.random = host_net_random;
    config.motd = read_motd();
    if (GetFileAttributesA(ICON_FILE) != INVALID_FILE_ATTRIBUTES)
        config.icon_path = ICON_FILE;
    g_host = host_create(&config);
    if (g_host == NULL) {
        sv_log("OverRosa: cannot start the host module.");
        return 0;
    }
    catalog = host_catalog(g_host);
    sv_log("OverRosa: %d mods in " MODS_FOLDER ".", catalog->mod_count);
    for (i = 0; i < catalog->issue_count; i++)
        sv_log("OverRosa: left out: %s", catalog->issues[i]);

    /* The HTTP service has its own socket on the game port (TCP and UDP can share a number). */
    g_tcp = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    memset(&bind_address, 0, sizeof bind_address);
    bind_address.sin_family = AF_INET;
    bind_address.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_address.sin_port = htons(port);
    if (g_tcp == INVALID_SOCKET || bind(g_tcp, (struct sockaddr *)&bind_address, sizeof bind_address) != 0 ||
        listen(g_tcp, 8) != 0) {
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
    g_thread = CreateThread(NULL, 0, http_thread, NULL, 0, NULL);
    if (g_thread == NULL) {
        sv_log("OverRosa: cannot start the HTTP thread, the host is off.");
        closesocket(g_tcp);
        g_tcp = INVALID_SOCKET;
        host_destroy(g_host);
        g_host = NULL;
        return 0;
    }
    sr_packet_filter = filter;
    sv_log("OverRosa: the host runs on port %u (UDP and TCP).", (unsigned)port);
    return 1;
}

void overrosa_server_stop(void)
{
    if (g_host == NULL)
        return;
    sr_packet_filter = NULL;
    InterlockedExchange(&g_stop, 1);
    if (g_thread != NULL) {
        WaitForSingleObject(g_thread, 5000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    if (g_tcp != INVALID_SOCKET) {
        closesocket(g_tcp);
        g_tcp = INVALID_SOCKET;
    }
    host_destroy(g_host);
    g_host = NULL;
    if (g_lock_ready) {
        DeleteCriticalSection(&g_lock);
        g_lock_ready = 0;
    }
}
