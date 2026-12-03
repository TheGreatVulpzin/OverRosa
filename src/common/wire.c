/* The ring and the answer of the handshake. */
#include "wire.h"

#include <string.h>

static const uint8_t magic[4] = {'7', 'D', 'F', 'P'};

static void put32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

static uint32_t get32(const uint8_t *in)
{
    return (uint32_t)in[0] | (uint32_t)in[1] << 8 | (uint32_t)in[2] << 16 | (uint32_t)in[3] << 24;
}

int wire_type(const uint8_t *packet, size_t length)
{
    if (length < 5 || memcmp(packet, magic, sizeof magic) != 0)
        return -1;
    return packet[4];
}

void wire_ring_write(uint8_t out[WIRE_RING_SIZE], const WireRing *ring)
{
    memcpy(out, magic, sizeof magic);
    out[4] = WIRE_TYPE_RING;
    out[5] = ring->api;
    out[6] = ring->flags;
    put32(out + 7, ring->number);
    memcpy(out + 11, ring->session, WIRE_SESSION_SIZE);
    out[19] = (uint8_t)ring->http_port;
    out[20] = (uint8_t)(ring->http_port >> 8);
}

int wire_ring_read(const uint8_t *packet, size_t length, WireRing *ring)
{
    /* A ring of a later api can be longer: the reader takes the first fields and skips the rest. */
    if (length < WIRE_RING_SIZE || wire_type(packet, length) != WIRE_TYPE_RING || packet[5] < 1)
        return 0;
    ring->api = packet[5];
    ring->flags = packet[6];
    ring->number = get32(packet + 7);
    memcpy(ring->session, packet + 11, WIRE_SESSION_SIZE);
    ring->http_port = (uint16_t)(packet[19] | packet[20] << 8);
    return 1;
}

void wire_answer_write(uint8_t out[WIRE_ANSWER_SIZE], const WireAnswer *answer)
{
    memcpy(out, magic, sizeof magic);
    out[4] = WIRE_TYPE_ANSWER;
    out[5] = answer->api;
    memcpy(out + 6, answer->client, 3);
    out[9] = answer->flags;
    put32(out + 10, answer->number);
    memcpy(out + 14, answer->session, WIRE_SESSION_SIZE);
}

int wire_answer_read(const uint8_t *packet, size_t length, WireAnswer *answer)
{
    if (length != WIRE_ANSWER_SIZE || wire_type(packet, length) != WIRE_TYPE_ANSWER || packet[5] < 1)
        return 0;
    answer->api = packet[5];
    memcpy(answer->client, packet + 6, 3);
    answer->flags = packet[9];
    answer->number = get32(packet + 10);
    memcpy(answer->session, packet + 14, WIRE_SESSION_SIZE);
    return 1;
}
