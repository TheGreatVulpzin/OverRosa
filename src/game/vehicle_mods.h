/* The vehicle types that the mods add (slice S4 of docs/modular.md). See vehicle_mods.c. */
#ifndef SR_VEHICLE_MODS_H
#define SR_VEHICLE_MODS_H

#include "vehicle_catalog.h"

/* Read the vehicle records of the active mods (type=vehicle) and make an object type for each, after
 * the base types, from CONTENT_OBJECT_TYPES_BASE. The types of an earlier call go away first. Return the number of new vehicle types. */
int vehicle_mods_reload(void);

/* The catalog of the last reload. */
const VehicleCatalog *vehicle_mods_catalog(void);

/* The record of a vehicle type, or NULL. A type of the base has a record only when a patch changed it, and its mod is "overrosa". */
const VehicleCatalogEntry *vehicle_mods_entry(int type);

/* The registry number of the model or of the texture that a vehicle type names, or -1 when it names none or the file is not
 * there. The draw code uses the model in place of the one that the game makes from the particles. */
int vehicle_mods_model(int type);
int vehicle_mods_texture(int type);

/* The registry numbers of the wheel model and the wheel texture of a vehicle type, or -1. */
int vehicle_mods_wheel_model(int type);
int vehicle_mods_wheel_texture(int type);

/* The types with the key "traffic" (server only: a client has no server keys). "pick" is any number the caller chose, for example a random number.
 * A type with traffic=10 comes ten times as often as a type with traffic=1. The answer is -1 when there is no such type. */
int vehicle_mods_traffic_count(void);
int vehicle_mods_traffic_type(int pick);

/* The object type of "<mod id>:<name>", or -1. */
int vehicle_mods_find(const char *mod, const char *name);

#endif /* SR_VEHICLE_MODS_H */
