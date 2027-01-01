/* The list of the types of a record. A new type is one line here. See mod_keys.h. */
#include "action_records.h"
#include "body_records.h"
#include "bullet_records.h"
#include "combat_records.h"
#include "effect_records.h"
#include "input_records.h"
#include "item_records.h"
#include "map_records.h"
#include "mission_records.h"
#include "mod_keys.h"
#include "prop_records.h"
#include "shop_records.h"
#include "sky_records.h"
#include "sound_records.h"
#include "status_records.h"
#include "team_records.h"
#include "ui_records.h"
#include "vehicle_records.h"

static const ModType *const types[] = {&mod_type_item, &mod_type_vehicle, &mod_type_prop, &mod_type_body, &mod_type_bullet, &mod_type_effect, &mod_type_action,
                                     &mod_type_status, &mod_type_shop, &mod_type_location, &mod_type_spawn_point, &mod_type_placement, &mod_type_light, &mod_type_team,
                                     &mod_type_mission, &mod_type_sound, &mod_type_ui, &mod_type_combat, &mod_type_input, &mod_type_sky};

int mod_type_count(void)
{
    return MOD_COUNT(types);
}

const ModType *mod_type_at(int number)
{
    return number >= 0 && number < mod_type_count() ? types[number] : NULL;
}

const ModType *mod_type_find(const char *name)
{
    int i;

    for (i = 0; i < mod_type_count(); i++)
        if (mod_name_equal(types[i]->name, name))
            return types[i];
    return NULL;
}
