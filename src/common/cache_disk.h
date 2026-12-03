/* The real disk for the cache (asset_cache.h), on Windows. The paths are relative to the current
 * folder (the folder of the game) or absolute. */
#ifndef SR_CACHE_DISK_H
#define SR_CACHE_DISK_H

#include "asset_cache.h"

const CacheFs *cache_disk_fs(void);

#endif /* SR_CACHE_DISK_H */
