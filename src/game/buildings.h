/* Building plans, type tables and city objects. */
#ifndef SR_BUILDINGS_H
#define SR_BUILDINGS_H

#include "sr_runtime.h"

#define BLD_PTR(T, field, b) ((T *)((uint8_t *)&g_city.field + (b) * 0x9dc))
#define BLD_INT(field, b) (*BLD_PTR(int, field, b))

int createcityobject(int type, const vec3 *pos, float angle);
int city_createelevator(const vec3 *pos);
void cityobject_addbox(int type, float x, float y, float z, float sx, float sy, float sz);
void setupcityobjecttypes(void);
void setupbuildingtypes(void);
void newspaper_load(void);
void building_load(const char *name, int header_only);
/* The chunks of the building that building_load read last (a file of version 11), or an empty record. */
const struct BuildingChunks *building_loaded_chunks(void);
void building_save(const char *name);
void building_setupbuild(void);
void building_setupfloorplannewer(void);
void building_rotatefloorplan(void);
int building_buildfloorplan(uint32_t area, int x, int y, int z,
                           int size_x, int size_z, int floors, int type);
/* The same, for a building that is the base of a team, or of no team (-1). */
int building_buildteamfloorplan(uint32_t area, int x, int y, int z, int size_x, int size_z, int floors, int type, int team);

#endif
