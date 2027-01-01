/* The keys of the mods on the client (type=input, common/input_records.h).
 *
 * The client sends which input goes down or up, and the server does the rest (src/game/input_mods.h). The keys that the player chose are in
 * overrosa/keybindings.ini, one section for each mod:
 *
 *   [demo.lights]
 *   siren=G
 *
 * A choice belongs to the mod, so it counts on every server with that mod. A choice for a mod that is not here now stays in the file.
 */
#ifndef CL_INPUT_MOD_KEYBINDINGS_H
#define CL_INPUT_MOD_KEYBINDINGS_H

#include <stddef.h>

/* What a text shows for an input with no key. */
#define TEXT_NOT_BOUND "Not Bound"

/* Read the inputs of the active mods, and one time the choices of the player. */
void mod_keybindings_reload(void);

/* The inputs, from 0 with no gap, in the order of the mods. */
int mod_keybindings_count(void);
const char *mod_keybinding_mod(int place);
const char *mod_keybinding_title(int place);
/* The code of the key (common/key_codes.h), or KEY_CODE_NONE. */
int mod_keybinding_code(int place);
void mod_keybinding_set(int place, int code);
/* Give the inputs that are here now their start keys again. */
void mod_keybindings_reset(void);
/* Write the file when a choice changed. */
void mod_keybindings_save(void);

/* Send the keys that went down or up since the last tick. While "is_blocked" is 1, such as in a menu or in the chat, every key is up. */
void mod_keybindings_tick(int player, int is_blocked);

/* Write a text of the mod "mod" with the name of the key in place of each mark {input.<name>}. */
void mod_keybindings_text(char *out, size_t size, const char *text, const char *mod);

#endif /* CL_INPUT_MOD_KEYBINDINGS_H */
