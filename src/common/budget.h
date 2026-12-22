/* A token bucket for the game packets of a server (WIRE_..._PER_SECOND). The bucket fills at "rate" packets a second up to "burst", so a server
 * can send a burst (all the states of a client that just joined) and the average stays at the rate. The host and the client use the same code,
 * so both sides agree on what a packet costs. */
#ifndef COMMON_BUDGET_H
#define COMMON_BUDGET_H

#include <stdint.h>

typedef struct Budget {
    uint32_t milli; /* the tokens in thousandths */
    uint64_t last_ms;
    int started;
} Budget;

/* Take one packet. Return 0 when the bucket has less than one token. A clock that goes back adds nothing. The bucket starts full. */
static inline int budget_bucket_take(Budget *bucket, uint64_t now_ms, unsigned rate, unsigned burst)
{
    const uint64_t cap = (uint64_t)burst * 1000u;
    uint64_t tokens;

    if (!bucket->started) {
        bucket->started = 1;
        bucket->milli = (uint32_t)cap;
        bucket->last_ms = now_ms;
    }
    if (now_ms > bucket->last_ms) {
        /* The elapsed milliseconds times the rate are thousandths of a token. */
        tokens = bucket->milli + (now_ms - bucket->last_ms) * rate;
        bucket->milli = (uint32_t)(tokens > cap ? cap : tokens);
    }
    bucket->last_ms = now_ms;
    if (bucket->milli < 1000u)
        return 0;
    bucket->milli -= 1000u;
    return 1;
}

#endif
