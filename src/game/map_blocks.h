/* The copies of each block file on the map that is loaded. A section in the file of a block (data/block/<name>.sbl) has one place for each of them, and
 * so has the name block/<name> in the key "location" (common/map_place.h). */
#ifndef SR_MAP_BLOCKS_H
#define SR_MAP_BLOCKS_H

typedef struct MapBlock {
    int x, y, z;                /* the smallest cell, in cells of 4 meters */
    int size_x, size_y, size_z; /* after the turn */
    int turns;                  /* quarter turns of the file */
} MapBlock;

/* The copies of a block file, or NULL for none. The list stays good until map_blocks_clear. The first call for a map looks at each cell of it. */
const MapBlock *map_blocks_of(const char *name, int *count);

/* The map changed: forget the copies. */
void map_blocks_clear(void);

#endif /* SR_MAP_BLOCKS_H */
