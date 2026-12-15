/* The model slots of the client.
 *
 * Every model of the game is made by code at the start. A slot is an item model that a mod can
 * replace with a file: the file model/<slot name>.csm of a mod. A slot has a name, the item whose
 * model it is, and the builder of its default model. Each slot keeps the path of the file that its
 * model came from, so a change of the active mods loads again only the models that changed.
 *
 * A second table holds the models that come from a file only: a file model/<name>.csm of a mod with a
 * name that is not a slot. Such a model has no builder and no item. It gets a number of the model
 * registry, above the models of the base (asset_registry.h), and the table of registry_reload.c keeps
 * its file. When the mod stops, the model becomes empty. The rows of the slots above do not change.
 */
#include "textures/model_slots.h"

#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "client.h"
#include "items.h"
#include "sr_runtime.h"
#include "textures/item_models.h"
#include "setup/registry_reload.h"
#include "textures/model_files.h"
#include "textures/models.h"
#include "textures/prop_clips.h"
#include "textures/small_models.h"

#define g_modellist sr_data_modellist

typedef enum { BUILD_GUN, BUILD_CASH, BUILD_BOX, BUILD_PHONE } BuildKind;

typedef struct ModelSlot {
    const char *name;
    int item;
    BuildKind kind;
    float half_x, half_y, half_z;
    char resolved[ASSET_PATH_SIZE];
} ModelSlot;

/* The guns, the magazines and the cell phone. The sizes are the half sizes of a box model. */
static ModelSlot slots[] = {
    {"item_ak47", ITEM_AK47, BUILD_GUN, 0, 0, 0, ""},
    {"item_ak47_magazine", ITEM_AK47_MAGAZINE, BUILD_BOX, 0.03125f, 0.0625f, 0.0625f, ""},
    {"item_m16", ITEM_M16, BUILD_GUN, 0, 0, 0, ""},
    {"item_m16_magazine", ITEM_M16_MAGAZINE, BUILD_BOX, 0.03125f, 0.0625f, 0.0625f, ""},
    {"item_magnum", ITEM_MAGNUM, BUILD_CASH, 0, 0, 0, ""},
    {"item_mp5", ITEM_MP5, BUILD_GUN, 0, 0, 0, ""},
    {"item_mp5_magazine", ITEM_MP5_MAGAZINE, BUILD_BOX, 0.03125f, 0.0625f, 0.0625f, ""},
    {"item_uzi", ITEM_UZI, BUILD_CASH, 0, 0, 0, ""},
    {"item_uzi_magazine", ITEM_UZI_MAGAZINE, BUILD_BOX, 0.03125f, 0.078125f, 0.0625f, ""},
    {"item_9mm", ITEM_9MM, BUILD_CASH, 0, 0, 0, ""},
    {"item_9mm_magazine", ITEM_9MM_MAGAZINE, BUILD_BOX, 0.03125f, 0.0625f, 0.0625f, ""},
    {"item_cell_phone", ITEM_CELL_PHONE, BUILD_PHONE, 0.0625f, 0.1875f, 0.0625f, ""},
};

enum { NUM_SLOTS = sizeof slots / sizeof slots[0] };

/* The game path of the file of a slot. */
static int slot_path(const ModelSlot *slot, char *path, size_t size)
{
    int length = snprintf(path, size, "model/%s.csm", slot->name);

    return length > 0 && (size_t)length < size;
}

static void build_default(const ModelSlot *slot)
{
    int model = g_modellist.item[slot->item];

    prop_clips_unregister(model);
    switch (slot->kind) {
    case BUILD_GUN:
        creategunmodel2(model, slot->item);
        break;
    case BUILD_CASH:
        createcashmodel(model, slot->item);
        break;
    case BUILD_BOX:
        createboxmodel(model, slot->half_x, slot->half_y, slot->half_z);
        break;
    case BUILD_PHONE:
        createcellphonemodel(model, slot->half_x, slot->half_y, slot->half_z);
        break;
    }
}

void models_build_defaults(void)
{
    int i;

    for (i = 0; i < NUM_SLOTS; i++) {
        build_default(&slots[i]);
        /* The model came from the game: the resolved path is the game path. */
        slot_path(&slots[i], slots[i].resolved, sizeof slots[i].resolved);
    }
}

/* Load the file of a mod into a number of the model registry. A number below the free range or past the
 * table of models is refused, so a mod never takes a model of the base. */
static int load_registry_model(int model, const char *file)
{
    if (model < ASSET_MODEL_FIRST || model < g_modellist.count || model >= ASSET_MODEL_TABLE ||
        model >= SR_MODEL_SLOTS)
        return 0;
    return loadmodelcsm_file(model, file);
}

/* A model of a mod went away: the number becomes a model with no vertex and no triangle. */
static void clear_registry_model(int model)
{
    if (model < ASSET_MODEL_FIRST || model >= ASSET_MODEL_TABLE || model >= SR_MODEL_SLOTS)
        return;
    prop_clips_unregister(model);
    cl_data_modeltemp.num_verts = 0;
    cl_data_modeltemp.num_tris = 0;
    cl_data_modeltemp.num_quads = 0;
    cl_data_modeltemp.num_lines = 0;
    copymodel(model);
}

int models_reload_changed(void)
{
    int changed = 0, i;

    for (i = 0; i < NUM_SLOTS; i++) {
        ModelSlot *slot = &slots[i];
        char game_path[ASSET_PATH_SIZE], now[ASSET_PATH_SIZE], file[ASSET_PATH_SIZE];
        int source;

        if (!slot_path(slot, game_path, sizeof game_path))
            continue;
        source = asset_path(game_path, now, sizeof now);
        if (source < 0 || strcmp(now, slot->resolved) == 0)
            continue;
        if (source == 1) {
            snprintf(file, sizeof file, "%s.csm", slot->name);
            if (!loadmodelcsm(g_modellist.item[slot->item], file))
                continue;
        } else {
            build_default(slot);
        }
        snprintf(slot->resolved, sizeof slot->resolved, "%s", now);
        changed++;
    }
    return changed + registry_reload_changed(ASSET_KIND_MODEL, load_registry_model, clear_registry_model);
}

int model_slot_count(void)
{
    return NUM_SLOTS;
}

const char *model_slot_name(int index)
{
    return index >= 0 && index < NUM_SLOTS ? slots[index].name : NULL;
}

int model_slot_model(int index)
{
    return index >= 0 && index < NUM_SLOTS ? g_modellist.item[slots[index].item] : -1;
}
