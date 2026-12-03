/* host_probe: a test client for the host module over real sockets. It does what an OverRosa client
 * does at the start of a join: it sends the join, reads the ring, sends the answer, asks for the
 * offer, reads it with offer_parse and downloads every file with a hash check. It also checks
 * that a wrong session and an unknown hash are refused.
 *
 * Usage: host_probe <port> [expect ok|none|incompatible] [maps 0|1]
 * Exit code 0 means that every step gave the expected result.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "offer.h"
#include "sha256.h"
#include "wire.h"

#define FILE_LIMIT (20u * 1024u * 1024u)

static int failures;

static void check(const char *what, int ok)
{
    printf("PROBE %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}

static void session_text(const uint8_t session[WIRE_SESSION_SIZE], char text[17])
{
    static const char digits[] = "0123456789abcdef";
    int i;

    for (i = 0; i < WIRE_SESSION_SIZE; i++) {
        text[i * 2] = digits[session[i] >> 4];
        text[i * 2 + 1] = digits[session[i] & 15];
    }
    text[16] = 0;
}

/* One HTTP call to 127.0.0.1. Return the status (0 when the call failed). The body is allocated. */
static int http_call(unsigned port, const char *method, const char *path, const char *session, const char *body,
                     unsigned char **out, size_t *out_length)
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in address;
    char head[512];
    int n, status = 0;
    size_t used = 0, capacity = 65536, length = body != NULL ? strlen(body) : 0;
    unsigned char *buffer = malloc(capacity);
    char *split;
    DWORD timeout = 10000;

    *out = NULL;
    *out_length = 0;
    if (s == INVALID_SOCKET || buffer == NULL)
        return 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
    memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
    address.sin_port = htons((u_short)port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (struct sockaddr *)&address, sizeof address) != 0) {
        closesocket(s);
        free(buffer);
        return 0;
    }
    n = snprintf(head, sizeof head, "%s %s HTTP/1.1\r\nHost: 127.0.0.1\r\n%s%s%sContent-Length: %u\r\n\r\n", method, path,
                 session != NULL ? "X-OverRosa-Session: " : "", session != NULL ? session : "",
                 session != NULL ? "\r\n" : "", (unsigned)length);
    send(s, head, n, 0);
    if (length > 0)
        send(s, body, (int)length, 0);
    for (;;) {
        int got;

        if (used + 4096 > capacity) {
            unsigned char *grown;

            if (capacity > FILE_LIMIT) {
                closesocket(s);
                free(buffer);
                return 0;
            }
            grown = realloc(buffer, capacity * 2);
            if (grown == NULL) {
                closesocket(s);
                free(buffer);
                return 0;
            }
            buffer = grown;
            capacity *= 2;
        }
        got = recv(s, (char *)buffer + used, (int)(capacity - used - 1), 0);
        if (got <= 0)
            break;
        used += (size_t)got;
    }
    closesocket(s);
    buffer[used] = 0;
    split = used >= 12 ? strstr((char *)buffer, "\r\n\r\n") : NULL;
    if (split != NULL && sscanf((char *)buffer, "HTTP/1.1 %d", &status) == 1) {
        size_t header_size = (size_t)(split + 4 - (char *)buffer);
        const char *cl = strstr((char *)buffer, "Content-Length: ");

        *out_length = used - header_size;
        if (cl != NULL && cl < split && (size_t)atoi(cl + 16) != *out_length)
            status = -status;
        memmove(buffer, buffer + header_size, *out_length + 1);
        *out = buffer;
        return status;
    }
    free(buffer);
    return 0;
}

int main(int argc, char **argv)
{
    WSADATA wsa;
    unsigned port;
    const char *expect = "ok";
    int maps = 1;
    SOCKET udp;
    struct sockaddr_in server;
    uint8_t join[WIRE_JOIN_SIZE], packet[256];
    WireRing ring = {0};
    WireAnswer answer;
    uint8_t answer_bytes[WIRE_ANSWER_SIZE];
    int tries, got_ring = 0;
    char session[17], body[1024], path[160];
    unsigned char *reply = NULL;
    size_t reply_length = 0;
    int status;
    Offer offer;
    OfferLimits limits = offer_default_limits();
    OfferError error;
    DWORD timeout = 100;

    if (argc < 2) {
        fprintf(stderr, "usage: host_probe <port> [ok|none|incompatible] [maps 0|1]\n");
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
    memset(join, 0, sizeof join);
    memcpy(join, "7DFP", 4);
    join[4] = WIRE_TYPE_JOIN;
    for (tries = 0; tries < 30 && !got_ring; tries++) {
        int got;

        sendto(udp, (const char *)join, sizeof join, 0, (struct sockaddr *)&server, sizeof server);
        got = recvfrom(udp, (char *)packet, sizeof packet, 0, NULL, NULL);
        if (got > 0 && wire_ring_read(packet, (size_t)got, &ring))
            got_ring = 1;
    }
    check("the host rings after a join", got_ring);
    if (!got_ring)
        return 1;
    check("the ring is not longer than the join", WIRE_RING_SIZE <= WIRE_JOIN_SIZE);
    check("the ring names the HTTP port", ring.http_port == port);
    session_text(ring.session, session);

    memset(&answer, 0, sizeof answer);
    answer.api = 1;
    answer.client[1] = 1;
    answer.flags = maps ? WIRE_ANSWER_CAN_LOAD_MAPS : 0;
    answer.number = ring.number;
    memcpy(answer.session, ring.session, WIRE_SESSION_SIZE);
    wire_answer_write(answer_bytes, &answer);
    sendto(udp, (const char *)answer_bytes, sizeof answer_bytes, 0, (struct sockaddr *)&server, sizeof server);
    Sleep(200);

    snprintf(body, sizeof body,
             "{\"api\":1,\"client\":\"host_probe\",\"limits\":{\"file\":16777216,\"mod\":67108864,\"total\":268435456,"
             "\"texture_pixels\":4096,\"sound_seconds\":30},\"kinds\":{\"texture\":[\"png\"],\"sound\":[\"wav\"],"
             "\"model\":[\"csm\"],\"map\":[\"sbc\",\"sbb\",\"sbl\"]},\"maps\":%s}",
             maps ? "true" : "false");

    status = http_call(port, "POST", "/overrosa/v1/offer", "0000000000000000", body, &reply, &reply_length);
    check("a wrong session gets 403", status == 403);
    free(reply);
    status = http_call(port, "POST", "/overrosa/v1/offer", session, "{", &reply, &reply_length);
    check("a broken request gets 400", status == 400);
    free(reply);
    status = http_call(port, "GET", "/overrosa/v1/offer", session, NULL, &reply, &reply_length);
    check("GET on the offer gets 405", status == 405);
    free(reply);
    status = http_call(port, "GET", "/etc/passwd", session, NULL, &reply, &reply_length);
    check("another path gets 404", status == 404);
    free(reply);

    status = http_call(port, "POST", "/overrosa/v1/offer", session, body, &reply, &reply_length);
    check("the offer comes with 200", status == 200);
    if (status != 200)
        return 1;
    memset(&offer, 0, sizeof offer);
    error = offer_parse((const char *)reply, reply_length, &limits, &offer);
    check("the client reader takes the offer", error == OFFER_ERR_NONE);
    free(reply);
    if (error != OFFER_ERR_NONE)
        return 1;
    {
        const char *names[] = {"ok", "incompatible", "none"};

        printf("PROBE offer: status %s, %d mods%s%s\n", names[offer.status], offer.mod_count,
               offer.reason[0] != 0 ? ", reason: " : "", offer.reason);
        check("the status is the expected one", strcmp(names[offer.status], expect) == 0);
    }
    {
        int m, f, total = 0;

        for (m = 0; m < offer.mod_count; m++) {
            for (f = 0; f < offer.mods[m].file_count; f++) {
                const OfferFile *file = &offer.mods[m].files[f];
                char hash[65];
                char label[256];

                snprintf(path, sizeof path, "/overrosa/v1/asset/%s", file->sha256);
                status = http_call(port, "GET", path, session, NULL, &reply, &reply_length);
                sha256_buffer(reply != NULL ? reply : (const unsigned char *)"", reply_length, hash);
                snprintf(label, sizeof label, "download %s/%s: 200, %u bytes, hash matches", offer.mods[m].id, file->path,
                         (unsigned)file->size);
                check(label, status == 200 && reply_length == file->size && strcmp(hash, file->sha256) == 0);
                free(reply);
                total++;
            }
        }
        if (offer.mod_count > 0) {
            status = http_call(port, "GET", "/overrosa/v1/asset/0000000000000000000000000000000000000000000000000000000000000000",
                               session, NULL, &reply, &reply_length);
            check("an unknown hash gets 404", status == 404);
            free(reply);
            snprintf(path, sizeof path, "/overrosa/v1/asset/%s", offer.mods[0].files[0].sha256);
            status = http_call(port, "GET", path, "ffffffffffffffff", NULL, &reply, &reply_length);
            check("a file with a wrong session gets 403", status == 403);
            free(reply);
        }
        printf("PROBE files downloaded: %d\n", total);
    }
    offer_free(&offer);
    printf(failures == 0 ? "PROBE PASS\n" : "PROBE FAILED: %d checks\n", failures);
    WSACleanup();
    return failures != 0;
}
