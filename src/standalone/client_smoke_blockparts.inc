/* The blockparts scenario (slice S5b, step 3): a local game with a mod that replaces the block "rooftop" by a block of version 3.
 * The block has one part, a pyramid from the model registry, so every roof cell of the city gets a pyramid. The scenario checks that
 * the triangles of the part are in the mesh of the block, takes a capture, and leaves. The files of the mod come from smoke.py. */
#include "data/game.h"

enum { BLOCKPARTS_TRIS_MIN = 8, BLOCKPARTS_SETTLE_FRAMES = 70 };

static int blockparts_find(const char *name)
{
    int i;

    for (i = 0; i < SR_MAX_AREA_BLOCK; i++)
        if (strcmp(sr_data_area_block[i].name, name) == 0)
            return i;
    return -1;
}

/* On the main thread: put the free camera inside the first special interior block of the city. The parts of the mod show only
 * there, because the game draws the special blocks of an interior and nothing else of a block file. The pitch is the shot number. */
static float blockparts_pitch;
static int blockparts_found;

static void blockparts_view(void)
{
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];
    int sector, i;

    sr_data_game.death_camera_ticks = 0;
    sr_data_view = -1;
    camera->pitch = 0.25f;
    camera->yaw = blockparts_pitch;
    for (sector = 0; sector < 0x2000 && !blockparts_found; sector++) {
        const BlockSector *block = &sr_data_area_sector.records[sector];

        const Area *area = &sr_data_area[block->area];

        if (!block->used)
            continue;
        for (i = 0; i < 512; i++)
            if ((block->interior[i] & 0xe0000000u) == 0x80000000u && (block->interior[i] & 0xffff) < SR_MAX_AREA_BLOCK &&
                sr_data_area_block[block->interior[i] & 0xffff].num_tris >= BLOCKPARTS_TRIS_MIN) {
                camera->pos.x = area->origin.x + ((float)block->pos[0] * 8.0f + (float)(i % 8) - 1.5f) * area->block_size;
                camera->pos.y = area->origin.y + ((float)block->pos[1] * 8.0f + (float)(i / 64) + 0.8f) * area->block_size;
                camera->pos.z = area->origin.z + ((float)block->pos[2] * 8.0f + (float)((i / 8) % 8) + 0.5f) * area->block_size;
                fprintf(stderr, "SMOKE SPECIAL word=%08x index=%d sector=%d area=%d pos=%d %d %d size=%.2f origin=%.1f %.1f %.1f camera=%.1f %.1f %.1f\n",
                        block->interior[i], i, sector, block->area, block->pos[0], block->pos[1], block->pos[2], area->block_size,
                        area->origin.x, area->origin.y, area->origin.z, camera->pos.x, camera->pos.y, camera->pos.z);
                blockparts_found = 1;
                break;
            }
    }
}

static int blockparts(void)
{
    int block;

    /* The building editor opens a world with this one building alone, so the part is easy to find. */
    if (!click("Editor") || !wait_screen(list_screen, INPUT_FRAMES, 0, STEP_MS, "building list") ||
        !click("parkinggarage") || !wait_screen(game_screen, INPUT_FRAMES, 0, STEP_MS, "building game")) return 0;
    block = blockparts_find("rooftop");
    if (!consent_assert("blockparts-block-found", block >= 0) ||
        !consent_assert("blockparts-triangles", sr_data_area_block[block].num_tris >= BLOCKPARTS_TRIS_MIN) ||
        !consent_assert("blockparts-vertices", sr_data_area_block[block].num_verts >= 3 * BLOCKPARTS_TRIS_MIN)) return 0;
    {
        static const char *const names[4] = {"blockparts-a", "blockparts-b", "blockparts-c", "blockparts-d"};
        int turn;

        for (turn = 0; turn < 4; turn++) {
            blockparts_pitch = (float)turn * 1.5707964f;
            if (!run_on_main(blockparts_view) || !wait_screen(game_screen, BLOCKPARTS_SETTLE_FRAMES, 0, STEP_MS, "view of the part") ||
                !consent_assert("blockparts-camera-placed", blockparts_found) || !shot(names[turn])) return 0;
        }
    }
    return leave_game(list_screen) && click("Exit") && wait_screen(main_screen, INPUT_FRAMES, 0, STEP_MS, "back to main");
}
