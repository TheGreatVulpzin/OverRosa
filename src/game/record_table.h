/* The table of the records of a type that the game has too: the locations, the spawn points and the teams.
 *
 * An entry starts with the id of its mod, char mod[MOD_NAME_SIZE], and the record comes after it. A thing of the game that no patch changed gets its
 * record from the text of the game (common/game_records.h). */
#ifndef SR_RECORD_TABLE_H
#define SR_RECORD_TABLE_H

#include "mod_records.h"

/* Read the records of the game and of the active mods. "changed" gets 1 for each thing of the game that a patch changed. Return the records of the
 * game with no patch, in the order of their numbers, from malloc, or NULL. */
char *record_table_read(ModTable *table, size_t entry_size, unsigned char *changed);
/* The record with a number, or NULL. "mod" may be NULL. */
const char *record_table_at(const ModTable *table, int number, const char **mod);

#endif /* SR_RECORD_TABLE_H */
