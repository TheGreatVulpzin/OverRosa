/* The files of records of the mods of a host (content/), in the order that the client uses. The catalogs of every type of record come from this
 * list, so the numbers are the same on both sides. */
#ifndef SR_HOST_SOURCES_H
#define SR_HOST_SOURCES_H

#include "host_catalog.h"
#include "mod_records.h"

/* Make the list of the files, mod by mod. The caller frees "sources", which is NULL when the memory is missing. Return the number of files. */
int host_sources(const HostCatalog *catalog, const char *root, ModSource **sources);

/* A ModReadFn. "context" is the HostFs. */
int host_sources_read(void *context, const char *file, char *buffer, size_t size);

#endif /* SR_HOST_SOURCES_H */
