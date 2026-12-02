/* Load the world files again when their files change.
 *
 * The level comes only from files: the city (data/city.sbc), the buildings (data/building) and the
 * blocks (data/block). The client reads the city once at the start, and the game reads each
 * building at each new round. So:
 *
 *   - the buildings need nothing here: the next round reads the file that the layers give;
 *   - the city loads again by a call of leveleditor_load;
 *   - the blocks and the material pictures have numbers that depend on the list of their names, and
 *     the client makes those numbers at the start. A change of such a list needs a new start.
 */
#include "setup/world_reload.h"

#include <string.h>

#include "assets.h"
#include "block_mesh.h"

static char city_resolved[ASSET_PATH_SIZE];
static unsigned block_signature, material_signature;

void world_remember(void)
{
    asset_path("data/city.sbc", city_resolved, sizeof city_resolved);
    block_signature = asset_names_signature("data/block");
    material_signature = asset_names_signature("data/texture");
}

int world_reload_changed(void)
{
    char now[ASSET_PATH_SIZE];
    int changed = 0;

    if (asset_names_signature("data/block") != block_signature ||
        asset_names_signature("data/texture") != material_signature)
        return -1;
    if (asset_path("data/city.sbc", now, sizeof now) >= 0 && strcmp(now, city_resolved) != 0) {
        leveleditor_load();
        memcpy(city_resolved, now, sizeof city_resolved);
        changed++;
    }
    return changed;
}
