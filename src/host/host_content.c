/* The numbers of the items, the vehicles, the props, the statuses and the shops of the mods of a host. See host_content.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_content.h"
#include "item_catalog.h"
#include "prop_catalog.h"
#include "shop_catalog.h"
#include "status_catalog.h"
#include "vehicle_catalog.h"

struct HostContent {
    ItemCatalog items;
    VehicleCatalog vehicles;
    PropCatalog props;
    StatusCatalog statuses;
    ShopCatalog shops;
};

HostContent *host_content_build(const HostCatalog *catalog)
{
    HostContent *content;

    if (catalog == NULL)
        return NULL;
    content = calloc(1, sizeof *content);
    if (content == NULL)
        return NULL;
    if (catalog->records != NULL) {
        const ModBuildText *text = &catalog->records->server;

        item_catalog_build(&content->items, text->bytes, text->length);
        vehicle_catalog_build(&content->vehicles, text->bytes, text->length);
        prop_catalog_build(&content->props, text->bytes, text->length);
        status_catalog_build(&content->statuses, text->bytes, text->length);
        /* Only the numbers of the shops, with no rows. */
        shop_catalog_build(&content->shops, text->bytes, text->length, NULL);
    }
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
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (content == NULL || !split_key(key, mod, name, sizeof mod))
        return -1;
    return item_catalog_find(&content->items, mod, name);
}

int host_content_vehicle(const HostContent *content, const char *key)
{
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (content == NULL || !split_key(key, mod, name, sizeof mod))
        return -1;
    return vehicle_catalog_find(&content->vehicles, mod, name);
}

int host_content_prop(const HostContent *content, const char *key)
{
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (content == NULL || !split_key(key, mod, name, sizeof mod))
        return -1;
    return prop_catalog_find(&content->props, mod, name);
}

int host_content_status(const HostContent *content, const char *key)
{
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    int number;

    if (content == NULL || !split_key(key, mod, name, sizeof mod))
        return -1;
    number = status_catalog_resolve(&content->statuses, mod, name);
    return number != STATUS_NONE ? number : -1;
}

int host_content_shop(const HostContent *content, const char *key)
{
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    int number;

    if (content == NULL || !split_key(key, mod, name, sizeof mod))
        return -1;
    number = shop_catalog_find(&content->shops, mod, name);
    return number != 0 ? number : -1;
}

int host_content_item_count(const HostContent *content)
{
    return content != NULL ? content->items.count : 0;
}

int host_content_vehicle_count(const HostContent *content)
{
    return content != NULL ? content->vehicles.count : 0;
}

int host_content_prop_count(const HostContent *content)
{
    return content != NULL ? content->props.count : 0;
}

int host_content_status_count(const HostContent *content)
{
    return content != NULL ? content->statuses.count : 0;
}

int host_content_shop_count(const HostContent *content)
{
    return content != NULL ? content->shops.count : 0;
}

void host_content_free(HostContent *content)
{
    if (content != NULL) {
        status_catalog_free(&content->statuses);
        shop_catalog_free(&content->shops);
    }
    free(content);
}
