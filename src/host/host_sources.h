/* The record files of the mods of a host (items/ and content/), in the order that the client uses. The catalogs of the items, the vehicles and the
 * bodies are built from this list, so the numbers are the same on both sides. */
#ifndef SR_HOST_SOURCES_H
#define SR_HOST_SOURCES_H

#include "host_catalog.h"
#include "item_catalog.h"

/* Add the files of one folder of every mod to "sources", mod by mod, from the place "used". "content" is 1 for the folder content/. With "sources"
 * NULL the call only counts. Return the new number of files, at most "max". */
int host_sources_add(const HostCatalog *catalog, const char *root, const char *folder, int content, ItemSource *sources, int used, int max);

/* An ItemReadFn. "context" is the HostFs. */
int host_sources_read(void *context, const char *file, char *buffer, size_t size);

#endif /* SR_HOST_SOURCES_H */
