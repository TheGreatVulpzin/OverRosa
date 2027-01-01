/* Load the assets again when the files of a slot change.
 *
 * The client loads its textures and sounds once, at the start. A mod that starts or stops (a
 * change of the local mods, the start or the end of a session) changes which file a slot gives.
 * This function loads again each texture, each sound and each item model whose file is not the
 * file that it came from. A slot with no mod gives the game file again, so the game files come back.
 */
#include "setup/asset_reload.h"
#include "setup/combat_view.h"

#include "audio/wav.h"
#include "actions.h"
#include "asset_core.h"
#include "assets.h"
#include "input/mod_keybindings.h"
#include "input_mods.h"
#include "item_mods.h"
#include "render/effect_play.h"
#include "render/map_lights.h"
#include "render/thing_looks.h"
#include "setup/shot_tracks.h"
#include "textures/loaders.h"
#include "textures/model_slots.h"
#include "textures/textures.h"
#include "textures/vehicle_models.h"
#include "body_mods.h"
#include "menu/shop.h"
#include "shops.h"
#include "map_places.h"
#include "audio/sound_loops.h"
#include "placements.h"
#include "locations.h"
#include "vehicle_mods.h"
#include "teams.h"
#include "entity_states.h"

int asset_reload_changed(void)
{
    /* The item types come first: the files of a new item are found through the registries that the session just built. */
    item_mods_reload();
    vehicle_mods_reload();
    body_mods_reload(0);
    vehicle_models_build();
    {
        const int changed = textures_reload_changed() + generated_textures_reload_changed() + sounds_reload_changed() +
                            models_reload_changed();

        /* The effects keep the numbers of the loaded files, so they come last. */
        effects_reload();
        map_places_reload();
        teams_reload();
        entity_states_reload();
        actions_reload();
        input_mods_reload();
        mod_keybindings_reload();
        shops_reload();
        locations_reload();
        placements_reload();
        sound_loops_reload();
        thing_looks_reload();
        map_lights_reload();
        shop_menu_clear();
        shot_tracks_clear();
        combat_view_clear();
        return changed;
    }
}
