/* The names in the records of the mods that lead to nothing: a sound, a picture, a model or an effect that is not there.
 *
 * Such a name is not an error. The game shows its own look in that place, and the mod works. But the author of the mod wants to know it, so
 * the check writes a warning in the catalog. The pack tool shows it on the PC of the author, and a server shows it in its log. */
#ifndef SR_HOST_REFS_H
#define SR_HOST_REFS_H

#include "host_catalog.h"

/* Read the records of the mods of "catalog" and add a warning for each name that leads to nothing. "fs" and "root" are the ones that made the
 * catalog. The mods stay in the catalog. */
void host_refs_check(HostCatalog *catalog, const HostFs *fs, const char *root);

#endif /* SR_HOST_REFS_H */
