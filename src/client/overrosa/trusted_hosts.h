/* The hosts that the player trusts for downloads from external addresses (the field "urls" of the offer).
 * The client has a short default list (url_fetch.h). The player adds a host to this list on the screen that
 * asks about an unknown host, and removes it in the Mod Manager. The file is overrosa/trusted.txt: one host
 * name for each line, in lower case. At most 64 lines. A line that is not a plain host name is dropped when
 * the file is read, so a file that was edited by hand cannot add a bad name. The code reads and writes the
 * disk through a CacheFs (asset_cache.h), so a test gives it a fake disk. */
#ifndef SR_TRUSTED_HOSTS_H
#define SR_TRUSTED_HOSTS_H

#include "asset_cache.h"
#include "url_fetch.h"

#define TRUSTED_HOSTS_PATH "overrosa/trusted.txt"
#define TRUSTED_HOSTS_MAX 64

/* Set the disk and the path of the file. */
void trusted_hosts_init(const CacheFs *fs, const char *path);

/* Read the list. "hosts" has room for "max" names of URL_HOST_MAX + 1 bytes. Return the number of names. */
int trusted_hosts_load(char hosts[][URL_HOST_MAX + 1], int max);

/* Add a host (a name that passes url_host_of). It is not added twice. When the list is full, the oldest name
 * goes. Return 1 when the file was written. */
int trusted_hosts_add(const char *host);

/* Remove a host. Return 1 when the host was in the list and the file was written. */
int trusted_hosts_remove(const char *host);

#endif /* SR_TRUSTED_HOSTS_H */
