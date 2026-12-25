/* The names in the records of the mods that lead to nothing: a file, an effect, a bullet or an item that is not there.
 *
 * Such a name is not an error. The game shows its own look in that place, and the mod works. But the author of the mod wants to know it, so
 * the check writes a warning in the catalog. The pack tool shows it on the PC of the author, and a server shows it in its log. */
#ifndef SR_HOST_REFS_H
#define SR_HOST_REFS_H

#include "host_catalog.h"

/* Read the records file of "catalog" and add a warning for each name that leads to nothing. The mods stay in the catalog. */
void host_refs_check(HostCatalog *catalog);

#endif /* SR_HOST_REFS_H */
