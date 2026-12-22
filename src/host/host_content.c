/* The type numbers of the items and the vehicles of the mods of a host. See host_content.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_content.h"
#include "host_sources.h"
#include "item_catalog.h"
#include "vehicle_catalog.h"

#define SOURCE_FOLDERS 2
#define SOURCES_MAX (OFFER_MAX_MODS * OFFER_MAX_FILES)

struct HostContent {
    ItemCatalog items;
    VehicleCatalog vehicles;
};

HostContent *host_content_build(const HostCatalog *catalog, const HostFs *fs, const char *root)
{
    HostContent *content;
    ItemSource *sources;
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
    /* The same order as the game: the files of items/ of every mod, then the files of content/. */
    count = host_sources_add(catalog, root, "items", 0, sources, 0, SOURCES_MAX);
    count = host_sources_add(catalog, root, CONTENT_FOLDER, 1, sources, count, SOURCES_MAX * SOURCE_FOLDERS);
    item_catalog_build(&content->items, sources, count, host_sources_read, (void *)fs, 0);
    vehicle_catalog_build(&content->vehicles, sources, count, host_sources_read, (void *)fs, 0);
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
