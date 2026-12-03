/* overrosa_host: a small program that serves a folder of mods with the host module. It is the
 * proof that the module works over real sockets, and a tool for a test. A game server does not use
 * it: the server links the module and gives it the packets of its own socket (docs/host.md).
 *
 * The program answers one HTTP connection at a time, with a time limit on each call, so a slow
 * peer delays the others. A server that has real players needs its own network code.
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

#define HEAD_MAX 8192
#define PEER_TIMEOUT_MS 5000u
#define SEND_TIMEOUT_MS 120000u

/* ---- the disk ---- */

static void fs_list(void *context, const char *folder, void (*visit)(void *, const char *, int), void *user)
{
    char pattern[MAX_PATH + 4];
    WIN32_FIND_DATAA data;
    HANDLE find;

    (void)context;
    if (snprintf(pattern, sizeof pattern, "%s\\*", folder) >= (int)sizeof pattern)
        return;
    find = FindFirstFileA(pattern, &data);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        if (strcmp(data.cFileName, ".") == 0 || strcmp(data.cFileName, "..") == 0)
            continue;
        /* A link can lead out of the mod folder, so the module never sees it. */
        if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
            continue;
        visit(user, data.cFileName, (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
    } while (FindNextFileA(find, &data));
    FindClose(find);
}

static unsigned char *fs_read(void *context, const char *path, size_t max, size_t *size)
{
    FILE *file = fopen(path, "rb");
    long length;
    unsigned char *data;

    (void)context;
    if (file == NULL)
        return NULL;
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 || (size_t)length > max ||
        fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    data = malloc((size_t)length + 1);
    if (data == NULL || fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    *size = (size_t)length;
    return data;
}

static void random_bytes(void *user, uint8_t *out, size_t count)
{
    (void)user;
    if (BCryptGenRandom(NULL, out, (ULONG)count, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        fprintf(stderr, "no secure random source\n");
        exit(1);
    }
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

/* ---- HTTP ---- */

typedef struct HttpIn {
    char method[8];
    char path[256];
    char session[40];
    unsigned char head[HEAD_MAX + 1];
    size_t head_length;
    unsigned char body[HOST_REQUEST_MAX_BYTES + 1];
    size_t body_length;
} HttpIn;

static int wait_readable(SOCKET s, uint64_t deadline)
{
    fd_set set;
    struct timeval wait;
    uint64_t now = GetTickCount64();

    if (now >= deadline)
        return 0;
    FD_ZERO(&set);
    FD_SET(s, &set);
    wait.tv_sec = (long)((deadline - now) / 1000);
    wait.tv_usec = (long)((deadline - now) % 1000 * 1000);
    return select(0, &set, NULL, NULL, &wait) > 0;
}

/* Read the request. Return 0 for good, or an HTTP status to send. */
static int read_request(SOCKET s, HttpIn *in)
{
    uint64_t deadline = GetTickCount64() + PEER_TIMEOUT_MS;
    char *end = NULL, *line, *next, *space;
    size_t content_length = 0, have_body;
    int seen_length = 0;

    in->head_length = 0;
    while (end == NULL) {
        int got;

        if (in->head_length >= HEAD_MAX)
            return 431;
        if (!wait_readable(s, deadline))
            return 408;
        got = recv(s, (char *)in->head + in->head_length, (int)(HEAD_MAX - in->head_length), 0);
        if (got <= 0)
            return 400;
        in->head_length += (size_t)got;
        in->head[in->head_length] = 0;
        end = strstr((char *)in->head, "\r\n\r\n");
    }
    *end = 0;
    have_body = in->head_length - (size_t)(end + 4 - (char *)in->head);
    memset(in->method, 0, sizeof in->method);
    in->path[0] = 0;
    in->session[0] = 0;

    line = (char *)in->head;
    next = strstr(line, "\r\n");
    if (next != NULL)
        *next = 0;
    space = strchr(line, ' ');
    if (space == NULL || space - line >= (int)sizeof in->method)
        return 400;
    memcpy(in->method, line, (size_t)(space - line));
    line = space + 1;
    space = strchr(line, ' ');
    if (space == NULL || space - line >= (int)sizeof in->path || space == line)
        return 400;
    memcpy(in->path, line, (size_t)(space - line));
    in->path[space - line] = 0;
    if (strcmp(space + 1, "HTTP/1.1") != 0 && strcmp(space + 1, "HTTP/1.0") != 0)
        return 400;

    for (line = next != NULL ? next + 2 : NULL; line != NULL && *line != 0; line = next != NULL ? next + 2 : NULL) {
        char *colon;

        next = strstr(line, "\r\n");
        if (next != NULL)
            *next = 0;
        colon = strchr(line, ':');
        if (colon == NULL)
            return 400;
        *colon++ = 0;
        while (*colon == ' ' || *colon == '\t')
            colon++;
        if (_stricmp(line, "X-OverRosa-Session") == 0) {
            if (strlen(colon) >= sizeof in->session)
                return 400;
            strcpy(in->session, colon);
        } else if (_stricmp(line, "Content-Length") == 0) {
            char *stop;
            unsigned long value;

            if (seen_length || *colon < '0' || *colon > '9')
                return 400;
            value = strtoul(colon, &stop, 10);
            if (*stop != 0)
                return 400;
            if (value > HOST_REQUEST_MAX_BYTES)
                return 413;
            content_length = value;
            seen_length = 1;
        } else if (_stricmp(line, "Transfer-Encoding") == 0 || _stricmp(line, "Expect") == 0) {
            return 400;
        }
    }
    if (have_body > content_length)
        return 400;
    memcpy(in->body, end + 4, have_body);
    in->body_length = have_body;
    while (in->body_length < content_length) {
        int got;

        if (!wait_readable(s, deadline))
            return 408;
        got = recv(s, (char *)in->body + in->body_length, (int)(content_length - in->body_length), 0);
        if (got <= 0)
            return 400;
        in->body_length += (size_t)got;
    }
    return 0;
}

static const char *status_text(int status)
{
    switch (status) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 413: return "Payload Too Large";
    case 431: return "Request Header Fields Too Large";
    default: return "Error";
    }
}

static int send_all(SOCKET s, const unsigned char *data, size_t length, uint64_t deadline)
{
    while (length > 0) {
        fd_set set;
        struct timeval wait;
        uint64_t now = GetTickCount64();
        int sent;

        if (now >= deadline)
            return 0;
        FD_ZERO(&set);
        FD_SET(s, &set);
        wait.tv_sec = (long)((deadline - now) / 1000);
        wait.tv_usec = (long)((deadline - now) % 1000 * 1000);
        if (select(0, NULL, &set, NULL, &wait) <= 0)
            return 0;
        sent = send(s, (const char *)data, length > 65536 ? 65536 : (int)length, 0);
        if (sent <= 0)
            return 0;
        data += sent;
        length -= (size_t)sent;
    }
    return 1;
}

static void answer(SOCKET s, int status, const char *type, const unsigned char *body, size_t length)
{
    char head[256];
    int n = snprintf(head, sizeof head,
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nConnection: close\r\n\r\n", status,
                     status_text(status), type, (unsigned)length);
    uint64_t deadline = GetTickCount64() + SEND_TIMEOUT_MS;

    if (send_all(s, (const unsigned char *)head, (size_t)n, deadline))
        send_all(s, body, length, deadline);
}

static void to_address(const struct sockaddr_in *from, HostAddress *address)
{
    memset(address, 0, sizeof *address);
    memcpy(address->ip, &from->sin_addr, 4);
    address->ip_length = 4;
    address->port = ntohs(from->sin_port);
}

static void serve_http(Host *host, SOCKET listener)
{
    struct sockaddr_in from;
    int from_size = sizeof from;
    SOCKET s = accept(listener, (struct sockaddr *)&from, &from_size);
    static HttpIn in;
    HostHttpRequest request;
    HostHttpReply reply;
    int status;

    if (s == INVALID_SOCKET)
        return;
    status = read_request(s, &in);
    if (status != 0) {
        answer(s, status, "text/plain", (const unsigned char *)"bad request", 11);
    } else {
        memset(&request, 0, sizeof request);
        request.method = in.method;
        request.path = in.path;
        request.session = in.session[0] != 0 ? in.session : NULL;
        request.body = in.body;
        request.body_length = in.body_length;
        to_address(&from, &request.from);
        host_http(host, &request, GetTickCount64(), &reply);
        printf("http: %s %s -> %d (%u bytes)\n", in.method, in.path, reply.status, (unsigned)reply.body_length);
        fflush(stdout);
        answer(s, reply.status, reply.content_type != NULL ? reply.content_type : "text/plain", reply.body,
               reply.body_length);
        free(reply.body);
    }
    shutdown(s, SD_SEND);
    closesocket(s);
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

    memset(&config, 0, sizeof config);
    {
        static const HostFs fs = {NULL, fs_list, fs_read};

        config.fs = &fs;
    }
    config.root = argv[1];
    config.http_port = (uint16_t)port;
    config.limits = offer_default_limits();
    config.policy = policy;
    config.random = random_bytes;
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
        printf("  left out: %s\n", catalog->issues[i]);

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

                to_address(&from, &address);
                verdict = host_on_packet(host, &address, packet, (size_t)got, GetTickCount64(), &reply);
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
            serve_http(host, tcp);
    }
    host_destroy(host);
    closesocket(udp);
    closesocket(tcp);
    WSACleanup();
    return 0;
}
