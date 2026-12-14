/* The type numbers of the items and the vehicles of the mods of a host. See host_content.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_content.h"
#include "item_catalog.h"
#include "vehicle_catalog.h"

#define SOURCE_FOLDERS 2
#define SOURCES_MAX (OFFER_MAX_MODS * OFFER_MAX_FILES)

struct HostContent {
    ItemCatalog items;
    VehicleCatalog vehicles;
};

typedef struct Disk {
    const HostFs *fs;
} Disk;

/* The folder of a path, with no case, when the file is a direct child of it (the rule of asset_core_files). */
static int in_folder(const char *path, const char *folder)
{
    size_t length = strlen(folder), i;

    for (i = 0; i < length; i++) {
        char a = path[i], b = folder[i];

        if (a >= 'A' && a <= 'Z')
            a = (char)(a + 32);
        if (a != b)
            return 0;
    }
    return path[length] == '/' && strchr(path + length + 1, '/') == NULL;
}

static int read_disk(void *context, const char *file, char *buffer, size_t size)
{
    const Disk *disk = context;
    size_t got = 0;
    unsigned char *data = disk->fs->read_file(disk->fs->context, file, size, &got);

    if (data == NULL)
        return -1;
    if (got > size) {
        free(data);
        return -1;
    }
    memcpy(buffer, data, got);
    free(data);
    return (int)got;
}

/* The files of one folder of every mod, mod by mod, as the client lists them. The path for the reader function is the
 * path on the disk of the host. */
static int add_folder(const HostCatalog *catalog, const char *root, const char *folder, int content, ItemSource *sources,
                      int used)
{
    int m, f;

    for (m = 0; m < catalog->mod_count && m < OFFER_MAX_MODS; m++) {
        const HostMod *mod = &catalog->mods[m];

        for (f = 0; f < mod->file_count && used < SOURCES_MAX; f++) {
            ItemSource *source = &sources[used];
            int length;

            if (!in_folder(mod->files[f].path, folder))
                continue;
            length = snprintf(source->file, sizeof source->file, "%s/%s/%s", root, mod->folder, mod->files[f].path);
            if (length < 0 || (size_t)length >= sizeof source->file)
                continue;
            snprintf(source->mod, sizeof source->mod, "%s", mod->id);
            source->content = content;
            used++;
        }
    }
    return used;
}

HostContent *host_content_build(const HostCatalog *catalog, const HostFs *fs, const char *root)
{
    HostContent *content;
    ItemSource *sources;
    Disk disk;
    int count;

    if (catalog == NULL || fs == NULL || fs->read_file == NULL || root == NULL)
        return NULL;
    content = calloc(1, sizeof *content);
    sources = calloc(SOURCES_MAX * SOURCE_FOLDERS, sizeof *sources);
    if (content == NULL || sources == NULL) {
        free(content);
        free(sources);
        return NULL;
    }
    disk.fs = fs;
    /* The same order as the game: the files of items/ of every mod, then the files of content/. */
    count = add_folder(catalog, root, "items", 0, sources, 0);
    count = add_folder(catalog, root, CONTENT_FOLDER, 1, sources, count);
    item_catalog_build(&content->items, sources, count, read_disk, &disk, 0);
    vehicle_catalog_build(&content->vehicles, sources, count, read_disk, &disk, 0);
    free(sources);
    return content;
}

/* Split "<mod id>:<name>". Return 0 when the key has no colon or a part is too long. */
static int split_key(const char *key, char *mod, char *name, size_t size)
{
    const char *colon = key != NULL ? strchr(key, ':') : NULL;
    size_t mod_length;

    if (colon == NULL)
        return 0;
    mod_length = (size_t)(colon - key);
    if (mod_length == 0 || mod_length >= size || strlen(colon + 1) == 0 || strlen(colon + 1) >= size)
        return 0;
    memcpy(mod, key, mod_length);
    mod[mod_length] = 0;
    memcpy(name, colon + 1, strlen(colon + 1) + 1);
    return 1;
}

int host_content_item(const HostContent *content, const char *key)
{
    char mod[ITEM_RECORD_NAME_SIZE], name[ITEM_RECORD_NAME_SIZE];

    if (content == NULL || !split_key(key, mod, name, sizeof mod))
        return -1;
    return item_catalog_find(&content->items, mod, name);
}

int host_content_vehicle(const HostContent *content, const char *key)
{
    char mod[ITEM_RECORD_NAME_SIZE], name[ITEM_RECORD_NAME_SIZE];

    if (content == NULL || !split_key(key, mod, name, sizeof mod))
        return -1;
    return vehicle_catalog_find(&content->vehicles, mod, name);
}

int host_content_item_count(const HostContent *content)
{
    return content != NULL ? content->items.count : 0;
}

int host_content_vehicle_count(const HostContent *content)
{
    return content != NULL ? content->vehicles.count : 0;
}

int host_content_issues(const HostContent *content)
{
    return content != NULL ? content->items.issue_count + content->vehicles.issue_count : 0;
}

void host_content_free(HostContent *content)
{
    free(content);
}
