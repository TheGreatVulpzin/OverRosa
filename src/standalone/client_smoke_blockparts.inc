/* The blockparts scenario (slice S5b, step 3): the building editor opens a building with one block, "rooftop", in the middle. A mod
 * replaces the block files by files of version 3 with parts, models from the model registry. The scenario checks that the
 * triangles of the part are in the mesh of the block, puts the free camera next to the block, and takes four captures. The files of
 * the mod and the building come from smoke.py. */
#include <math.h>
#include "data/game.h"

enum { BLOCKPARTS_TRIS_MIN = 1000, BLOCKPARTS_SETTLE_FRAMES = 70 };

/* The built in part has more than 1000 triangles, and that tells its block from the other special blocks of the building. A model of
 * the owner (SR_SMOKE_PARTS) can have any size, down to one triangle, and the building has only this one block. */
static int blockparts_tris_min(void)
{
    return getenv("SR_SMOKE_PARTS") != NULL ? 1 : BLOCKPARTS_TRIS_MIN;
}

static int blockparts_find(const char *name)
{
    int i;

    for (i = 0; i < SR_MAX_AREA_BLOCK; i++)
        if (strcmp(sr_data_area_block[i].name, name) == 0)
            return i;
    return -1;
}

/* On the main thread: find the first special interior block of the world and put the free camera round the parts. The game
 * draws the special blocks of an interior and nothing else of a block file, so the parts show only there. The corner of the
 * block is kept in the world, in the units of the world. The shot number turns the camera round the middle of the parts. */
static int blockparts_turn;
static int blockparts_found;
static float blockparts_corner[3], blockparts_cell;

static void blockparts_view(void)
{
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];
    const char *text = getenv("SR_SMOKE_SCALE");
    /* The same scale and corner as blockparts_scale of smoke.py: the parts start at the middle of the cell, or at its corner. */
    const float scale = text != NULL ? (float)atof(text) : 0.7f, corner = 0.5f - 0.5f * scale > 0.0f ? 0.5f - 0.5f * scale : 0.0f;
    const float yaw = (float)blockparts_turn * 1.5707964f;
    float middle[3], distance;
    int sector, i;

    sr_data_game.death_camera_ticks = 0;
    sr_data_view = -1;
    for (sector = 0; sector < 0x2000 && !blockparts_found; sector++) {
        const BlockSector *block = &sr_data_area_sector.records[sector];
        const Area *area = &sr_data_area[block->area];

        if (!block->used)
            continue;
        for (i = 0; i < 512; i++)
            if ((block->interior[i] & 0xe0000000u) == 0x80000000u && (block->interior[i] & 0xffff) < SR_MAX_AREA_BLOCK &&
                sr_data_area_block[block->interior[i] & 0xffff].num_tris >= blockparts_tris_min()) {
                blockparts_cell = area->block_size;
                blockparts_corner[0] = area->origin.x + ((float)block->pos[0] * 8.0f + (float)(i % 8)) * area->block_size;
                blockparts_corner[1] = area->origin.y + ((float)block->pos[1] * 8.0f + (float)(i / 64)) * area->block_size;
                blockparts_corner[2] = area->origin.z + ((float)block->pos[2] * 8.0f + (float)((i / 8) % 8)) * area->block_size;
                blockparts_found = 1;
                break;
            }
    }
    if (!blockparts_found)
        return;
    middle[0] = blockparts_corner[0] + (corner + 0.5f * scale) * blockparts_cell;
    /* SR_SMOKE_HEIGHT is the height to look at, as a part of the height of the parts (0.5 by default), and SR_SMOKE_ZOOM scales the
     * distance of the camera (1 by default): the two make a close look at a part of a model, such as its head. */
    middle[1] = blockparts_corner[1] + (0.1f + (getenv("SR_SMOKE_HEIGHT") != NULL ? (float)atof(getenv("SR_SMOKE_HEIGHT")) : 0.5f) * scale) * blockparts_cell;
    middle[2] = blockparts_corner[2] + (corner + 0.5f * scale) * blockparts_cell;
    distance = (1.6f * scale + 0.8f) * blockparts_cell * (getenv("SR_SMOKE_ZOOM") != NULL ? (float)atof(getenv("SR_SMOKE_ZOOM")) : 1.0f);
    /* The camera looks along (sin yaw, -cos yaw) in x and z. */
    camera->pos.x = middle[0] - sinf(yaw) * distance;
    camera->pos.y = middle[1];
    camera->pos.z = middle[2] + cosf(yaw) * distance;
    camera->yaw = yaw;
    camera->pitch = 0.1f;
}

static int blockparts(void)
{
    int block;

    /* The building editor opens a world with this one building alone, so the part is easy to find. */
    if (!click("Editor") || !wait_screen(list_screen, INPUT_FRAMES, 0, STEP_MS, "building list") ||
        !click("blockpart") || !wait_screen(game_screen, INPUT_FRAMES, 0, STEP_MS, "building game")) return 0;
    block = blockparts_find("rooftop");
    if (!consent_assert("blockparts-block-found", block >= 0) ||
        !consent_assert("blockparts-triangles", sr_data_area_block[block].num_tris >= blockparts_tris_min()) ||
        !consent_assert("blockparts-vertices", sr_data_area_block[block].num_verts >= 3 * blockparts_tris_min())) return 0;
    {
        static const char *const names[4] = {"blockparts-a", "blockparts-b", "blockparts-c", "blockparts-d"};
        int turn;

        for (turn = 0; turn < 4; turn++) {
            blockparts_turn = turn;
            if (!run_on_main(blockparts_view) || !wait_screen(game_screen, BLOCKPARTS_SETTLE_FRAMES, 0, STEP_MS, "view of the part") ||
                !consent_assert("blockparts-camera-placed", blockparts_found) || !shot(names[turn])) return 0;
        }
    }
    /* The game timers add up the build of every interior mesh since the start. The numbers go to the log for the notes about limits. */
    fprintf(stderr, "BENCH interior_build_ms %d\nBENCH interior_setup_ms %d\nBENCH interior_optimize_ms %d\nBENCH interior_neighbors_ms %d\nBENCH interior_alloc_ms %d\nBENCH interior_models %d\n",
            sr_data_timer[sr_data_timerlist.buildinterior].ms, sr_data_timer[sr_data_timerlist.setupinterior].ms,
            sr_data_timer[sr_data_timerlist.optimizeinterior].ms, sr_data_timer[sr_data_timerlist.shadowinterior].ms,
            sr_data_timer[sr_data_timerlist.allocinterior].ms, (int)cl_data_interior_model_count);
    return leave_game(list_screen) && click("Exit") && wait_screen(main_screen, INPUT_FRAMES, 0, STEP_MS, "back to main");
}
