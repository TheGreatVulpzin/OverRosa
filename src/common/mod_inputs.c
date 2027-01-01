/* A value that follows another value. See mod_inputs.h. */
#include "mod_inputs.h"

#include <string.h>

#include "mod_keys.h"
#include "mod_message.h"

typedef struct Input {
    const char *name;
    ModUnit unit;
    double min, max;
} Input;

/* The order of ModInput. */
static const Input inputs_of_game[MOD_INPUT_COUNT] = {
    {"distance", MOD_UNIT_LENGTH, 0, 8192},
    {"rpm", MOD_UNIT_NONE, 0, 8191},
    {"speed", MOD_UNIT_SPEED, 0, 1000.0 / 60.0},
    {"slip", MOD_UNIT_NONE, 0, 1},
};

static int find_input(const char *name)
{
    int i;

    for (i = 0; i < MOD_INPUT_COUNT; i++)
        if (mod_name_equal(inputs_of_game[i].name, name))
            return i;
    return -1;
}

static int input_error(const char *name, char *why, size_t why_size)
{
    const char *names[MOD_INPUT_COUNT];
    char expected[MESSAGE_SIZE];
    int i;

    for (i = 0; i < MOD_INPUT_COUNT; i++)
        names[i] = inputs_of_game[i].name;
    message_list(expected, sizeof expected, names, MOD_INPUT_COUNT);
    message_invalid(why, why_size, "input", name, expected);
    return 0;
}

int mod_inputs_read(ModInputs *inputs, const char *part, const char *value, double low, double high, char *why, size_t why_size)
{
    const int input = find_input(part);
    char one[MOD_REF_SIZE], *dots;
    ModPairs pairs = {0};
    double in, out;

    if (input < 0)
        return input_error(part, why, why_size);
    while (mod_list_next(&value, one, sizeof one)) {
        const Input *row = &inputs_of_game[input];
        const char *result;

        dots = strchr(one, ':');
        if (dots == NULL || pairs.count == MOD_PAIRS_MAX)
            return 0;
        *dots = 0;
        for (result = dots + 1; *result == ' '; result++)
            ;
        while (dots > one && dots[-1] == ' ')
            *--dots = 0;
        if (!mod_read_number(one, row->unit, row->min, row->max, &in) || !mod_read_number(result, MOD_UNIT_NONE, low, high, &out))
            return 0;
        if (pairs.count > 0 && in <= pairs.in[pairs.count - 1])
            return 0;
        pairs.in[pairs.count] = (float)in;
        pairs.out[pairs.count++] = (float)out;
    }
    if (pairs.count == 0)
        return 0;
    inputs->by[input] = pairs;
    return 1;
}

float mod_pairs_at(const ModPairs *pairs, float input, float none)
{
    int i;

    if (pairs->count == 0)
        return none;
    if (!(input > pairs->in[0]))
        return pairs->out[0];
    for (i = 1; i < pairs->count; i++)
        if (input < pairs->in[i])
            return pairs->out[i - 1] + (pairs->out[i] - pairs->out[i - 1]) * (input - pairs->in[i - 1]) / (pairs->in[i] - pairs->in[i - 1]);
    return pairs->out[pairs->count - 1];
}
