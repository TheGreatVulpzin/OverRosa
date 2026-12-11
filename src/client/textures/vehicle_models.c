/* The models of the vehicle types of the mods. See vehicle_models.h. */
#include "textures/vehicle_models.h"

#include "client.h"
#include "sr_runtime.h"
#include "content_limits.h"
#include "textures/type_models.h"
#include "vehicle_mods.h"

#define BASE_VEHICLE_MODELS 32

int vehicle_model_of(int type)
{
    if (type >= CONTENT_OBJECT_TYPES_BASE && type < CONTENT_OBJECT_TYPES_BASE + CONTENT_NEW_VEHICLE_TYPES)
        return CONTENT_MODEL_VEHICLE_FIRST + (type - CONTENT_OBJECT_TYPES_BASE);
    return type >= 0 && type < BASE_VEHICLE_MODELS ? sr_data_modellist.vehicle[type] : 0;
}

void vehicle_models_build(void)
{
    const int count = vehicle_mods_catalog()->count;
    int i;

    for (i = 0; i < count; i++)
        createtypemodel(CONTENT_MODEL_VEHICLE_FIRST + i, CONTENT_OBJECT_TYPES_BASE + i);
}
