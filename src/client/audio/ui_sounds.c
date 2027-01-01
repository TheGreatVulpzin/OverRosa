/* The sounds of the menus.
 *
 * The menus run in the thread of the draw, and a tick can run at the same time. So an event only sets a mark, and the frame plays the marks at the place
 * where no tick runs. The game has no sound of its own for these events: with no mod nothing plays.
 */
#include "audio/ui_sounds.h"

#include "audio/sound_mods.h"
#include "effect_mods.h"
#include "mod_files.h"
#include "render/effect_play.h"
#include "sr_runtime.h"

enum { PHASE_LOBBY = 1, PHASE_ROUND, PHASE_END, SEEN_TICKS = 30 };

static UiCatalog catalog;
static int effects[UI_EVENT_COUNT];
static volatile int marks[UI_EVENT_COUNT];
static int menu_before;
static int phase_now, phase_since; /* the part of the round (Game.state), and the tick when it began */

void ui_sounds_reload(void)
{
    size_t length;
    const char *text = mod_files_records(&length), *mod, *ref;
    int i;

    ui_catalog_build(&catalog, text, length);
    for (i = 0; i < UI_EVENT_COUNT; i++) {
        effects[i] = ui_catalog_event(&catalog, (UiEvent)i, &mod, &ref) ? effect_mods_find(mod, ref) : EFFECT_NOT_SET;
        marks[i] = 0;
    }
}

const UiCatalog *ui_sounds_catalog(void)
{
    return &catalog;
}

void ui_sound(UiEvent event)
{
    marks[event] = 1;
}

/* A player who joins sees the part change too, when the first packet comes. So only a part that was there for some time counts. */
static void look_at_round(void)
{
    const int phase = sr_data_game.running != 0 ? sr_data_game.state : 0, ticks = (int)sr_data_area_sector.sim_ticks;

    if (phase == phase_now) {
        /* The ticks start again with each round. */
        if (ticks < phase_since)
            phase_since = ticks;
        return;
    }
    if (ticks - phase_since >= SEEN_TICKS) {
        if (phase_now == PHASE_LOBBY && phase == PHASE_ROUND)
            ui_sound(UI_ROUND_START);
        else if (phase_now == PHASE_ROUND && phase == PHASE_END)
            ui_sound(UI_ROUND_END);
    }
    phase_now = phase;
    phase_since = ticks;
}

void ui_sounds_frame(int menu)
{
    int i;

    if (menu != menu_before)
        ui_sound(menu ? UI_OPEN : UI_CLOSE);
    menu_before = menu;
    look_at_round();
    for (i = 0; i < UI_EVENT_COUNT; i++)
        if (marks[i] != 0) {
            const int of_round = i == UI_ROUND_START || i == UI_ROUND_END;

            marks[i] = 0;
            /* All the players of a round get the same one of a sound with sync. */
            sound_mods_seed(of_round ? (unsigned)sr_game.round_number * 4u + (unsigned)phase_now + 1u : 0);
            effect_play_sounds(effects[i], of_round);
        }
}
