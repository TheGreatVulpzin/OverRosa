/* Load the assets again when the files of a slot change.
 *
 * The client loads its textures and sounds once, at the start. A mod that starts or stops (a
 * change of the local mods, the start or the end of a session) changes which file a slot gives.
 * This function loads again each texture, each sound and each item model whose file is not the
 * file that it came from. A slot with no mod gives the game file again, so the game files come back.
 */
#include "setup/asset_reload.h"

#include "audio/wav.h"
#include "item_mods.h"
#include "textures/loaders.h"
#include "textures/model_slots.h"
#include "textures/textures.h"

int asset_reload_changed(void)
{
    /* The item types come first: the files of a new item are found through the registries that the session just built. */
    item_mods_reload(1);
    return textures_reload_changed() + generated_textures_reload_changed() + sounds_reload_changed() +
           models_reload_changed();
}
