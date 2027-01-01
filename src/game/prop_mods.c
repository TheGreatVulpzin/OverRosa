/* The props that the mods add. See prop_mods.h. */
#include "prop_mods.h"

#include <stdio.h>
#include <string.h>

#include "item_containers.h"
#include "mod_files.h"
#include "object_types.h"
#include "sr_runtime.h"
#include "vehicle_mods.h"

#define CORNERS 8

static PropCatalog catalog;
static int applied;
static struct {
    int model, texture, open_model;
} visual[CONTENT_NEW_PROP_TYPES];

/* A box: a point on each corner. A fixed prop has no bonds, because props.c puts its points in their places in each tick. */
static void make_type(int type, const PropRecord *r)
{
    static const unsigned char faces[6][4] = {{0, 3, 2, 1}, {4, 7, 3, 0}, {5, 4, 0, 1}, {6, 5, 1, 2}, {7, 6, 2, 3}, {4, 5, 6, 7}};
    ObjectType *t = &sr_objecttypes[type];
    int i, k;

    snprintf(t->name, sizeof t->name, "%s", r->title);
    t->price = r->sale.price;
    t->mass = r->mass > 0.0f ? r->mass : 1.0f;
    for (i = 0; i < CORNERS; i++) {
        const float x = (i & 3) == 1 || (i & 3) == 2 ? 0.5f : -0.5f, y = i < 4 ? -0.5f : 0.5f, z = (i & 3) < 2 ? -0.5f : 0.5f;

        objecttype_addparticle(type, x * r->size[0], y * r->size[1], z * r->size[2], 1.0f);
    }
    t->num_frame_particles = CORNERS;
    for (i = 0; i < CORNERS && !prop_is_fixed(r); i++)
        for (k = i + 1; k < CORNERS; k++)
            objecttype_addbond(type, 0, i, k);
    for (i = 0; i < (int)(sizeof faces / sizeof faces[0]); i++)
        objecttype_addface(type, 4, faces[i][0], faces[i][1], faces[i][2], faces[i][3], 1.0f, 1.0f);
    setupobjecttypeweight(type);
}

int prop_mods_reload(void)
{
    size_t length;
    const char *text;
    int i;

    /* A build with the original tables has no room for new types. */
    if (SR_OBJECTTYPE_CAPACITY < CONTENT_PROP_TYPES_BASE + CONTENT_NEW_PROP_TYPES)
        return 0;
    for (i = 0; i < applied; i++)
        memset(&sr_objecttypes[CONTENT_PROP_TYPES_BASE + i], 0, sizeof sr_objecttypes[0]);
    memset(visual, 0xff, sizeof visual);
    text = mod_files_records(&length);
    applied = prop_catalog_build(&catalog, text, length);
    for (i = 0; i < applied; i++) {
        const PropCatalogEntry *entry = &catalog.entries[i];

        if (entry->mod[0] == 0)
            continue;
        make_type(CONTENT_PROP_TYPES_BASE + i, &entry->record);
        visual[i].model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.model);
        visual[i].texture = mod_file_number(ASSET_KIND_TEXTURE, entry->mod, entry->record.texture);
        visual[i].open_model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.container.open_model);
    }
    item_storage_reload();
    return applied;
}

const PropCatalog *prop_mods_catalog(void)
{
    return &catalog;
}

const PropRecord *prop_mods_record(int type)
{
    const PropCatalogEntry *entry = prop_catalog_entry(&catalog, type);

    return entry != NULL ? &entry->record : NULL;
}

int prop_mods_model(int type)
{
    return prop_mods_record(type) != NULL ? visual[type - CONTENT_PROP_TYPES_BASE].model : -1;
}

int prop_mods_texture(int type)
{
    return prop_mods_record(type) != NULL ? visual[type - CONTENT_PROP_TYPES_BASE].texture : -1;
}

int prop_mods_open_model(int type)
{
    return prop_mods_record(type) != NULL ? visual[type - CONTENT_PROP_TYPES_BASE].open_model : -1;
}

int object_mods_find(const char *mod, const char *name)
{
    const int vehicle = vehicle_mods_find(mod, name);

    return vehicle >= 0 ? vehicle : prop_catalog_find(&catalog, mod, name);
}

int object_mods_resolve(const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    return mod_ref_split(ref, mod, other, name, sizeof other) ? object_mods_find(other, name) : -1;
}
