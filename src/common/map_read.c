/* The files of a map for a tool. See map_read.h. */
#include "map_read.h"

#include <string.h>

#include "map_check.h"

enum { HEAD = 4 + 64, CELL_BASE = 7 * 4 + 32, TILES = 0x100000, CROSSING = 12, STREET = 52, PLACED = 80 };

static int number_at(const uint8_t *at)
{
    return (int)((uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24);
}

/* The bytes of one cell. Version 7 adds one number, and version 10 adds two. */
static size_t cell_size(int version)
{
    return CELL_BASE + (version > 6 ? 4u : 0u) + (version > 9 ? 8u : 0u);
}

const char *map_read_building(const uint8_t *file, size_t size, MapFileBuilding *out)
{
    const char *problem = map_check_building(file, size);
    const uint8_t *at;
    int version, i;

    memset(out, 0, sizeof *out);
    if (problem != NULL)
        return problem;
    /* The check walked over the whole file, so each number here is inside it. */
    version = number_at(file);
    out->size_x = number_at(file + HEAD);
    out->size_z = number_at(file + HEAD + 4);
    out->floors = number_at(file + HEAD + 8);
    at = file + HEAD + 12;
    at += 4 + (size_t)number_at(at) * MAP_FILE_NAME_SIZE;
    at += 4 + (size_t)number_at(at) * MAP_FILE_NAME_SIZE;
    at += (size_t)out->floors * (size_t)(out->size_x + 1) * (size_t)(out->size_z + 1) * cell_size(version);
    if (version > 8) {
        for (i = 0; i < MAP_FILE_AREAS; i++, at += 24) {
            MapFileArea *a = &out->areas[i];

            a->x = number_at(at);
            a->y = number_at(at + 4);
            a->z = number_at(at + 8);
            a->size_x = number_at(at + 12);
            a->size_y = number_at(at + 16);
            a->size_z = number_at(at + 20);
        }
    }
    if (version == BUILDING_FILE_VERSION_CHUNKS)
        building_chunks_read(at, size - (size_t)(at - file), &out->chunks);
    return NULL;
}

const char *map_read_city(const uint8_t *file, size_t size, MapFileCity *out)
{
    const char *problem = map_check_city(file, size);
    const uint8_t *at;
    int i;

    memset(out, 0, sizeof *out);
    if (problem != NULL)
        return problem;
    at = file + 4;
    at += 4 + (size_t)number_at(at) * CROSSING;
    at += 4 + (size_t)number_at(at) * STREET;
    at += TILES;
    out->count = number_at(at);
    at += 4;
    for (i = 0; i < out->count; i++, at += PLACED) {
        MapFilePlace *p = &out->buildings[i];

        /* The check found the end of the name. */
        memcpy(p->name, at, sizeof p->name);
        p->x = number_at(at + 64);
        p->z = number_at(at + 72);
        p->turns = number_at(at + 76);
    }
    if (number_at(file) == CITY_FILE_VERSION_CHUNKS)
        city_chunks_read(at, size - (size_t)(at - file), (uint32_t)out->count, &out->chunks);
    return NULL;
}
