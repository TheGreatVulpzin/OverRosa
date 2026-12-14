/* The type numbers of the items and the vehicles of the mods of a host (slices S3 to S5 of docs/modular.md).
 *
 * A server that does not use the game code of OverRosa needs these numbers to create an item or an object of a mod: the
 * client gives the same numbers to the same records, because both build the catalogs from the same files in the same order.
 * The module needs no game file. It reads the files of the records through a HostFs, so a test program can give it a fake
 * disk. A server that uses it adds item_catalog.c, item_records.c, vehicle_catalog.c, vehicle_records.c and content_file.c
 * of src/common to its build. The records are world rules, so every client that joined has the mods that hold them and the
 * numbers do not depend on one client. */
#ifndef SR_HOST_CONTENT_H
#define SR_HOST_CONTENT_H

#include "host_catalog.h"

typedef struct HostContent HostContent;

/* Build the catalogs from the mods of "catalog" (the order of the catalog is the order of the offer). "fs" and "root" are
 * the ones that made the catalog. Return NULL when the memory is missing. A bad record is not an error: it takes no number,
 * and host_content_issues counts it. */
HostContent *host_content_build(const HostCatalog *catalog, const HostFs *fs, const char *root);

/* The item type number of the key "<mod id>:<name>", or -1. The number is the one that the game uses in its item table and
 * in the packets of the items. */
int host_content_item(const HostContent *content, const char *key);

/* The object type number of a vehicle or a body of the key "<mod id>:<name>", or -1. A server gives it to createobject. */
int host_content_vehicle(const HostContent *content, const char *key);

/* How many records of each kind have a number, and how many files had a bad record or a repeated name. */
int host_content_item_count(const HostContent *content);
int host_content_vehicle_count(const HostContent *content);
int host_content_issues(const HostContent *content);

void host_content_free(HostContent *content);

#endif /* SR_HOST_CONTENT_H */
