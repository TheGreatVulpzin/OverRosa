/* The things of the game as records: the items, the bullets and the vehicles, each with the values that the game gives it.
 *
 * A record of a mod can start from one of them (parent=overrosa:ak47), and a patch can change one (patch=overrosa:ak47). The game itself keeps its
 * own tables (item_types.c, bullets.c, vehicle_types.c). A record here goes into them only when a patch changed it, with the same number. */
#ifndef SR_GAME_RECORDS_H
#define SR_GAME_RECORDS_H

#include <stddef.h>

/* The text, in the form of a file of content/. */
const char *game_records(size_t *length);

#endif /* SR_GAME_RECORDS_H */
