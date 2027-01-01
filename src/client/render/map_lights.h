/* The lights that stand on the map with no thing (type=light, common/map_records.h). A light of a block has a place for each copy of the block, so one
 * record can have thousands of places. Take WORLD_LOCK_FX before a call. */
#ifndef CL_RENDER_MAP_LIGHTS_H
#define CL_RENDER_MAP_LIGHTS_H

#include "map_places.h"

#define MAP_LIGHTS_MAX 65536

typedef struct MapLight {
    const LightRecord *record;
    int number;   /* of the record */
    float chance; /* 0 to 1: its part of the delay. It comes from the place, so all players see the same one */
    vec3 pos;
    vec3 beam;    /* the direction of a light with cone_angle */
    MapPlace box; /* where the light ends, for a record with inside_only. A kind other than MAP_PLACE_BOX is no limit */
} MapLight;

/* The lights of one square of the map. They stand side by side in map_lights, and the ball holds the range of each one. */
typedef struct MapLightCell {
    int first, count;
    vec3 middle;
    float radius;
} MapLightCell;

extern MapLight *map_lights;
extern int map_light_count;
extern MapLightCell *map_light_cells;
extern int map_light_cell_count;

/* Read the records again. Call it after the places of the map. */
void map_lights_reload(void);

/* Find the places on a new map, and the lights that are on. */
void map_lights_tick(void);

/* 1 when the light is on in this tick. */
int map_light_is_on(const MapLight *light);

#endif /* CL_RENDER_MAP_LIGHTS_H */
