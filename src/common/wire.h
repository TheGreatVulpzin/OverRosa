/* The two UDP packets of the handshake: the ring (server to client) and the answer (client to
 * server). The host and the client use the same code. See docs/protocol.md. The fields are little
 * endian. The code reads only from a buffer with a known length. */
#ifndef SR_WIRE_H
#define SR_WIRE_H

#include <stddef.h>
#include <stdint.h>

#define WIRE_TYPE_JOIN 2
#define WIRE_TYPE_RING 0x40
#define WIRE_TYPE_ANSWER 0x41
#define WIRE_RING_SIZE 21
#define WIRE_ANSWER_SIZE 22
#define WIRE_JOIN_SIZE 46
#define WIRE_API 1
#define WIRE_SESSION_SIZE 8

/* Ring flags and answer flags. */
#define WIRE_RING_HAS_MODS 1
#define WIRE_ANSWER_CAN_LOAD_MAPS 1

typedef struct WireRing {
    uint8_t api;
    uint8_t flags;
    uint32_t number;
    uint8_t session[WIRE_SESSION_SIZE];
    uint16_t http_port;
} WireRing;

typedef struct WireAnswer {
    uint8_t api;
    uint8_t client[3];
    uint8_t flags;
    uint32_t number;
    uint8_t session[WIRE_SESSION_SIZE];
} WireAnswer;

/* Say if a packet starts with the magic of the game and has a type byte. Return the type, or -1. */
int wire_type(const uint8_t *packet, size_t length);

void wire_ring_write(uint8_t out[WIRE_RING_SIZE], const WireRing *ring);

/* Read a ring. Return 1 only for a packet of at least WIRE_RING_SIZE bytes with the right type and an
 * api from 1 up. The bytes after the first WIRE_RING_SIZE are skipped, so a later api can add fields there. */
int wire_ring_read(const uint8_t *packet, size_t length, WireRing *ring);

void wire_answer_write(uint8_t out[WIRE_ANSWER_SIZE], const WireAnswer *answer);

/* The same for an answer: exactly WIRE_ANSWER_SIZE bytes, the right type, an api from 1 up. */
int wire_answer_read(const uint8_t *packet, size_t length, WireAnswer *answer);

#endif /* SR_WIRE_H */
