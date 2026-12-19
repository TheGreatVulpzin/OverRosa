/* The fuzzer of the host module (libFuzzer with AddressSanitizer). An input is a list of steps. Each
 * step is a join, an answer made from the last ring, a raw packet, or an HTTP request. The host
 * reads a tiny mod folder from memory. Build and run it with tools\overfuzz.ps1. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/host/host.h"

static const unsigned char png[16] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a, 1, 2, 3, 4, 5, 6, 7, 8};
static const char ini[] = "id=m\nname=M\nversion=1\nmin_api=1\n";

static void fs_list(void *context, const char *folder, void (*visit)(void *, const char *, int), void *user)
{
    (void)context;
    if (strcmp(folder, "mods") == 0)
        visit(user, "m", 1);
    else if (strcmp(folder, "mods/m") == 0) {
        visit(user, "mod.ini", 0);
        visit(user, "texture", 1);
    } else if (strcmp(folder, "mods/m/texture") == 0)
        visit(user, "desert01.png", 0);
}

static unsigned char *fs_read(void *context, const char *path, size_t max, size_t *size)
{
    const void *source = NULL;
    size_t length = 0;
    unsigned char *copy;

    (void)context;
    if (strcmp(path, "mods/m/mod.ini") == 0) {
        source = ini;
        length = sizeof ini - 1;
    } else if (strcmp(path, "mods/m/texture/desert01.png") == 0) {
        source = png;
        length = sizeof png;
    }
    if (source == NULL || length > max)
        return NULL;
    copy = malloc(length + 1);
    memcpy(copy, source, length);
    *size = length;
    return copy;
}

static const HostFs fs = {NULL, fs_list, fs_read};

static void random_bytes(void *user, uint8_t *out, size_t count)
{
    uint8_t *counter = user;
    size_t i;

    for (i = 0; i < count; i++)
        out[i] = (uint8_t)(++*counter * 73u + 5u);
}

static HostDecision policy(void *user, const HostClient *client, char reason[HOST_REASON_SIZE])
{
    const uint8_t *mode = user;

    (void)client;
    snprintf(reason, HOST_REASON_SIZE, "no");
    return (HostDecision)(*mode & 3);
}

typedef struct Cursor {
    const uint8_t *at;
    const uint8_t *end;
} Cursor;

static uint8_t next_byte(Cursor *c)
{
    return c->at < c->end ? *c->at++ : 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const char *const methods[] = {"GET", "POST", "PUT", NULL};
    static const char *const paths[] = {"/overrosa/v1/offer", "/overrosa/v1/asset/", "/", "/overrosa/v1/asset/zz"};
    Cursor cursor = {data, data + size};
    uint8_t counter = 0, mode;
    HostConfig config;
    Host *host;
    WireRing ring;
    char session[17] = "0000000000000000";
    uint64_t now = 0;
    int steps;

    if (size < 2)
        return 0;
    mode = next_byte(&cursor);
    memset(&config, 0, sizeof config);
    config.fs = &fs;
    config.root = "mods";
    config.http_port = 80;
    config.limits = offer_default_limits();
    config.policy = (mode & 4) ? policy : NULL;
    config.policy_user = &mode;
    config.random = random_bytes;
    config.random_user = &counter;
    host = host_create(&config);
    if (host == NULL)
        return 0;
    memset(&ring, 0, sizeof ring);
    for (steps = 0; steps < 200 && cursor.at < cursor.end; steps++) {
        uint8_t op = next_byte(&cursor);
        HostAddress from;
        HostReply reply;

        memset(&from, 0, sizeof from);
        from.ip_length = (op & 0x40) ? 16 : 4;
        from.ip[0] = (uint8_t)(op >> 4 & 3);
        from.port = next_byte(&cursor);
        now += (uint64_t)next_byte(&cursor) * (op & 0x20 ? 5000 : 40);
        switch (op & 3) {
        case 0: {
            uint8_t join[WIRE_JOIN_SIZE] = {'7', 'D', 'F', 'P', WIRE_TYPE_JOIN};

            if (host_on_packet(host, &from, join, sizeof join, now, &reply) == HOST_PACKET_HOST &&
                wire_ring_read(reply.data, reply.length, &ring)) {
                static const char digits[] = "0123456789abcdef";
                int i;

                for (i = 0; i < 8; i++) {
                    session[i * 2] = digits[ring.session[i] >> 4];
                    session[i * 2 + 1] = digits[ring.session[i] & 15];
                }
            }
            break;
        }
        case 1: {
            WireAnswer answer;
            uint8_t packet[WIRE_ANSWER_SIZE];

            memset(&answer, 0, sizeof answer);
            answer.wire_api = 1 + (op >> 7);
            answer.flags = next_byte(&cursor);
            answer.number = ring.number ^ (op & 0x10 ? 1u : 0u);
            memcpy(answer.session, ring.session, WIRE_SESSION_SIZE);
            wire_answer_write(packet, sizeof packet, &answer);
            host_on_packet(host, &from, packet, sizeof packet, now, &reply);
            break;
        }
        case 2: {
            uint8_t packet[64];
            size_t length = next_byte(&cursor) % sizeof packet, i;

            for (i = 0; i < length; i++)
                packet[i] = next_byte(&cursor);
            if (length >= 4 && (op & 0x10))
                memcpy(packet, "7DFP", 4);
            host_on_packet(host, &from, packet, length, now, &reply);
            break;
        }
        default: {
            HostHttpRequest request;
            HostHttpReply http;
            size_t length = (size_t)(cursor.end - cursor.at);
            char path[128];

            memset(&request, 0, sizeof request);
            request.method = methods[next_byte(&cursor) % 4];
            snprintf(path, sizeof path, "%s%s", paths[(op >> 2) % 4],
                     (op & 0x10) ? "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" : "");
            request.path = path;
            request.session = (op & 0x08) ? session : NULL;
            request.body = cursor.at;
            request.body_length = length > 300 ? 300 : length;
            request.from = from;
            host_http(host, &request, now, &http);
            free(http.body);
            cursor.at += request.body_length;
            break;
        }
        }
    }
    host_destroy(host);
    return 0;
}
