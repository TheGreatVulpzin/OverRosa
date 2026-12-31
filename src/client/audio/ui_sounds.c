/* The sounds of the menus.
 *
 * The menus run in the thread of the draw, and a tick can run at the same time. So an event only sets a mark, and the frame plays the marks at the place
 * where no tick runs. The game has no sound of its own for these events: with no mod nothing plays.
 */
#include "audio/ui_sounds.h"

#include "effect_mods.h"
#include "mod_files.h"
#include "render/effect_play.h"

static UiCatalog catalog;
static int effects[UI_EVENT_COUNT];
static volatile int marks[UI_EVENT_COUNT];
static int menu_before;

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

void ui_sounds_frame(int menu)
{
    int i;

    if (menu != menu_before)
        ui_sound(menu ? UI_OPEN : UI_CLOSE);
    menu_before = menu;
    for (i = 0; i < UI_EVENT_COUNT; i++)
        if (marks[i] != 0) {
            marks[i] = 0;
            effect_play_sounds(effects[i]);
        }
}
