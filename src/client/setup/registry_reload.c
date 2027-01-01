/* Load the new assets of the registries again when the active mods change.
 *
 * The asset core gives each new file of a mod a number in the free range of its table (asset_registry.h).
 * This file keeps, for each number, the path of the file that the number holds now. When the mods change,
 * a number whose file changed loads the new file, and a number with no file becomes empty. So a mod that
 * stops takes its sounds, textures and models away, and the base numbers below the range never change.
 */
#include "setup/registry_reload.h"

#include <stdint.h>
#include <string.h>

#include "assets.h"
#include "media_check.h"
#include "sr_os.h"

typedef struct RegistrySlot {
    char resolved[ASSET_PATH_SIZE];
    int loaded;
} RegistrySlot;

static RegistrySlot slots[ASSET_KIND_COUNT][ASSET_REGISTRY_MAX];

int registry_reload_changed(int kind, RegistryLoad load, RegistryClear clear)
{
    const AssetKindInfo *info = asset_kind_info(kind);
    int changed = 0, i;

    if (info == NULL)
        return 0;
    for (i = 0; i < info->capacity && i < ASSET_REGISTRY_MAX; i++) {
        RegistrySlot *slot = &slots[kind][i];
        int number = info->first + i;
        char now[ASSET_PATH_SIZE];
        int was_loaded = slot->loaded;

        if (asset_core_registry_file(kind, number, now, sizeof now) != 1)
            now[0] = 0;
        if (strcmp(now, slot->resolved) == 0)
            continue;
        slot->loaded = now[0] != 0 && load(number, now);
        /* The old file of another mod must not stay under a number that now names something else. */
        if (!slot->loaded && was_loaded)
            clear(number);
        /* A file that fails keeps its path here, so the next reload does not try it again. */
        strcpy(slot->resolved, now);
        changed++;
    }
    return changed;
}

int registry_file_passes(int kind, const char *path)
{
    size_t limit = kind == ASSET_KIND_SOUND ? MEDIA_SOUND_MAX_FILE : MEDIA_PNG_MAX_FILE;
    uint8_t *bytes;
    void *handle;
    size_t got;
    int ok;

    if (kind != ASSET_KIND_SOUND && kind != ASSET_KIND_TEXTURE)
        return 1;
    handle = asset_open(path);
    if (handle == NULL)
        return 0;
    bytes = (uint8_t *)os_malloc(limit + 1);
    if (bytes == NULL) {
        os_fclose(handle);
        return 0;
    }
    got = os_fread(bytes, 1, limit + 1, handle);
    os_fclose(handle);
    ok = got <= limit && (kind == ASSET_KIND_SOUND ? media_check_sound(bytes, got) : media_check_png(bytes, got)) == NULL;
    os_free(bytes);
    return ok;
}

int registry_number_loaded(int kind, int number)
{
    const AssetKindInfo *info = asset_kind_info(kind);
    int index;

    if (info == NULL)
        return 0;
    index = number - info->first;
    return index >= 0 && index < info->capacity && index < ASSET_REGISTRY_MAX && slots[kind][index].loaded;
}
