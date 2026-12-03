/* The cache of the files that a server offered. One file is stored once, under the SHA-256 of its
 * content, however many servers offer it. The file name is the hash, so a path from a server never
 * reaches the disk. A file is checked again by its hash each time the client wants to use it, because
 * another program can change the folder. The cache has a total size, and removes the files that were
 * used longest ago.
 *
 * The code has no dependency on the game. It reads and writes the disk only through a CacheFs, so a
 * test gives it a fake disk. cache_disk.c gives it the real disk. See docs/client-cache.md.
 */
#ifndef SR_ASSET_CACHE_H
#define SR_ASSET_CACHE_H

#include <stddef.h>
#include <stdint.h>

#define CACHE_DEFAULT_LIMIT (256u * 1024u * 1024u)
#define CACHE_ROOT_SIZE 200
/* The free space that must stay on the disk after a download, on top of the size of the files. */
#define CACHE_DISK_RESERVE (64u * 1024u * 1024u)
/* What free_bytes returns when the disk cannot say. */
#define CACHE_FREE_UNKNOWN ((uint64_t)-1)

typedef struct CacheFs {
    void *context;
    /* Read a whole file into a new buffer (free it with free()). Return NULL when the file is missing
     * or longer than "max". A file of 0 bytes gives a buffer of 1 byte and size 0. */
    unsigned char *(*read)(void *context, const char *path, size_t max, size_t *size);
    /* Make or replace a file in one step: write a temporary file in the same folder, then rename it. The
     * folders of the path are made. A reader never sees half a file. Return 1 on success. */
    int (*write_atomic)(void *context, const char *path, const void *data, size_t size);
    /* Remove a file. Return 1 when it is gone. */
    int (*remove)(void *context, const char *path);
    /* Set the time of last use of a file to now. */
    int (*touch)(void *context, const char *path);
    /* Call visit(user, name, size, last_used) for each file of a folder. The time has any unit, and
     * a larger number is a later time. */
    void (*list)(void *context, const char *folder,
                 void (*visit)(void *user, const char *name, uint64_t size, uint64_t last_used), void *user);
    /* Call visit(user, name) for each sub folder of a folder (the Mod Manager reads the mod folders with it). Can be NULL. */
    void (*folders)(void *context, const char *folder, void (*visit)(void *user, const char *name), void *user);
    /* The free space in bytes on the disk of a folder, or CACHE_FREE_UNKNOWN. Can be NULL. */
    uint64_t (*free_bytes)(void *context, const char *folder);
} CacheFs;

/* Set the disk, the folder of the cache (for example "overrosa/cache") and the total limit in bytes. */
void cache_init(const CacheFs *fs, const char *root, uint64_t limit);

/* Say if a text is a hash: 64 lower case hex digits. */
int cache_hash_ok(const char *hash);

/* The path of the file of a hash, under the folder of the cache. Return 0 when the hash is not a hash or
 * the path does not fit. */
int cache_path(const char *hash, char *out, size_t size);

/* Check a file of the cache: it must have this size and this hash. A file that does not pass is removed.
 * A file that passes gets a new time of last use. Return 1 when the file can be used. */
int cache_verify(const char *hash, uint32_t size);

/* Put a file in the cache. The bytes must have the hash. Return 1 when the file is in the cache. */
int cache_store(const char *hash, const void *data, size_t size);

/* Say if the disk has room for "bytes" more bytes in the cache and still keeps CACHE_DISK_RESERVE free. A disk
 * that cannot say its free space gives 1. */
int cache_has_room(uint64_t bytes);

/* Remove the files that were used longest ago, until the total is within the limit. A hash in "protect"
 * (the files of the session that is on) is never removed. Temporary files from an earlier crash are
 * removed too. Return the total size of the cache after the work. */
uint64_t cache_trim(const char *const *protect, int protect_count);

#endif /* SR_ASSET_CACHE_H */
