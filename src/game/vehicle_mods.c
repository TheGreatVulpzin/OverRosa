/* The vehicle types that the mods add: the records of content/*.ini with type=vehicle go into the object type table, from
 * CONTENT_OBJECT_TYPES_BASE.
 *
 * The server and the client read the same records file, so the same number names the same type on both sides
 * (vehicle_catalog.h). The base types never change.
 */
#include "vehicle_mods.h"

#include <string.h>

#include "mod_files.h"
#include "object_types.h"
#include "sr_runtime.h"

static VehicleCatalog catalog;
static int applied;
/* The model and the texture of a record by registry number, or -1. */
static struct {
    int model, texture, wheel_model, wheel_texture;
} visual[CONTENT_NEW_VEHICLE_TYPES];
/* The types that the bots of the traffic may drive. */
static struct {
    int type, weight;
} traffic[CONTENT_NEW_VEHICLE_TYPES];
static int traffic_count, traffic_total;

int vehicle_mods_reload(void)
{
    size_t length;
    const char *text;
    int i, previous = applied;

    /* A build with the original tables has no room for new types. */
    if (SR_OBJECTTYPE_CAPACITY < CONTENT_OBJECT_TYPES_BASE + CONTENT_NEW_VEHICLE_TYPES)
        return 0;
    /* Take the old types away first: a mod that stops must not leave its types in the table. */
    for (i = 0; i < previous; i++)
        memset(&sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + i], 0, sizeof sr_objecttypes[0]);
    applied = 0;
    traffic_count = traffic_total = 0;
    memset(visual, 0xff, sizeof visual);
    text = mod_files_records(&length);
    vehicle_catalog_build(&catalog, text, length);
    for (i = 0; i < catalog.count; i++) {
        const VehicleCatalogEntry *entry = &catalog.entries[i];

        if (entry->mod[0] == 0)
            continue;
        vehicletype_setup_mod(CONTENT_OBJECT_TYPES_BASE + i, &entry->record);
        visual[i].model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.model);
        visual[i].texture = mod_file_number(ASSET_KIND_TEXTURE, entry->mod, entry->record.texture);
        visual[i].wheel_model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.wheel.model);
        visual[i].wheel_texture = mod_file_number(ASSET_KIND_TEXTURE, entry->mod, entry->record.wheel.texture);
        if (entry->record.traffic > 0) {
            traffic[traffic_count].type = CONTENT_OBJECT_TYPES_BASE + i;
            traffic[traffic_count++].weight = entry->record.traffic;
            traffic_total += entry->record.traffic;
        }
    }
    applied = catalog.count;
    return applied;
}

const VehicleCatalog *vehicle_mods_catalog(void)
{
    return &catalog;
}

int vehicle_mods_model(int type)
{
    const int index = type - CONTENT_OBJECT_TYPES_BASE;

    return index >= 0 && index < applied ? visual[index].model : -1;
}

int vehicle_mods_texture(int type)
{
    const int index = type - CONTENT_OBJECT_TYPES_BASE;

    return index >= 0 && index < applied ? visual[index].texture : -1;
}

int vehicle_mods_wheel_model(int type)
{
    const int index = type - CONTENT_OBJECT_TYPES_BASE;

    return index >= 0 && index < applied ? visual[index].wheel_model : -1;
}

int vehicle_mods_wheel_texture(int type)
{
    const int index = type - CONTENT_OBJECT_TYPES_BASE;

    return index >= 0 && index < applied ? visual[index].wheel_texture : -1;
}

int vehicle_mods_traffic_count(void)
{
    return traffic_count;
}

int vehicle_mods_traffic_type(int pick)
{
    int i;

    if (traffic_total <= 0 || pick < 0)
        return -1;
    pick %= traffic_total;
    for (i = 0; pick >= traffic[i].weight; i++)
        pick -= traffic[i].weight;
    return traffic[i].type;
}

int vehicle_mods_find(const char *mod, const char *name)
{
    return vehicle_catalog_find(&catalog, mod, name);
}
