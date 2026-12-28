/* The numbers of the items, the vehicles, the props, the statuses and the shops of the mods of a host (slices S3 to S5 of docs/modular.md).
 *
 * A server that does not use the game code of OverRosa needs these numbers to create an item or an object of a mod. The records file of the catalog
 * holds the number of each record, and every client gets the same file. A server that uses this module adds the readers of the records (docs/host.md)
 * of src/common to its build. The records are world rules, so every client that joined has them, and the numbers do not depend on one client. */
#ifndef SR_HOST_CONTENT_H
#define SR_HOST_CONTENT_H

#include "host_catalog.h"

typedef struct HostContent HostContent;

/* Read the records file of "catalog". A bad record has no number, and the issues of the catalog tell why. Return NULL when the memory is missing. The
 * result does not need the catalog after the call. */
HostContent *host_content_build(const HostCatalog *catalog);

/* The item type number of the key "<mod id>:<name>", or -1. The number is the one that the game uses in its item table and
 * in the packets of the items. */
int host_content_item(const HostContent *content, const char *key);

/* The object type number of a vehicle or a body of the key "<mod id>:<name>", or -1. A server gives it to createobject. */
int host_content_vehicle(const HostContent *content, const char *key);

/* The object type number of a prop of the key "<mod id>:<name>", or -1. A server gives it to createobject. */
int host_content_prop(const HostContent *content, const char *key);

/* The number of a status of the key "<mod id>:<name>", or -1. A server gives it to host_set_status. */
int host_content_status(const HostContent *content, const char *key);

/* The number of a shop of the key "<mod id>:<name>", or -1. A server gives it to host_set_shop. */
int host_content_shop(const HostContent *content, const char *key);

/* How many records of each kind have a number. */
int host_content_item_count(const HostContent *content);
int host_content_vehicle_count(const HostContent *content);
int host_content_prop_count(const HostContent *content);
int host_content_status_count(const HostContent *content);
int host_content_shop_count(const HostContent *content);

void host_content_free(HostContent *content);

#endif /* SR_HOST_CONTENT_H */
