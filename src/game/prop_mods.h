/* The props that the mods add (type=prop): each record makes an object type from CONTENT_PROP_TYPES_BASE. The physics of a prop is in props.h. */
#ifndef SR_PROP_MODS_H
#define SR_PROP_MODS_H

#include "prop_catalog.h"

/* Read the records of the active mods and make their object types. The types of an earlier call go away first. Return the number of types. */
int prop_mods_reload(void);

const PropCatalog *prop_mods_catalog(void);

/* The record of an object type, or NULL for a type that is no prop. */
const PropRecord *prop_mods_record(int type);

/* The registry number of the model, of the texture or of the model of an open chest of a type, or -1. */
int prop_mods_model(int type);
int prop_mods_texture(int type);
int prop_mods_open_model(int type);

/* The object type of "<mod id>:<name>", a vehicle or a prop, or -1. */
int object_mods_find(const char *mod, const char *name);
/* The same for a name in a record of the mod "mod". */
int object_mods_resolve(const char *mod, const char *ref);

#endif /* SR_PROP_MODS_H */
