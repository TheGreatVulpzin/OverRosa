/* The files of records of the active mods, as the readers of the game need them. The items, the bullets, the vehicles, the bodies and the effects
 * all read the same list, so the server and the client give the same number to the same record. */
#ifndef SR_MOD_FILES_H
#define SR_MOD_FILES_H

#include "asset_core.h"
#include "mod_records.h"

/* The most files of content/ of all the active mods. */
#define MOD_FILES_MAX (ASSET_MAX_MODS * 64)

/* The files of content/ of the active mods, mod by mod, in the order of the offer. Return the number of files, and set "sources" to the list. */
int mod_files(const ModSource **sources);

/* A ModReadFn for the list. */
int mod_file_read(void *context, const char *file, char *buffer, size_t size);

/* The number that a registry (ASSET_KIND_MODEL and so on) holds for a file name of a record, or -1. */
int mod_file_number(int kind, const char *mod, const char *name);

#endif /* SR_MOD_FILES_H */
