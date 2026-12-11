/* The vehicle types that the mods add (slice S4 of docs/modular.md). See vehicle_mods.c. */
#ifndef SR_VEHICLE_MODS_H
#define SR_VEHICLE_MODS_H

#include "vehicle_catalog.h"

/* Read the vehicle records of the active mods (the files of content/ with type=vehicle) and make an object type for each, after
 * the base types, from CONTENT_OBJECT_TYPES_BASE. The types of an earlier call go away first. A client passes 1: it reads the
 * shared fields only. Return the number of new vehicle types. */
int vehicle_mods_reload(int client);

/* The catalog of the last reload. */
const VehicleCatalog *vehicle_mods_catalog(void);

/* The object type of "<mod id>:<name>", or -1. */
int vehicle_mods_find(const char *mod, const char *name);

/* The same item source list that item_mods_reload reads: the files of items/ and of content/ of the active mods, mod by mod,
 * in the order of the offer. Return the number of sources written. */
int vehicle_mods_sources(ItemSource *sources, int max);

#endif /* SR_VEHICLE_MODS_H */
