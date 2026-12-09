/* The sockets of Windows for the HTTP client. See fetch_winsock.h. */
#include "fetch_winsock.h"

#include <stdio.h>
#include <stdlib.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

typedef struct Connection {
    SOCKET socket;
} Connection;

static void *ws_open(void *context, const char *host, unsigned port, unsigned timeout_ms)
{
    struct addrinfo hints, *found = NULL;
    char port_text[8];
    Connection *connection;
    SOCKET s;
    u_long mode = 1;
    fd_set writable, failed;
    struct timeval wait;

    (void)context;
    if (port == 0 || port > 65535)
        return NULL;
    snprintf(port_text, sizeof port_text, "%u", port);
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV;
    if (getaddrinfo(host, port_text, &hints, &found) != 0 || found == NULL)
        return NULL;
    s = socket(found->ai_family, found->ai_socktype, found->ai_protocol);
    if (s == INVALID_SOCKET) {
        freeaddrinfo(found);
        return NULL;
    }
    /* A connect that cannot wait for ever: make the socket non blocking, then wait with a time limit. */
    ioctlsocket(s, FIONBIO, &mode);
    if (connect(s, found->ai_addr, (int)found->ai_addrlen) != 0 && WSAGetLastError() != WSAEWOULDBLOCK) {
        closesocket(s);
        freeaddrinfo(found);
        return NULL;
    }
    freeaddrinfo(found);
    FD_ZERO(&writable);
    FD_ZERO(&failed);
    FD_SET(s, &writable);
    FD_SET(s, &failed);
    wait.tv_sec = (long)(timeout_ms / 1000);
    wait.tv_usec = (long)(timeout_ms % 1000) * 1000;
    if (select(0, NULL, &writable, &failed, &wait) <= 0 || FD_ISSET(s, &failed) || !FD_ISSET(s, &writable)) {
        closesocket(s);
        return NULL;
    }
    mode = 0;
    ioctlsocket(s, FIONBIO, &mode);
    {
        DWORD send_timeout = 20000;

        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&send_timeout, sizeof send_timeout);
    }
    connection = malloc(sizeof *connection);
    if (connection == NULL) {
        closesocket(s);
        return NULL;
    }
    connection->socket = s;
    return connection;
}

static int ws_send(void *handle, const void *data, size_t length)
{
    Connection *connection = handle;
    int sent = send(connection->socket, (const char *)data, length > 65536 ? 65536 : (int)length, 0);

    return sent > 0 ? sent : -1;
}

static int ws_recv(void *handle, void *data, size_t length, unsigned timeout_ms)
{
    Connection *connection = handle;
    fd_set readable;
    struct timeval wait;
    int ready, got;

    FD_ZERO(&readable);
    FD_SET(connection->socket, &readable);
    wait.tv_sec = (long)(timeout_ms / 1000);
    wait.tv_usec = (long)(timeout_ms % 1000) * 1000;
    ready = select(0, &readable, NULL, NULL, &wait);
    if (ready == 0)
        return -1;
    if (ready < 0)
        return -2;
    got = recv(connection->socket, (char *)data, length > 65536 ? 65536 : (int)length, 0);
    if (got > 0)
        return got;
    return got == 0 ? 0 : -2;
}

static void ws_close(void *handle)
{
    Connection *connection = handle;

    shutdown(connection->socket, SD_BOTH);
    closesocket(connection->socket);
    free(connection);
}

static uint64_t ws_now(void *context)
{
    (void)context;
    return GetTickCount64();
}

const FetchIo *fetch_winsock_io(void)
{
    static FetchIo io = {NULL, ws_open, ws_send, ws_recv, ws_close, ws_now};
    static int started;

    if (!started) {
        WSADATA data;

        if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
            return NULL;
        started = 1;
    }
    return &io;
}

typedef struct WorkerStart {
    void (*fn)(void *argument, int index);
    void *argument;
    int index;
} WorkerStart;

static DWORD WINAPI worker_main(LPVOID parameter)
{
    WorkerStart *start = parameter;

    start->fn(start->argument, start->index);
    return 0;
}

int fetch_winsock_run_workers(void *context, int count, void (*fn)(void *argument, int index), void *argument)
{
    WorkerStart starts[CONTENT_DOWNLOAD_THREADS];
    HANDLE threads[CONTENT_DOWNLOAD_THREADS];
    int i, started = 0;

    (void)context;
    if (count < 2 || count > CONTENT_DOWNLOAD_THREADS)
        return 0;
    /* Worker 0 runs in this thread. If a thread does not start, its jobs would stay undone, so the call fails
     * before any worker runs. */
    for (i = 1; i < count; i++) {
        starts[i].fn = fn;
        starts[i].argument = argument;
        starts[i].index = i;
        threads[i] = CreateThread(NULL, 0, worker_main, &starts[i], CREATE_SUSPENDED, NULL);
        if (threads[i] == NULL)
            break;
        started++;
    }
    if (started != count - 1) {
        for (i = 1; i <= started; i++) {
            TerminateThread(threads[i], 0);
            CloseHandle(threads[i]);
        }
        return 0;
    }
    for (i = 1; i < count; i++)
        ResumeThread(threads[i]);
    fn(argument, 0);
    WaitForMultipleObjects((DWORD)(count - 1), threads + 1, TRUE, INFINITE);
    for (i = 1; i < count; i++)
        CloseHandle(threads[i]);
    return 1;
}
