/* A value that follows another value of the game: volume_by_distance=0m:1, 150m:0
 *
 * The key is <key>_by_<input>. Its value is a list of pairs, input:result, from the lowest input to the highest one. Between two pairs the result
 * goes in a straight line. Before the first pair and after the last one it stays the same. A new input is one row in mod_inputs.c, and every key
 * that uses this reader then takes it. The code has no dependency on the game.
 */
#ifndef SR_MOD_INPUTS_H
#define SR_MOD_INPUTS_H

#include <stddef.h>

#define MOD_PAIRS_MAX 8
#define MOD_PAIRS_EXPECTED "1 to 8 pairs input:result, such as 0m:1, 150m:0"

typedef enum ModInput {
    MOD_INPUT_DISTANCE, /* from the thing to the player, in meters */
    /* The next ones are of a thing, so a sound that plays one time does not follow them. */
    MOD_INPUT_RPM,   /* of the engine of a vehicle */
    MOD_INPUT_SPEED, /* in meters for each tick */
    MOD_INPUT_SLIP,  /* how much the tires of a vehicle slide, from 0 to 1 */
    MOD_INPUT_COUNT
} ModInput;

typedef struct ModPairs {
    int count; /* 0: no key, and the value does not follow the input */
    float in[MOD_PAIRS_MAX], out[MOD_PAIRS_MAX];
} ModPairs;

/* The pairs of each input for one key. */
typedef struct ModInputs {
    ModPairs by[MOD_INPUT_COUNT];
} ModInputs;

/* Read the pairs of the input "part". Each result is from "low" to "high". Return 1, or 0 with a text in "why". An empty "why" is a wrong value. */
int mod_inputs_read(ModInputs *inputs, const char *part, const char *value, double low, double high, char *why, size_t why_size);

/* The result for an input, or "none" with no pairs. */
float mod_pairs_at(const ModPairs *pairs, float input, float none);

#endif /* SR_MOD_INPUTS_H */
