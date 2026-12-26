/* The records file of a host (mod_build.h): one text with the records of all the mods, for every client of the server. */
#ifndef SR_HOST_RECORDS_H
#define SR_HOST_RECORDS_H

#include "host_catalog.h"

/* Make catalog->records from the files of content/ of the mods, in the order of the catalog, with the hash of the text of the clients. What the build
 * leaves out is an issue of the catalog, and what it only tells is a warning. host_catalog_scan calls it. */
void host_records_build(HostCatalog *catalog, const HostFs *fs, const HostChoices *choices);

#endif /* SR_HOST_RECORDS_H */
