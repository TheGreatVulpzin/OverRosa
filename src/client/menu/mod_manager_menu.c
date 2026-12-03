/* The screen of the Mod Manager. See mod_manager_menu.h. */
#include "menu/mod_manager_menu.h"

#include <stdio.h>
#include <string.h>

#include "asset_core.h"
#include "client.h"
#include "input/keyboard.h"
#include "input/mouse.h"
#include "menu/items.h"
#include "overrosa/asset_cache.h"
#include "overrosa/cache_disk.h"
#include "overrosa/mod_manager.h"
#include "overrosa/trusted_hosts.h"
#include "overrosa/url_fetch.h"
#include "render/draw2d.h"
#include "render/text.h"
#include "setup/asset_reload.h"
#include "setup/world_reload.h"
#include "sr_runtime.h"
#include "system_libs.h"

#define KEY_ESCAPE 0x29
#define OPTION_KEY 1
#define OPTION_TOGGLE 10
#define OPTION_DISABLED 20
#define GL_COLOR_BUFFER_BIT 0x4000
#define NO_BITMAP_VALUE (-1)

/* The numbers of the items, in the order that the screen makes them. Item 0 is empty: the loop ends when it
 * is pressed. The rows come last: two items for each row (the toggle or the Remove button, and the row). */
enum { ITEM_BACK = 1, ITEM_TAB_MODS = 2, ITEM_TAB_SITES = 3, ITEM_SCROLL_UP = 4, ITEM_SCROLL_DOWN = 5, ITEM_FIRST_ROW = 6 };

enum { TAB_MODS = 0, TAB_SITES = 1 };

enum {
    MARGIN_LEFT = 24, MARGIN_RIGHT = 1000, FULL_WIDTH = MARGIN_RIGHT - MARGIN_LEFT,
    TITLE_HEIGHT = 40, TAB_Y = 54, TAB_WIDTH = 150, TAB_HEIGHT = 26, TAB_GAP = 6, BODY_Y = 92,
    ROW_HEIGHT = 28, TABLE_HEAD = 28, TABLE_PAD = 4, ROWS = 12,
    LEFT_WIDTH = 632, SIDE_X = 672, SIDE_WIDTH = MARGIN_RIGHT - 672,
    COLUMN_TOGGLE = 32, COLUMN_NAME = 72, COLUMN_VERSION = 340, COLUMN_STATUS = 470,
    BOTTOM_Y = 636, BUTTON_WIDTH = 237
};

typedef struct Site {
    char host[URL_HOST_MAX + 1];
    int built_in;
} Site;

typedef struct Manager {
    ModEntry mods[MOD_MANAGER_MAX];
    int mod_count;
    Site sites[MOD_MANAGER_MAX + 8];
    int site_count;
    int tab;
    int scroll;
    int selected;
    /* The values that the toggles of the visible rows show. A toggle that differs from its mod was pressed. */
    int on[ROWS];
    int changed;
    char note[80];
} Manager;

/* ---- helpers ---- */

static void write_text(const char *text, float x, float y, float size, unsigned flags, float shade)
{
    drawtext("/s", x, y, size, flags, shade, shade, shade, 1.0f, text);
}

static void panel(float x, float y, float width, float height)
{
    drawbitmap(NO_BITMAP_VALUE, x, y, width, height, 0, 0.0f, 0.0f, 0.0f, 0.55f);
}

static void head_band(float x, float y, float width, float height)
{
    drawbitmap(NO_BITMAP_VALUE, x, y, width, height, 0, 0.0f, 0.0f, 0.0f, 0.4f);
}

static void rule(float x, float y, float width)
{
    drawbitmap(NO_BITMAP_VALUE, x, y, width, 1.0f, 0, 1.0f, 1.0f, 1.0f, 0.2f);
}

static float table_height(void)
{
    return (float)(TABLE_HEAD + ROWS * ROW_HEIGHT + TABLE_PAD);
}

static void size_text(uint64_t bytes, char *out, size_t size)
{
    if (bytes >= 1024ull * 1024ull)
        snprintf(out, size, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
    else if (bytes >= 1024ull)
        snprintf(out, size, "%u KB", (unsigned)((bytes + 512) / 1024));
    else
        snprintf(out, size, "%u B", (unsigned)bytes);
}

/* Say if a button was pressed, and use the press up (the menu keeps a press until the next click). */
static int pressed(int item)
{
    int result = item < cl_data_menu_item_count && cl_data_menu_items[item].pressed != 0;

    if (result)
        cl_data_menu_items[item].pressed = 0;
    return result;
}

static int row_count(const Manager *m)
{
    return m->tab == TAB_MODS ? m->mod_count : m->site_count;
}

static void keep_scroll(Manager *m)
{
    int count = row_count(m), last = count > ROWS ? count - ROWS : 0;

    if (m->scroll > last)
        m->scroll = last;
    if (m->scroll < 0)
        m->scroll = 0;
}

/* ---- the data ---- */

static void load_sites(Manager *m)
{
    static char trusted[TRUSTED_HOSTS_MAX][URL_HOST_MAX + 1];
    const char *const *built_in;
    int built_in_count, count, i;

    m->site_count = 0;
    built_in = url_default_trusted(&built_in_count);
    for (i = 0; i < built_in_count && m->site_count < (int)(sizeof m->sites / sizeof m->sites[0]); i++) {
        snprintf(m->sites[m->site_count].host, sizeof m->sites[0].host, "%s", built_in[i]);
        m->sites[m->site_count++].built_in = 1;
    }
    count = trusted_hosts_load(trusted, TRUSTED_HOSTS_MAX);
    for (i = 0; i < count && m->site_count < (int)(sizeof m->sites / sizeof m->sites[0]); i++) {
        snprintf(m->sites[m->site_count].host, sizeof m->sites[0].host, "%s", trusted[i]);
        m->sites[m->site_count++].built_in = 0;
    }
}

static void load_all(Manager *m)
{
    memset(m, 0, sizeof *m);
    mod_manager_init(cache_disk_fs());
    trusted_hosts_init(cache_disk_fs(), TRUSTED_HOSTS_PATH);
    m->mod_count = mod_manager_scan(m->mods, MOD_MANAGER_MAX);
    load_sites(m);
    m->selected = m->mod_count > 0 ? 0 : -1;
}

/* Put the list in use: write active.txt and load the mods again. The files of the game are read again. */
static void apply(Manager *m)
{
    if (!mod_manager_save(m->mods, m->mod_count)) {
        snprintf(m->note, sizeof m->note, "The list could not be saved.");
        return;
    }
    asset_core_mods_load();
    asset_reload_changed();
    world_reload_changed();
    m->note[0] = 0;
    m->changed = 1;
}

/* ---- the items ---- */

static void make_items(Manager *m)
{
    float x = (float)MARGIN_LEFT;
    int i, rows;

    cl_data_menu_item_count = 0;
    createmenuitemempty();
    createmenubutton("Back", x, (float)BOTTOM_Y, (float)BUTTON_WIDTH, 24.0f, 14.0f, 8, 1.0f, 1.0f, 1.0f, 1.0f);
    setmenuitem(OPTION_KEY, KEY_ESCAPE);
    createmenubutton("My Mods", (float)MARGIN_LEFT, (float)TAB_Y, (float)TAB_WIDTH, (float)TAB_HEIGHT, 14.0f, 0, 1.0f, 1.0f, 1.0f,
                     m->tab == TAB_MODS ? 1.0f : 0.7f);
    createmenubutton("Trusted Websites", (float)(MARGIN_LEFT + TAB_WIDTH + TAB_GAP), (float)TAB_Y, (float)TAB_WIDTH, (float)TAB_HEIGHT, 14.0f, 0,
                     1.0f, 1.0f, 1.0f, m->tab == TAB_SITES ? 1.0f : 0.7f);
    if (row_count(m) > ROWS) {
        float arrows = m->tab == TAB_MODS ? (float)(MARGIN_LEFT + LEFT_WIDTH) : (float)MARGIN_RIGHT;

        createmenubutton("^", arrows - 60.0f, (float)BODY_Y + 2.0f, 24.0f, 24.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
        createmenubutton("v", arrows - 32.0f, (float)BODY_Y + 2.0f, 24.0f, 24.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
    } else {
        createmenuitemempty();
        createmenuitemempty();
    }
    rows = row_count(m) - m->scroll < ROWS ? row_count(m) - m->scroll : ROWS;
    for (i = 0; i < rows; i++) {
        float y = (float)BODY_Y + (float)(TABLE_HEAD + i * ROW_HEIGHT);
        int index = m->scroll + i;

        if (m->tab == TAB_MODS) {
            /* The toggle of a mod. A mod with a problem has a toggle that cannot change. */
            m->on[i] = m->mods[index].active;
            createmenubutton("", (float)COLUMN_TOGGLE - 4.0f, y + 2.0f, 28.0f, 24.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
            setmenuitem(OPTION_TOGGLE, &m->on[i], 1);
            if (m->mods[index].problem != MOD_OK)
                setmenuitem(OPTION_DISABLED);
            createmenubutton("", (float)COLUMN_NAME, y + 2.0f, (float)(LEFT_WIDTH - 60), 24.0f, 12.0f, 0, 1.0f, 1.0f, 1.0f, 0.0f);
        } else if (!m->sites[index].built_in) {
            createmenubutton("Remove", (float)(MARGIN_RIGHT - 92), y + 2.0f, 80.0f, 24.0f, 12.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
            createmenuitemempty();
        } else {
            createmenuitemempty();
            createmenuitemempty();
        }
    }
}

/* ---- the screens ---- */

static void draw_mods(Manager *m)
{
    float top = (float)BODY_Y, height = table_height();
    int shown = m->mod_count - m->scroll < ROWS ? m->mod_count - m->scroll : ROWS, i;
    char text[128];

    panel((float)MARGIN_LEFT, top, (float)LEFT_WIDTH, height);
    head_band((float)MARGIN_LEFT, top, (float)LEFT_WIDTH, (float)(TABLE_HEAD - 2));
    write_text("MODS", (float)COLUMN_NAME, top + 8.0f, 14.0f, 0, 1.0f);
    write_text("VERSION", (float)COLUMN_VERSION, top + 8.0f, 14.0f, 0, 1.0f);
    write_text("STATUS", (float)COLUMN_STATUS, top + 8.0f, 14.0f, 0, 1.0f);
    rule((float)MARGIN_LEFT, top + (float)(TABLE_HEAD - 2), (float)LEFT_WIDTH);
    for (i = 0; i < shown; i++) {
        const ModEntry *mod = &m->mods[m->scroll + i];
        float y = top + (float)(TABLE_HEAD + i * ROW_HEIGHT);

        if (m->scroll + i == m->selected)
            drawbitmap(NO_BITMAP_VALUE, (float)MARGIN_LEFT, y, (float)LEFT_WIDTH, (float)ROW_HEIGHT - 1.0f, 0, 1.0f, 1.0f, 1.0f, 0.1f);
        snprintf(text, sizeof text, "%.34s", mod->name);
        write_text(text, (float)COLUMN_NAME, y + 8.0f, 14.0f, 0, 1.0f);
        write_text(mod->version, (float)COLUMN_VERSION, y + 8.0f, 14.0f, 0, 1.0f);
        if (mod->problem != MOD_OK)
            write_text(mod_manager_problem_text(mod->problem), (float)COLUMN_STATUS, y + 8.0f, 14.0f, 0, 0.65f);
        else
            write_text(mod->active ? "On" : "Off", (float)COLUMN_STATUS, y + 8.0f, 14.0f, 0, mod->active ? 1.0f : 0.65f);
        rule((float)MARGIN_LEFT, y + (float)ROW_HEIGHT - 1.0f, (float)LEFT_WIDTH);
    }
    if (m->mod_count == 0)
        write_text("No mods. Put a mod folder in overrosa/mods.", (float)COLUMN_NAME, top + (float)TABLE_HEAD + 8.0f, 14.0f, 0, 0.65f);
    snprintf(text, sizeof text, "%d of %d mods are on", mod_manager_active_count(m->mods, m->mod_count), ASSET_MAX_MODS);
    write_text(text, (float)MARGIN_LEFT + 8.0f, top + height + 8.0f, 14.0f, 0, 1.0f);
    if (m->note[0] != 0)
        write_text(m->note, (float)MARGIN_LEFT + 8.0f, top + height + 30.0f, 14.0f, 0, 1.0f);

    /* The side panel: the mod that is selected. */
    panel((float)SIDE_X, top, (float)SIDE_WIDTH, height);
    head_band((float)SIDE_X, top, (float)SIDE_WIDTH, (float)(TABLE_HEAD - 2));
    write_text("DETAILS", (float)(SIDE_X + 12), top + 8.0f, 14.0f, 0, 1.0f);
    rule((float)SIDE_X, top + (float)(TABLE_HEAD - 2), (float)SIDE_WIDTH);
    if (m->selected >= 0 && m->selected < m->mod_count) {
        const ModEntry *mod = &m->mods[m->selected];
        float y = top + 44.0f;
        char size[24];

        snprintf(text, sizeof text, "%.28s", mod->name);
        write_text(text, (float)(SIDE_X + 12), y, 20.0f, 0, 1.0f);
        y += 34.0f;
        write_text("Version", (float)(SIDE_X + 12), y, 14.0f, 0, 0.65f);
        write_text(mod->version, (float)(SIDE_X + 120), y, 14.0f, 0, 1.0f);
        y += 26.0f;
        write_text("ID", (float)(SIDE_X + 12), y, 14.0f, 0, 0.65f);
        snprintf(text, sizeof text, "%.28s", mod->id);
        write_text(text, (float)(SIDE_X + 120), y, 14.0f, 0, 1.0f);
        y += 26.0f;
        write_text("Files", (float)(SIDE_X + 12), y, 14.0f, 0, 0.65f);
        size_text(mod->bytes, size, sizeof size);
        snprintf(text, sizeof text, "%d (%s)", mod->files, size);
        write_text(text, (float)(SIDE_X + 120), y, 14.0f, 0, 1.0f);
        y += 26.0f;
        write_text("Status", (float)(SIDE_X + 12), y, 14.0f, 0, 0.65f);
        write_text(mod->problem != MOD_OK ? mod_manager_problem_text(mod->problem) : (mod->active ? "On" : "Off"), (float)(SIDE_X + 120), y, 14.0f,
                   0, 1.0f);
    }
}

static void draw_sites(Manager *m)
{
    float top = (float)BODY_Y, height = table_height();
    int shown = m->site_count - m->scroll < ROWS ? m->site_count - m->scroll : ROWS, i;

    panel((float)MARGIN_LEFT, top, (float)FULL_WIDTH, height);
    head_band((float)MARGIN_LEFT, top, (float)FULL_WIDTH, (float)(TABLE_HEAD - 2));
    write_text("WEBSITES", (float)COLUMN_NAME, top + 8.0f, 14.0f, 0, 1.0f);
    write_text("SOURCE", (float)COLUMN_VERSION + 200.0f, top + 8.0f, 14.0f, 0, 1.0f);
    rule((float)MARGIN_LEFT, top + (float)(TABLE_HEAD - 2), (float)FULL_WIDTH);
    for (i = 0; i < shown; i++) {
        const Site *site = &m->sites[m->scroll + i];
        float y = top + (float)(TABLE_HEAD + i * ROW_HEIGHT);

        write_text(site->host, (float)COLUMN_NAME, y + 8.0f, 14.0f, 0, 1.0f);
        write_text(site->built_in ? "Built in" : "Added by you", (float)COLUMN_VERSION + 200.0f, y + 8.0f, 14.0f, 0, site->built_in ? 0.65f : 1.0f);
        rule((float)MARGIN_LEFT, y + (float)ROW_HEIGHT - 1.0f, (float)FULL_WIDTH);
    }
    write_text("The client downloads files only from these websites, and from the websites that you allow on the join screen.",
               (float)MARGIN_LEFT + 8.0f, top + height + 8.0f, 14.0f, 0, 1.0f);
}

static void draw_screen(Manager *m)
{
    panel((float)MARGIN_LEFT, 8.0f, (float)FULL_WIDTH, (float)TITLE_HEIGHT);
    write_text("Mod Manager", (float)(MARGIN_LEFT + FULL_WIDTH / 2), 18.0f, 20.0f, 1, 1.0f);
    {
        int t;

        for (t = 0; t < 2; t++) {
            float x = (float)(MARGIN_LEFT + t * (TAB_WIDTH + TAB_GAP));

            panel(x, (float)TAB_Y, (float)TAB_WIDTH, (float)TAB_HEIGHT);
            if (t == m->tab) {
                drawbitmap(NO_BITMAP_VALUE, x, (float)TAB_Y, (float)TAB_WIDTH, (float)TAB_HEIGHT, 0, 1.0f, 1.0f, 1.0f, 0.12f);
                drawbitmap(NO_BITMAP_VALUE, x, (float)(TAB_Y + TAB_HEIGHT - 2), (float)TAB_WIDTH, 2.0f, 0, 1.0f, 1.0f, 1.0f, 0.9f);
            }
        }
    }
    if (m->tab == TAB_MODS)
        draw_mods(m);
    else
        draw_sites(m);
}

/* ---- the input ---- */

static void read_input(Manager *m)
{
    int i, rows;

    if (pressed(ITEM_TAB_MODS) && m->tab != TAB_MODS) {
        m->tab = TAB_MODS;
        m->scroll = 0;
    }
    if (pressed(ITEM_TAB_SITES) && m->tab != TAB_SITES) {
        m->tab = TAB_SITES;
        m->scroll = 0;
    }
    if (pressed(ITEM_SCROLL_UP))
        m->scroll--;
    if (pressed(ITEM_SCROLL_DOWN))
        m->scroll++;
    keep_scroll(m);
    rows = row_count(m) - m->scroll < ROWS ? row_count(m) - m->scroll : ROWS;
    for (i = 0; i < rows; i++) {
        int index = m->scroll + i;

        if (m->tab == TAB_MODS) {
            if (m->on[i] != m->mods[index].active) {
                int at = mod_manager_toggle(m->mods, m->mod_count, index);

                if (at >= 0) {
                    m->selected = at;
                    apply(m);
                } else {
                    snprintf(m->note, sizeof m->note, "At most %d mods can be on.", ASSET_MAX_MODS);
                }
                break;
            }
            if (pressed(ITEM_FIRST_ROW + i * 2 + 1))
                m->selected = index;
        } else if (pressed(ITEM_FIRST_ROW + i * 2)) {
            trusted_hosts_remove(m->sites[index].host);
            load_sites(m);
            keep_scroll(m);
            break;
        }
    }
}

void __cdecl modmanagermenu(void)
{
    static Manager manager;
    Manager *m = &manager;

    resetmenuitems();
    load_all(m);
    while (cl_data_menu_items[0].pressed == 0 && cl_data_audio_menu_back == 0) {
        glClearColor(sr_data_menucolor[0], sr_data_menucolor[1], sr_data_menucolor[2], 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        make_items(m);
        checksystemmessages();
        checkkeyboard();
        checkmouse();
        checkmenuitems();
        setuptextdisplay();
        draw_screen(m);
        drawmenuitems();
        drawmousecursor(cl_data_input_mouse.x, cl_data_input_mouse.y, 16, 1.0f, 1.0f, 1.0f, 1.0f);
        SDL_GL_SwapWindow(cl_data_audio_window);
        if (pressed(ITEM_BACK))
            break;
        read_input(m);
    }
    resetmenuitems();
}
