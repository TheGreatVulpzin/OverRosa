/* A fake disk for the host tests: a list of files in memory, read through a HostFs. */
#ifndef SR_FAKE_HOST_FS_H
#define SR_FAKE_HOST_FS_H

#ifdef _MSC_VER
#pragma warning(disable : 4505)
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/host/host_catalog.h"

static int checks, failures;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", name);
    }
}

/* ---- the fake disk ---- */

enum { MAX_FILES = 64 };

static char file_path[MAX_FILES][192];
static unsigned char *file_data[MAX_FILES];
static size_t file_size[MAX_FILES];
static int file_total;

static void disk_clear(void)
{
    int i;

    for (i = 0; i < file_total; i++)
        free(file_data[i]);
    file_total = 0;
}

static void disk_add(const char *path, const void *data, size_t size)
{
    strcpy(file_path[file_total], path);
    file_data[file_total] = malloc(size + 1);
    memcpy(file_data[file_total], data, size);
    file_size[file_total] = size;
    file_total++;
}

static void disk_text(const char *path, const char *text)
{
    disk_add(path, text, strlen(text));
}

/* A file of "size" bytes that starts with a header. */
static void disk_file(const char *path, const void *header, size_t header_size, size_t size)
{
    unsigned char *data = calloc(1, size + 1);

    memcpy(data, header, header_size);
    disk_add(path, data, size);
    free(data);
}

static const unsigned char png_header[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
static const unsigned char wav_header[12] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E'};

static void disk_list(void *context, const char *folder, void (*visit)(void *, const char *, int), void *user)
{
    size_t length = strlen(folder);
    char seen[MAX_FILES][64];
    int seen_count = 0, i, k;

    (void)context;
    for (i = 0; i < file_total; i++) {
        const char *rest, *slash;
        char name[64];
        int is_folder, duplicate = 0;

        if (strncmp(file_path[i], folder, length) != 0 || file_path[i][length] != '/')
            continue;
        rest = file_path[i] + length + 1;
        slash = strchr(rest, '/');
        is_folder = slash != NULL;
        snprintf(name, sizeof name, "%.*s", is_folder ? (int)(slash - rest) : (int)strlen(rest), rest);
        for (k = 0; k < seen_count; k++)
            if (strcmp(seen[k], name) == 0)
                duplicate = 1;
        if (duplicate)
            continue;
        strcpy(seen[seen_count++], name);
        visit(user, name, is_folder);
    }
}

static unsigned char *disk_read(void *context, const char *path, size_t max, size_t *size)
{
    int i;

    (void)context;
    for (i = 0; i < file_total; i++)
        if (strcmp(file_path[i], path) == 0) {
            unsigned char *copy;

            if (file_size[i] > max)
                return NULL;
            copy = malloc(file_size[i] + 1);
            memcpy(copy, file_data[i], file_size[i]);
            *size = file_size[i];
            return copy;
        }
    return NULL;
}

static const HostFs fake_fs = {NULL, disk_list, disk_read};

#endif
