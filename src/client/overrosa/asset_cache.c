/* The cache of the files that a server offered. See asset_cache.h. */
#include "asset_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "content_limits.h"
#include "sha256.h"

static CacheFs fs;
static char root[CACHE_ROOT_SIZE];
static uint64_t cache_limit;

void cache_init(const CacheFs *disk, const char *folder, uint64_t limit)
{
    memset(&fs, 0, sizeof fs);
    root[0] = 0;
    cache_limit = limit;
    if (disk == NULL || folder == NULL || strlen(folder) >= sizeof root)
        return;
    if (disk->read == NULL || disk->write_atomic == NULL || disk->remove == NULL || disk->touch == NULL ||
        disk->list == NULL)
        return;
    fs = *disk;
    strcpy(root, folder);
}

int cache_hash_ok(const char *hash)
{
    size_t i;

    if (hash == NULL || strlen(hash) != 64)
        return 0;
    for (i = 0; i < 64; i++)
        if (!((hash[i] >= '0' && hash[i] <= '9') || (hash[i] >= 'a' && hash[i] <= 'f')))
            return 0;
    return 1;
}

int cache_path(const char *hash, char *out, size_t size)
{
    int n;

    if (!cache_hash_ok(hash) || root[0] == 0)
        return 0;
    n = snprintf(out, size, "%s/%s", root, hash);
    return n > 0 && (size_t)n < size;
}

int cache_verify(const char *hash, uint32_t size)
{
    char path[CACHE_ROOT_SIZE + 80], digest[65];
    unsigned char *data;
    size_t length = 0;
    int ok;

    if (fs.read == NULL || !cache_path(hash, path, sizeof path))
        return 0;
    /* The hash decides if the file is good, and the size of the offer does not: a server that says a wrong size must not remove
     * a file that is good for another server. */
    data = fs.read(fs.context, path, CONTENT_FILE_BYTES, &length);
    if (data == NULL)
        return 0;
    sha256_buffer(data, length, digest);
    ok = strcmp(digest, hash) == 0;
    free(data);
    if (!ok) {
        fs.remove(fs.context, path);
        return 0;
    }
    if (length != size)
        return 0;
    fs.touch(fs.context, path);
    return 1;
}

int cache_store(const char *hash, const void *data, size_t size)
{
    char path[CACHE_ROOT_SIZE + 80], digest[65];

    if (fs.write_atomic == NULL || !cache_path(hash, path, sizeof path) || (data == NULL && size > 0))
        return 0;
    sha256_buffer(data != NULL ? data : (const void *)"", size, digest);
    if (strcmp(digest, hash) != 0)
        return 0;
    return fs.write_atomic(fs.context, path, data != NULL ? data : (const void *)"", size);
}

int cache_has_room(uint64_t bytes)
{
    uint64_t free_space;

    if (fs.free_bytes == NULL || root[0] == 0)
        return 1;
    free_space = fs.free_bytes(fs.context, root);
    if (free_space == CACHE_FREE_UNKNOWN)
        return 1;
    return free_space >= CACHE_DISK_RESERVE && free_space - CACHE_DISK_RESERVE >= bytes;
}

/* ---- trim ---- */

typedef struct Item {
    char name[72];
    uint64_t size;
    uint64_t last_used;
    int protect;
    int temporary;
} Item;

typedef struct Scan {
    Item *items;
    int count;
    int capacity;
    int failed;
} Scan;

static void visit(void *user, const char *name, uint64_t size, uint64_t last_used)
{
    Scan *scan = user;
    size_t length = strlen(name);
    Item *item;

    if (scan->failed || length >= sizeof scan->items[0].name)
        return;
    if (!cache_hash_ok(name) && !(length > 4 && strcmp(name + length - 4, ".tmp") == 0))
        return;
    if (scan->count >= scan->capacity) {
        int capacity = scan->capacity == 0 ? 256 : scan->capacity * 2;
        Item *grown = realloc(scan->items, sizeof *grown * (size_t)capacity);

        if (grown == NULL) {
            scan->failed = 1;
            return;
        }
        scan->items = grown;
        scan->capacity = capacity;
    }
    item = &scan->items[scan->count++];
    strcpy(item->name, name);
    item->size = size;
    item->last_used = last_used;
    item->protect = 0;
    item->temporary = !cache_hash_ok(name);
}

static int by_age(const void *a, const void *b)
{
    const Item *x = a, *y = b;

    if (x->last_used != y->last_used)
        return x->last_used < y->last_used ? -1 : 1;
    return strcmp(x->name, y->name);
}

uint64_t cache_trim(const char *const *protect, int protect_count)
{
    Scan scan = {NULL, 0, 0, 0};
    uint64_t total = 0;
    int i, k;

    if (fs.list == NULL || root[0] == 0)
        return 0;
    fs.list(fs.context, root, visit, &scan);
    if (scan.failed) {
        free(scan.items);
        return 0;
    }
    qsort(scan.items, (size_t)scan.count, sizeof *scan.items, by_age);
    for (i = 0; i < scan.count; i++) {
        for (k = 0; k < protect_count; k++)
            if (protect[k] != NULL && strcmp(protect[k], scan.items[i].name) == 0)
                scan.items[i].protect = 1;
        if (!scan.items[i].temporary)
            total += scan.items[i].size;
    }
    for (i = 0; i < scan.count; i++) {
        char path[CACHE_ROOT_SIZE + 80];

        if (snprintf(path, sizeof path, "%s/%s", root, scan.items[i].name) >= (int)sizeof path)
            continue;
        if (scan.items[i].temporary) {
            fs.remove(fs.context, path);
        } else if (total > cache_limit && !scan.items[i].protect) {
            if (fs.remove(fs.context, path))
                total -= scan.items[i].size;
        }
    }
    free(scan.items);
    return total;
}
