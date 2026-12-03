#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>

#include "host_net.h"
#include "host_head.h"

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

const HostFs host_net_fs = {NULL, fs_list, fs_read};

void host_net_random(void *user, uint8_t *out, size_t count)
{
    (void)user;
    if (BCryptGenRandom(NULL, out, (ULONG)count, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        fprintf(stderr, "no secure random source\n");
        exit(1);
    }
}

void host_net_address(const struct sockaddr_in *from, HostAddress *address)
{
    memset(address, 0, sizeof *address);
    memcpy(address->ip, &from->sin_addr, 4);
    address->ip_length = 4;
    address->port = ntohs(from->sin_port);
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
    HostHead head;
    size_t have_body;
    int status = HOST_HEAD_MORE;

    in->head_length = 0;
    while (status == HOST_HEAD_MORE) {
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
        status = host_head_parse((char *)in->head, in->head_length, HOST_REQUEST_MAX_BYTES, &head);
    }
    if (status != 0)
        return status;
    memcpy(in->method, head.method, sizeof in->method);
    memcpy(in->path, head.path, sizeof in->path);
    memcpy(in->session, head.session, sizeof in->session);
    have_body = in->head_length - head.head_size;
    memcpy(in->body, in->head + head.head_size, have_body);
    in->body_length = have_body;
    while (in->body_length < head.content_length) {
        int got;

        if (!wait_readable(s, deadline))
            return 408;
        got = recv(s, (char *)in->body + in->body_length, (int)(head.content_length - in->body_length), 0);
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

void host_net_serve(Host *host, SOCKET listener, const HostNetLock *lock, int log)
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
        host_net_address(&from, &request.from);
        if (lock != NULL && lock->lock != NULL)
            lock->lock(lock->user);
        host_http(host, &request, GetTickCount64(), &reply);
        if (lock != NULL && lock->unlock != NULL)
            lock->unlock(lock->user);
        if (log) {
            printf("http: %s %s -> %d (%u bytes)\n", in.method, in.path, reply.status, (unsigned)reply.body_length);
            fflush(stdout);
        }
        answer(s, reply.status, reply.content_type != NULL ? reply.content_type : "text/plain", reply.body,
               reply.body_length);
        free(reply.body);
    }
    shutdown(s, SD_SEND);
    closesocket(s);
}
