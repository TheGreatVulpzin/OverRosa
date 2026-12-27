/* The bodies of the mods of a host (type=body, slice S5d of docs/modular.md): the same catalog as the one of the client. */
#ifndef SR_HOST_BODIES_H
#define SR_HOST_BODIES_H

#include "body_catalog.h"
#include "host_catalog.h"

/* Build the catalog of the bodies from the records file of "catalog". Each body is compared with its model files: a group that names a missing part, a
 * missing model or a body over the limit of vertices is an issue of "catalog". Such a body keeps its number, because a client gets it in the same file. */
void host_bodies_build(BodyCatalog *bodies, HostCatalog *catalog, const HostFs *fs);

#endif /* SR_HOST_BODIES_H */
