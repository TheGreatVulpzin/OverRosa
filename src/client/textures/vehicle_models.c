/* The models of the vehicle types and the props of the mods. See vehicle_models.h. */
#include "textures/vehicle_models.h"

#include "client.h"
#include "sr_runtime.h"
#include "content_limits.h"
#include "textures/type_models.h"
#include "prop_mods.h"
#include "vehicle_mods.h"

#define BASE_VEHICLE_MODELS 32

int vehicle_model_of(int type)
{
    if (type >= CONTENT_OBJECT_TYPES_BASE && type < CONTENT_OBJECT_TYPES_BASE + CONTENT_NEW_VEHICLE_TYPES)
        return CONTENT_MODEL_VEHICLE_FIRST + (type - CONTENT_OBJECT_TYPES_BASE);
    if (type >= CONTENT_PROP_TYPES_BASE && type < CONTENT_PROP_TYPES_BASE + CONTENT_NEW_PROP_TYPES)
        return CONTENT_MODEL_PROP_FIRST + (type - CONTENT_PROP_TYPES_BASE);
    return type >= 0 && type < BASE_VEHICLE_MODELS ? sr_data_modellist.vehicle[type] : 0;
}

void vehicle_models_build(void)
{
    static unsigned char changed[CONTENT_GAME_VEHICLES];
    const int count = vehicle_mods_catalog()->count;
    int i;

    /* A base type that a patch changed, and one that is the type of the game again. */
    for (i = 0; i < CONTENT_GAME_VEHICLES; i++) {
        const VehicleCatalogEntry *entry = vehicle_mods_entry(i);

        if (entry != NULL)
            createtypemodel_as(sr_data_modellist.vehicle[i], i, entry->record.parent < VEHICLE_BASES_FIXED ? entry->record.parent : -1);
        else if (changed[i])
            createtypemodel(sr_data_modellist.vehicle[i], i);
        changed[i] = entry != NULL;
    }
    for (i = 0; i < count; i++)
    {
        /* The kind of a base type is its number, and the number of a base of the records is the number of the base type. A custom body
         * has no kind. */
        const int base = vehicle_mods_catalog()->entries[i].record.parent;

        if (vehicle_mods_catalog()->entries[i].mod[0] == 0)
            continue;
        createtypemodel_as(CONTENT_MODEL_VEHICLE_FIRST + i, CONTENT_OBJECT_TYPES_BASE + i, base < VEHICLE_BASES_FIXED ? base : -1);
    }
    for (i = 0; i < prop_mods_catalog()->count; i++)
        if (prop_mods_catalog()->entries[i].mod[0] != 0)
            createtypemodel_as(CONTENT_MODEL_PROP_FIRST + i, CONTENT_PROP_TYPES_BASE + i, -1);
}
