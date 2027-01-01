/* The rules for the map files that the game reads: the block (.sbl), the building (.sbb) and the city (.sbc). The
 * readers of the game (src/game/block_mesh.c and src/game/buildings.c) keep the old data when a file breaks
 * these rules. The host and the pack tool use the checks here on the bytes of a file, so the author learns about
 * a bad file before the server offers it. The code works on memory only and needs no game file. Each check
 * returns NULL when the file is good, or a short text that says what is wrong.
 *
 * The checks are as strict as the readers, or stricter: a building must hold every cell that its size says. */
#ifndef SR_MAP_CHECK_H
#define SR_MAP_CHECK_H

#include <stddef.h>
#include <stdint.h>

/* A block: version 1, 2 or 1002 (1002 adds the chunks of docs/modular.md, S5b), a size from 1 to 16 cells in each axis, up to 1024 surfaces and 1024 boxes, finite
 * numbers, texture slots below 16. */
const char *map_check_block(const uint8_t *file, size_t size);

/* A building: version 6 to 10 or 1010 (1010 adds the chunks), a size up to 63 in each axis, up to 256 material names and 256 block names, and
 * every cell with block words that the block list of the file can hold. */
const char *map_check_building(const uint8_t *file, size_t size);

/* The city: version 6 or 1006 (1006 adds the chunks), up to 1024 intersections, 512 streets and 1024 buildings, the exact size of the file, each
 * street between two intersections of the list, each name with an end, each building turned 0 to 3 times. */
const char *map_check_city(const uint8_t *file, size_t size);

/* Say if a path ends with the letters of a map file: .sbl, .sbb or .sbc. */
int map_file_is(const char *path);

/* The records in a map file: the text of its chunk RECS, from malloc and with a final 0. A bad file, or a file with no such chunk, gives an empty
 * text. Return NULL with no memory. */
char *map_file_records(const char *path, const uint8_t *file, size_t size, size_t *length);

#endif /* SR_MAP_CHECK_H */
