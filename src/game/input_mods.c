/* The keys of the mods on the server. See input_mods.h. */
#include "input_mods.h"

#ifdef SR_OVERROSA_TABLES

#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "effect_mods.h"
#include "input_records.h"
#include "mod_files.h"
#include "sr_runtime.h"

#define PLAYERS 256
#define HELD_MAX 32 /* the keys that one player holds down at a time */

/* A record with its names as numbers. A name that leads to nothing is negative. */
typedef struct Input {
    int used;
    Condition condition;
    int press_action, release_action;
    int press_effect, release_effect;
} Input;

/* A key that is down. The press worked. */
typedef struct Held {
    int number;
    ActionSelf self; /* the release acts on the same thing, also when the player got out of the vehicle */
} Held;

static InputCatalog catalog;
static Input *inputs;
static Held held[PLAYERS][HELD_MAX];
static int held_count[PLAYERS];

int input_mods_reload(void)
{
    size_t length;
    const char *text = mod_files_records(&length);
    int i;

    input_catalog_build(&catalog, text, length);
    free(inputs);
    inputs = calloc((size_t)catalog.count + 1, sizeof *inputs);
    for (i = 0; inputs != NULL && i < catalog.count; i++) {
        const InputEntry *entry = input_catalog_entry(&catalog, i);
        const InputRecord *r;

        if (entry == NULL)
            continue;
        r = &entry->record;
        inputs[i].used = 1;
        condition_read(r->condition, &inputs[i].condition, NULL, 0);
        condition_find_names(&inputs[i].condition, entry->mod, actions_condition_name);
        inputs[i].press_action = actions_find(entry->mod, r->press_action);
        inputs[i].release_action = actions_find(entry->mod, r->release_action);
        inputs[i].press_effect = effect_mods_find(entry->mod, r->press_effect);
        inputs[i].release_effect = effect_mods_find(entry->mod, r->release_effect);
    }
    memset(held_count, 0, sizeof held_count);
    return catalog.count;
}

/* Take a key out of the list first: its action can run a long chain. */
static void release(int player, int place)
{
    const Held key = held[player][place];
    const Input *input = &inputs[key.number];

    held[player][place] = held[player][--held_count[player]];
    actions_input_event(player, &key.self, NULL, input->release_action, input->release_effect);
}

void input_mods_event(int player, int value)
{
    const int number = value >> 1;
    Held key;
    int i;

    if (!sr_server || inputs == NULL || (unsigned)player >= PLAYERS || value < 0 || number >= catalog.count || !inputs[number].used)
        return;
    /* A second press with no release between them means that the release got lost with an old round. */
    for (i = 0; i < held_count[player]; i++)
        if (held[player][i].number == number) {
            release(player, i);
            break;
        }
    if ((value & 1) == 0 || held_count[player] == HELD_MAX)
        return;
    key.number = number;
    key.self = actions_input_self(player);
    if (actions_input_event(player, &key.self, &inputs[number].condition, inputs[number].press_action, inputs[number].press_effect))
        held[player][held_count[player]++] = key;
}

void input_mods_tick(void)
{
    int player;

    for (player = 0; player < PLAYERS; player++)
        while (held_count[player] > 0 && sr_players[player].active == 0)
            release(player, held_count[player] - 1);
}

#endif
