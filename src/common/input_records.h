/* The records of the keys of the mods: the sections of content/<file>.ini with type=input.
 *
 * An input is an action that the player starts with a key. The record gives the key at the start, and the player can change it in the menu Mod
 * Keybindings. The client sends only which input went down or up, never the key. The server looks at the condition and runs the action
 * (src/game/input_mods.h). So a client gets the title and the key, and the other keys stay on the server.
 *
 * A text can show the key that the player has now: {input.siren}, or {input.demo.lights:siren} for an input of another mod.
 *
 * The code has no dependency on the game.
 */
#ifndef SR_INPUT_RECORDS_H
#define SR_INPUT_RECORDS_H

#include "key_codes.h"
#include "mod_condition.h"
#include "mod_records.h"

#define INPUT_MAX 1024 /* of all the mods together */

typedef struct InputRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE];
    int key; /* a key code, or KEY_CODE_NONE: the player chooses one */
    char condition[CONDITION_SIZE];
    char press_action[MOD_REF_SIZE], release_action[MOD_REF_SIZE];
    char press_effect[MOD_REF_SIZE], release_effect[MOD_REF_SIZE];
} InputRecord;

typedef struct InputEntry {
    char mod[MOD_NAME_SIZE];
    InputRecord record;
} InputEntry;

/* The number of an input is its place, on the server, on the client and in the queue of the actions of a player. */
typedef struct InputCatalog {
    int count; /* one more than the last place with a record. An entry with an empty "mod" holds nothing */
    int room;
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    InputEntry *entries; /* it grows with the records. NULL when no mod has an input */
} InputCatalog;

extern const ModType mod_type_input;

/* Drop the entries and read a records file. The first call needs a catalog with only zeros. Return "count". */
int input_catalog_build(InputCatalog *catalog, const char *text, size_t length);
const InputEntry *input_catalog_entry(const InputCatalog *catalog, int number);

/* ---- the marks in a text ---- */

/* The next mark of a text: put its name in "name" and move "at" past it. Return 0 when there is no other one. */
int input_mark_next(const char **at, char *name, size_t size);

/* Give each mark with no id the id of the mod that wrote the text. Return 0 when "out" has no room. */
int input_marks_add_mod(const char *text, const char *mod, char *out, size_t size);

/* The name of the key of an input. "ref" can have the id of a mod. */
typedef const char *(*InputKeyName)(void *user, const char *ref);

/* Write a text with the name of a key in place of each mark. A text that is too long is cut. */
void input_marks_fill(char *out, size_t size, const char *text, InputKeyName key_name, void *user);

#endif /* SR_INPUT_RECORDS_H */
