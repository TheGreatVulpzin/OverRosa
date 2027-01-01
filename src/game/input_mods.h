/* The keys of the mods on the server (type=input, common/input_records.h).
 *
 * A client puts a key that goes down or up in the queue of its player actions, the one of the menus and the chat (Player.actions). The queue comes with
 * each packet of the inputs until the server has it, so no press gets lost, and it needs no packet of its own. The kind is the one of a menu, with a
 * number that no menu has: a server that does not know it leaves it out.
 */
#ifndef SR_INPUT_MODS_H
#define SR_INPUT_MODS_H

/* The menu number of a key of a mod. The value is the number of the input times 2, plus 1 for a key that goes down. */
#define MENU_INPUT 250
#define INPUT_VALUE(number, down) ((number) * 2 + ((down) != 0))

#ifdef SR_OVERROSA_TABLES

/* Read the inputs of the active mods, after the actions and the effects. No key is down then. Return their number. */
int input_mods_reload(void);
/* A value from the queue of a player. */
void input_mods_event(int player, int value);
/* Release the keys of the players that left. */
void input_mods_tick(void);

#else

static __inline int input_mods_reload(void) { return 0; }
static __inline void input_mods_event(int player, int value) { (void)player; (void)value; }
static __inline void input_mods_tick(void) {}

#endif

#endif /* SR_INPUT_MODS_H */
