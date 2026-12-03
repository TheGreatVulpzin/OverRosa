/* A fake disk for the cache tests: a list of files in memory, with a clock for the time of last use. */
#ifndef SR_FAKE_CACHE_FS_H
#define SR_FAKE_CACHE_FS_H

#ifdef _MSC_VER
#pragma warning(disable : 4505)
#endif

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/overrosa/asset_cache.h"

/* ---- the fake disk ---- */

enum { MAX_FILES = 64 };

typedef struct File {
    int used;
    char path[300];
    unsigned char *data;
    size_t size;
    uint64_t last_used;
} File;

static File files[MAX_FILES];
static uint64_t clock_now;
static int write_fails, touches, removes;

static void disk_reset(void)
{
    int i;

    for (i = 0; i < MAX_FILES; i++)
        free(files[i].data);
    memset(files, 0, sizeof files);
    clock_now = 100;
    write_fails = touches = removes = 0;
}

static File *find(const char *path)
{
    int i;

    for (i = 0; i < MAX_FILES; i++)
        if (files[i].used && strcmp(files[i].path, path) == 0)
            return &files[i];
    return NULL;
}

static File *put(const char *path, const void *data, size_t size)
{
    File *file = find(path);
    int i;

    if (file == NULL) {
        for (i = 0; i < MAX_FILES && files[i].used; i++)
            ;
        if (i == MAX_FILES)
            return NULL;
        file = &files[i];
    }
    free(file->data);
    file->used = 1;
    strcpy(file->path, path);
    file->data = malloc(size + 1);
    memcpy(file->data, data, size);
    file->size = size;
    file->last_used = ++clock_now;
    return file;
}

static unsigned char *fs_read(void *context, const char *path, size_t max, size_t *size)
{
    File *file = find(path);
    unsigned char *copy;

    (void)context;
    if (file == NULL || file->size > max)
        return NULL;
    copy = malloc(file->size + 1);
    memcpy(copy, file->data, file->size);
    *size = file->size;
    return copy;
}

static int fs_write(void *context, const char *path, const void *data, size_t size)
{
    (void)context;
    if (write_fails)
        return 0;
    return put(path, data, size) != NULL;
}

static int fs_remove(void *context, const char *path)
{
    File *file = find(path);

    (void)context;
    removes++;
    if (file != NULL) {
        free(file->data);
        memset(file, 0, sizeof *file);
    }
    return 1;
}

static int fs_touch(void *context, const char *path)
{
    File *file = find(path);

    (void)context;
    touches++;
    if (file == NULL)
        return 0;
    file->last_used = ++clock_now;
    return 1;
}

static void fs_list(void *context, const char *folder, void (*visit)(void *, const char *, uint64_t, uint64_t), void *user)
{
    size_t length = strlen(folder);
    int i;

    (void)context;
    for (i = 0; i < MAX_FILES; i++)
        if (files[i].used && strncmp(files[i].path, folder, length) == 0 && files[i].path[length] == '/' &&
            strchr(files[i].path + length + 1, '/') == NULL)
            visit(user, files[i].path + length + 1, files[i].size, files[i].last_used);
}

/* The folders are the first names after the folder in the paths of the files. Each shows once. */
static void fs_folders(void *context, const char *folder, void (*visit)(void *, const char *), void *user)
{
    size_t length = strlen(folder);
    char seen[MAX_FILES][64];
    int count = 0, i, k;

    (void)context;
    for (i = 0; i < MAX_FILES; i++) {
        const char *rest, *slash;
        char name[64];
        size_t n;

        if (!files[i].used || strncmp(files[i].path, folder, length) != 0 || files[i].path[length] != '/')
            continue;
        rest = files[i].path + length + 1;
        slash = strchr(rest, '/');
        if (slash == NULL)
            continue;
        n = (size_t)(slash - rest);
        if (n >= sizeof name)
            continue;
        memcpy(name, rest, n);
        name[n] = 0;
        for (k = 0; k < count && strcmp(seen[k], name) != 0; k++)
            ;
        if (k == count) {
            strcpy(seen[count++], name);
            visit(user, name);
        }
    }
}

static const CacheFs fake_fs = {NULL, fs_read, fs_write, fs_remove, fs_touch, fs_list, fs_folders};

#endif
