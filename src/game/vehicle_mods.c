/* The vehicle types that the mods add: the records of content/*.ini with type=vehicle go into the object type table, from
 * CONTENT_OBJECT_TYPES_BASE.
 *
 * The server and the client read the same records file, so the same number names the same type on both sides
 * (vehicle_catalog.h). A base type changes only when a mod has a patch for it, and it comes back when the mods stop.
 */
#include "vehicle_mods.h"

#include <stdlib.h>
#include <string.h>

#include "item_parts.h"
#include "prop_mods.h"
#include "mod_files.h"
#include "object_types.h"
#include "sr_runtime.h"

static VehicleCatalog catalog;
static int applied;
/* The model and the texture of a record by registry number, or -1. */
static struct {
    int model, texture, wheel_model, wheel_texture;
} visual[VEHICLE_CATALOG_PLACES];
/* The types that the bots of the traffic may drive. */
static struct {
    int type, weight;
} traffic[VEHICLE_CATALOG_PLACES];
static int traffic_count, traffic_total;
/* The base types that changed, with the values of the game. */
static ObjectType *game_types[CONTENT_GAME_VEHICLES];

static void restore_game_types(void)
{
    int i;

    for (i = 0; i < CONTENT_GAME_VEHICLES; i++) {
        if (game_types[i] == NULL)
            continue;
        sr_objecttypes[i] = *game_types[i];
        free(game_types[i]);
        game_types[i] = NULL;
    }
}

/* Return 0 with no memory: the type then stays as it is. */
static int keep_game_type(int type)
{
    game_types[type] = malloc(sizeof *game_types[type]);
    if (game_types[type] == NULL)
        return 0;
    *game_types[type] = sr_objecttypes[type];
    return 1;
}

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
    restore_game_types();
    applied = 0;
    traffic_count = traffic_total = 0;
    memset(visual, 0xff, sizeof visual);
    text = mod_files_records(&length);
    vehicle_catalog_build(&catalog, text, length);
    for (i = 0; i < VEHICLE_CATALOG_PLACES; i++) {
        const VehicleCatalogEntry *entry = &catalog.entries[i];
        const int number = mod_type_number(&mod_type_vehicle, i);

        if (entry->mod[0] == 0 || (number < CONTENT_GAME_VEHICLES && !keep_game_type(number)))
            continue;
        vehicletype_setup_mod(number, &entry->record);
        visual[i].model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.model);
        visual[i].texture = mod_file_number(ASSET_KIND_TEXTURE, entry->mod, entry->record.texture);
        visual[i].wheel_model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.wheel.model);
        visual[i].wheel_texture = mod_file_number(ASSET_KIND_TEXTURE, entry->mod, entry->record.wheel.texture);
        if (entry->record.traffic > 0) {
            traffic[traffic_count].type = number;
            traffic[traffic_count++].weight = entry->record.traffic;
            traffic_total += entry->record.traffic;
        }
    }
    applied = catalog.count;
    prop_mods_reload();
    item_parts_reload();
    return applied;
}

const VehicleCatalog *vehicle_mods_catalog(void)
{
    return &catalog;
}

const VehicleCatalogEntry *vehicle_mods_entry(int type)
{
    return vehicle_catalog_entry(&catalog, type);
}

/* The place of a type in the tables here, or -1 for a type with no record. */
static int place_of(int type)
{
    return vehicle_catalog_entry(&catalog, type) != NULL ? mod_type_place(&mod_type_vehicle, type) : -1;
}

int vehicle_mods_model(int type)
{
    const int place = place_of(type);

    return place >= 0 ? visual[place].model : -1;
}

int vehicle_mods_texture(int type)
{
    const int place = place_of(type);

    return place >= 0 ? visual[place].texture : -1;
}

int vehicle_mods_wheel_model(int type)
{
    const int place = place_of(type);

    return place >= 0 ? visual[place].wheel_model : -1;
}

int vehicle_mods_wheel_texture(int type)
{
    const int place = place_of(type);

    return place >= 0 ? visual[place].wheel_texture : -1;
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
