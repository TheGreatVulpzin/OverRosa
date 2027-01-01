/* The keys and the mouse buttons that a player can give to an action, with their names.
 *
 * The code of a key is its SDL scancode: the place of the key on the keyboard, not its letter. The names here are the ones of a US keyboard, so a
 * mod and a file of choices mean the same key on every PC. The menu shows the letter of the layout of the player (input/bindings.c).
 *
 * Escape and the keys F1 to F12 have a fixed use, so they have no name here. The code has no dependency on the game.
 */
#ifndef SR_KEY_CODES_H
#define SR_KEY_CODES_H

#include <stddef.h>

/* From KEY_CODE_MOUSE on, a code is a mouse button: the number is the bit of the SDL button mask. */
enum { KEY_CODE_NONE = 0, KEY_CODE_FIRST = 4, KEY_CODE_LIMIT = 323, KEY_CODE_MOUSE = 1000, KEY_CODE_MOUSE_BUTTONS = 5, KEY_CODE_NAME_SIZE = 24 };

/* Say if a player can give the key or the button to an action. */
int key_code_valid(int code);

/* The name of a key that has no sign of its own ("Page Up"), of the keypad or of a mouse button, or NULL. */
const char *key_code_word(int code);

/* The name of any code ("H", "Page Up", "Mouse 4"). A key with no name gives its number ("Key 100"). KEY_CODE_NONE gives an empty text. */
void key_code_name(int code, char *out, size_t size);

/* The code of a name (no case), or KEY_CODE_NONE. */
int key_code_read(const char *name);

#endif /* SR_KEY_CODES_H */
