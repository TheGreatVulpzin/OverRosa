/* The game packets of OverRosa slice S2 on the client: a sound of a mod and a screen widget that the server asks
 * for. See game_packets.c and docs/protocol.md. */
#ifndef CL_SETUP_GAME_PACKETS_H
#define CL_SETUP_GAME_PACKETS_H

#include <stdint.h>

/* What the reader did since the start, for the smoke tests and the debug view. */
typedef struct GamePacketStats {
    /* Every datagram with one of the S2 types. */
    uint32_t received;
    /* A packet that was not from the server, came with no session, broke the rules or named an empty number. */
    uint32_t ignored;
    uint32_t sounds;
    uint32_t widgets;
    /* A good packet above the budget of one second (part of "ignored"). */
    uint32_t over_budget;
    /* The packets WIRE_TYPE_STATE_ACK that the client sent, and the states that they confirm. */
    uint32_t acks_sent;
    uint32_t states_acked;
    int last_sound;
    int last_widget_kind;
    int last_widget_value;
} GamePacketStats;

/* Put the reader in front of the game: it takes the S2 packets out before the game reads a packet. */
void game_packets_install(void);

/* Draw the widgets that are still on time. Call it with the 2D layer ready. */
void game_packets_draw(void);

/* The number of widgets on the screen now. */
int game_packets_widget_count(void);

const GamePacketStats *game_packets_stats(void);

#endif /* CL_SETUP_GAME_PACKETS_H */
