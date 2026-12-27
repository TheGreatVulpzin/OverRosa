/* The records of the active mods, as the readers of the game need them. The items, the bullets, the vehicles, the bodies and the effects all read the
 * same text, the records file (mod_build.h), so the server and the client have the same number for the same record. */
#ifndef SR_MOD_FILES_H
#define SR_MOD_FILES_H

#include "asset_core.h"
#include "mod_build.h"

/* The records file. In a session it is the one of the server, from the cache. Else the game makes it from the local mods, with the keys of the server
 * and with the values of overrosa/mod_options.ini.
 * The text stays until the mods change. Return an empty text (length 0) with no record. */
const char *mod_files_records(size_t *length);

/* What the build of the local mods told, or NULL in a session. */
const ModBuild *mod_files_build(void);

/* The number that a registry (ASSET_KIND_MODEL and so on) holds for a file name of a record, or -1. */
int mod_file_number(int kind, const char *mod, const char *name);

#endif /* SR_MOD_FILES_H */
