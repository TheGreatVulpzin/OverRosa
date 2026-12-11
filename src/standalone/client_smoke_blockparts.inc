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

/* On the main thread: put the free camera above the roofs and look down. The pitch of the second capture has the other sign. */
static float blockparts_pitch;

static void blockparts_view(void)
{
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];

    sr_data_game.death_camera_ticks = 0;
    sr_data_view = -1;
    camera->pos.y = 110.0f;
    camera->pitch = blockparts_pitch;
}

static int blockparts(void)
{
    int block;

    if (!click("Demo") || !wait_screen(game_screen, INPUT_FRAMES, 0, STEP_MS, "level game")) return 0;
    block = blockparts_find("rooftop");
    if (!consent_assert("blockparts-block-found", block >= 0) ||
        !consent_assert("blockparts-triangles", sr_data_area_block[block].num_tris >= BLOCKPARTS_TRIS_MIN) ||
        !consent_assert("blockparts-vertices", sr_data_area_block[block].num_verts >= 3 * BLOCKPARTS_TRIS_MIN)) return 0;
    blockparts_pitch = 1.0f;
    if (!run_on_main(blockparts_view) || !wait_screen(game_screen, BLOCKPARTS_SETTLE_FRAMES, 0, STEP_MS, "view down") || !shot("blockparts")) return 0;
    blockparts_pitch = -1.0f;
    return run_on_main(blockparts_view) && wait_screen(game_screen, BLOCKPARTS_SETTLE_FRAMES, 0, STEP_MS, "view down, other sign") &&
           shot("blockparts-up") && leave_game(main_screen);
}
