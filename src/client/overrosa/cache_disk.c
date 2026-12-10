/* The real disk for the cache, on Windows. See cache_disk.h. */
#include "cache_disk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>

static unsigned char *disk_read(void *context, const char *path, size_t max, size_t *size)
{
    FILE *file = fopen(path, "rb");
    long length;
    unsigned char *data;

    (void)context;
    if (file == NULL)
        return NULL;
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 || (size_t)length > max || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    data = malloc((size_t)length + 1);
    if (data == NULL || fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    *size = (size_t)length;
    return data;
}

/* Make every folder of a path (the last part is a file name). */
static void make_folders(const char *path)
{
    char folder[MAX_PATH];
    size_t i, length = strlen(path);

    if (length >= sizeof folder)
        return;
    memcpy(folder, path, length + 1);
    for (i = 1; i < length; i++) {
        if (folder[i] == '/' || folder[i] == '\\') {
            char saved = folder[i];

            folder[i] = 0;
            /* A drive such as "C:" is not a folder to make. */
            if (!(i == 2 && folder[1] == ':'))
                CreateDirectoryA(folder, NULL);
            folder[i] = saved;
        }
    }
}

static int disk_write_atomic(void *context, const char *path, const void *data, size_t size)
{
    char temporary[MAX_PATH];
    FILE *file;
    int ok;

    (void)context;
    if (snprintf(temporary, sizeof temporary, "%s.tmp", path) >= (int)sizeof temporary)
        return 0;
    make_folders(path);
    file = fopen(temporary, "wb");
    if (file == NULL)
        return 0;
    ok = (size == 0 || fwrite(data, 1, size, file) == size) && fflush(file) == 0;
    ok = fclose(file) == 0 && ok;
    if (ok)
        /* No write through: a flush for each file made a join with 1800 small files slow. cache_verify hashes the file
         * again before each use and removes a file that a crash left bad, so the flush adds no safety. */
        ok = MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING) != 0;
    if (!ok)
        DeleteFileA(temporary);
    return ok;
}

static int disk_remove(void *context, const char *path)
{
    (void)context;
    return DeleteFileA(path) != 0 || GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES;
}

static int disk_touch(void *context, const char *path)
{
    HANDLE handle = CreateFileA(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, NULL);
    FILETIME now;
    int ok;

    (void)context;
    if (handle == INVALID_HANDLE_VALUE)
        return 0;
    GetSystemTimeAsFileTime(&now);
    ok = SetFileTime(handle, NULL, NULL, &now) != 0;
    CloseHandle(handle);
    return ok;
}

static void disk_list(void *context, const char *folder, void (*visit)(void *, const char *, uint64_t, uint64_t), void *user)
{
    char pattern[MAX_PATH];
    WIN32_FIND_DATAA data;
    HANDLE find;

    (void)context;
    if (snprintf(pattern, sizeof pattern, "%s\\*", folder) >= (int)sizeof pattern)
        return;
    find = FindFirstFileA(pattern, &data);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        uint64_t size, time;

        if (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
            continue;
        size = ((uint64_t)data.nFileSizeHigh << 32) | data.nFileSizeLow;
        time = ((uint64_t)data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime;
        visit(user, data.cFileName, size, time);
    } while (FindNextFileA(find, &data));
    FindClose(find);
}

static void disk_folders(void *context, const char *folder, void (*visit)(void *, const char *), void *user)
{
    char pattern[MAX_PATH];
    WIN32_FIND_DATAA data;
    HANDLE find;

    (void)context;
    if (snprintf(pattern, sizeof pattern, "%s\\*", folder) >= (int)sizeof pattern)
        return;
    find = FindFirstFileA(pattern, &data);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            strcmp(data.cFileName, ".") != 0 && strcmp(data.cFileName, "..") != 0)
            visit(user, data.cFileName);
    } while (FindNextFileA(find, &data));
    FindClose(find);
}

/* The cache folder may not exist yet: then the folder of the program is on the same disk. */
static uint64_t disk_free_bytes(void *context, const char *folder)
{
    ULARGE_INTEGER free_for_user, total, free_all;

    (void)context;
    if (GetDiskFreeSpaceExA(folder, &free_for_user, &total, &free_all) ||
        GetDiskFreeSpaceExA(NULL, &free_for_user, &total, &free_all))
        return free_for_user.QuadPart;
    return CACHE_FREE_UNKNOWN;
}

const CacheFs *cache_disk_fs(void)
{
    static const CacheFs fs = {NULL, disk_read, disk_write_atomic, disk_remove, disk_touch, disk_list, disk_folders,
                               disk_free_bytes};

    return &fs;
}
