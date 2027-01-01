/* What a tool needs to know about the files of a map: the buildings of the city, the size and the areas of a building file, and the chunks. The
 * readers of the game are in src/game/block_mesh.c and src/game/buildings.c. The code works on memory only and needs no game file. */
#ifndef SR_MAP_READ_H
#define SR_MAP_READ_H

#include "city_chunks.h"

#define MAP_FILE_NAME_SIZE 64
#define MAP_FILE_AREAS 16

typedef struct MapFileArea {
    int x, y, z;             /* in cells of 4 meters, before the turns of the building */
    int size_x, size_y, size_z; /* 0: the file has no such area. The height counts the floors over the first one */
} MapFileArea;

typedef struct MapFileBuilding {
    int size_x, size_z, floors;
    MapFileArea areas[MAP_FILE_AREAS];
    BuildingChunks chunks;
} MapFileBuilding;

typedef struct MapFilePlace {
    char name[MAP_FILE_NAME_SIZE];
    int x, z, turns;
} MapFilePlace;

typedef struct MapFileCity {
    int count;
    MapFilePlace buildings[CONTENT_CITY_BUILDINGS];
    CityChunks chunks;
} MapFileCity;

/* Return NULL, or a short text that says what is wrong with the file (map_check.h). */
const char *map_read_building(const uint8_t *file, size_t size, MapFileBuilding *out);
const char *map_read_city(const uint8_t *file, size_t size, MapFileCity *out);

#endif /* SR_MAP_READ_H */
