/* The keys that the player chooses.
 *
 * The game asks for an action, and the table gives the key or the mouse button of it. A key is an SDL scancode: the place of the key on the
 * keyboard, not its letter, so the start values keep their places on every keyboard layout. The menu shows the letter of the layout.
 *
 * Two actions can have the same key. The menu shows them in red and does not stop the player. Escape, the function keys, the digits
 * of the phone and the keypad of the helicopter do not change, and the menus and the editors always read the fixed keys.
 */
#ifdef SR_CLIENT_NATIVE
#include "input/bindings.h"

#include <stdio.h>
#include <string.h>

#include "audio/sound.h"
#include "audio/sound_create.h"
#include "client.h"
#include "input/key_events.h"
#include "input/mod_keybindings.h"
#include "input/mouse.h"
#include "input_records.h"
#include "menu/draw.h"
#include "menu/items.h"
#include "options.h"
#include "overrosa/cache_disk.h"
#include "overrosa/mod_manager.h"
#include "overrosa/session_files.h"
#include "render/draw2d.h"
#include "render/text.h"
#include "render/view.h"
#include "setup/simulation.h"
#include "system_libs.h"
#include "textures/opengl.h"

enum {
    KEY_LIMIT = KEY_CODE_LIMIT, NAME_SIZE = KEY_CODE_NAME_SIZE, ROWS = 15, PAGE_ROWS = ROWS * 2, MOUSE_MASK_BITS = 16, NO_ACTION = -1, ITEM_KEY = 1, ITEM_CHOICE = 11, CLEAR_BITS = 0x4100,
    ITEM_PAGE_UP = 2, ITEM_PAGE_DOWN = 3, TAB_COUNT = 2, FIRST_ACTION_ITEM = 4 + TAB_COUNT,
    KEY_ROWS_MAX = INPUT_MAX * 4 /* a mod with one input needs its name and at most two empty lines */
};

typedef struct Binding {
    const char *key;   /* the key of config.txt, or NULL when the voice options hold the code */
    const char *label; /* the text of the menu */
    int start;
    int code;
} Binding;

static Binding bindings[ACTION_COUNT] = {
    {"bind_forward=", "Walk Forwards", KEY_W, KEY_W},
    {"bind_back=", "Walk Backwards", KEY_S, KEY_S},
    {"bind_left=", "Strafe Left", KEY_A, KEY_A},
    {"bind_right=", "Strafe Right", KEY_D, KEY_D},
    {"bind_jump=", "Jump/Brake", KEY_SPACE, KEY_SPACE},
    {"bind_crouch=", "Crouch", KEY_CONTROL, KEY_CONTROL},
    {"bind_fire=", "Fire/Use Item", BIND_MOUSE, BIND_MOUSE},
    {"bind_look=", "Freelook (Hold)", BIND_MOUSE + 2, BIND_MOUSE + 2},
    {"bind_gear=", "Shift Gears (Hold)", BIND_MOUSE + 2, BIND_MOUSE + 2},
    {"bind_use=", "Interact", KEY_E, KEY_E},
    {"bind_reload=", "Load/Unload", KEY_R, KEY_R},
    {"bind_swap=", "Swap Hands", KEY_F, KEY_F},
    {"bind_drop=", "Drop Held Item", KEY_GRAVE, KEY_GRAVE},
    {"bind_other_hand=", "Use Left Hand (Hold)", KEY_SHIFT, KEY_SHIFT},
    {"bind_leave=", "Leave Team (Hold)", KEY_DELETE, KEY_DELETE},
    {"bind_slot1=", "Inventory Slot 1", KEY_1, KEY_1},
    {"bind_slot2=", "Inventory Slot 2", KEY_2, KEY_2},
    {"bind_slot3=", "Inventory Slot 3", KEY_3, KEY_3},
    {"bind_slot4=", "Inventory Slot 4", KEY_4, KEY_4},
    {"bind_slot5=", "Inventory Slot 5", KEY_5, KEY_5},
    {"bind_menu=", "Open Shop/Base Menu", KEY_TAB, KEY_TAB},
    {"bind_info=", "Show Map/Info", KEY_C, KEY_C},
    {"bind_statuses=", "Show Status Effects", KEY_J, KEY_J},
    {"bind_previous_page=", "Previous Page", KEY_PAGE_UP, KEY_PAGE_UP},
    {"bind_next_page=", "Next Page", KEY_PAGE_DOWN, KEY_PAGE_DOWN},
    {"bind_chat=", "Open Chat", KEY_RETURN, KEY_RETURN},
    {NULL, "Push to Talk", KEY_V, KEY_V},
    {"bind_talk=", "Normal Voice Modifier", KEY_T, KEY_T},
    {"bind_yell=", "Yell Voice Modifier", KEY_Y, KEY_Y},
    {"bind_whisper=", "Whisper Voice Modifier", KEY_U, KEY_U},
};

static int code_down(const uint8_t *keys, const InputMouse *mouse, int code)
{
    if (code >= BIND_MOUSE)
        return (mouse->buttons >> (code - BIND_MOUSE)) & 1;
    return keys[code] != 0;
}

/* The voice options have a key and a mask of mouse buttons. The menu shows the lowest button when the mask has one. */
static int voice_code(void)
{
    int bit;

    for (bit = 0; bit < MOUSE_MASK_BITS; bit++)
        if ((sr_data_option.voicemb >> bit) & 1)
            return BIND_MOUSE + bit;
    return sr_data_option.voicekey;
}

static int action_code(int action)
{
    return action == ACTION_VOICE ? voice_code() : bindings[action].code;
}

/* A new key or button for the voice replaces the two old ones. */
void binding_set(int action, int code)
{
    if (action == ACTION_VOICE) {
        sr_data_option.voicekey = code < BIND_MOUSE ? code : 0;
        sr_data_option.voicemb = code < BIND_MOUSE ? 0 : 1 << (code - BIND_MOUSE);
    } else {
        bindings[action].code = code;
    }
}

int binding_code_down(int code)
{
    return code_down(cl_data_keyboard, &cl_data_input_mouse, code);
}

int binding_held(int action)
{
    return binding_code_down(action_code(action));
}

int binding_pressed(int action)
{
    return binding_held(action) && !code_down(cl_data_prevkeyboard, &cl_data_input_mouse_previous, action_code(action));
}

/* The key that opens the chat. A letter in the text field of a menu does not open it. */
int chat_key_pressed(void)
{
    return binding_pressed(ACTION_CHAT) && (cl_data_audio_input_blocked == 0 || bindings[ACTION_CHAT].code == KEY_RETURN);
}

void bindings_reset(void)
{
    int i;

    for (i = 0; i < ACTION_COUNT; i++)
        binding_set(i, bindings[i].start);
}

/* config.txt can hold any number: a code that is not a key gives the start value. The voice options read and write their own key. */
void bindings_load_save(int save, void *file)
{
    int i;

    if (!save)
        bindings_reset();
    for (i = 0; i < ACTION_COUNT; i++) {
        if (bindings[i].key == NULL)
            continue;
        option_int(&bindings[i].code, bindings[i].key, save, file);
        if (!key_code_valid(bindings[i].code))
            bindings[i].code = bindings[i].start;
    }
}

/* The name of a key or a button. A key with a sign in ASCII shows the sign of the layout of the player. */
static void code_name(int code, char *name)
{
    const char *word = key_code_word(code);
    int sign;

    if (word != NULL) {
        strcpy(name, word);
        return;
    }
    sign = code < KEY_LIMIT ? SDL_GetKeyFromScancode(code) : 0;
    if (sign >= 'a' && sign <= 'z')
        sign -= 'a' - 'A';
    /* The slash starts a format code in a text of the game. */
    if (sign > ' ' && sign < 127 && sign != '/')
        sprintf(name, "%c", sign);
    else
        key_code_name(code, name, NAME_SIZE);
}

/* A help line has at most three names, so the last names stay valid for a while. */
const char *binding_code_name(int code)
{
    static char names[8][NAME_SIZE];
    static unsigned next;
    char *name = names[next++ & 7];

    code_name(code, name);
    return name;
}

const char *binding_name(int action)
{
    return binding_code_name(action_code(action));
}

/* The key or button that went down in this poll, 0 for none, or -1 for Escape. */
static int captured_code(void)
{
    unsigned down = cl_data_input_mouse.buttons & ~cl_data_input_mouse_previous.buttons;
    int code;

    if (input_pressed(KEY_ESCAPE))
        return -1;
    for (code = KEY_A; code < KEY_LIMIT; code++)
        if (key_code_valid(code) && input_pressed(code))
            return code;
    for (code = 0; code < BIND_MOUSE_BUTTONS; code++)
        if ((down >> code) & 1)
            return BIND_MOUSE + code;
    return 0;
}

/* The free look works on foot and in a helicopter, and the gears in a car. The two never work at the same time, so they can share a key. */
static int never_together(int a, int b)
{
    return (a == ACTION_LOOK && b == ACTION_GEAR) || (a == ACTION_GEAR && b == ACTION_LOOK);
}

/* An action of the game that has the key too, or another action of a mod. */
static int is_shared(int action, int binding)
{
    const int code = action != NO_ACTION ? action_code(action) : mod_keybinding_code(binding);
    int i;

    if (code == KEY_CODE_NONE)
        return 0;
    for (i = 0; i < ACTION_COUNT; i++)
        if (i != action && action_code(i) == code && (action == NO_ACTION || !never_together(i, action)))
            return 1;
    for (i = 0; i < mod_keybindings_count(); i++)
        if (i != binding && mod_keybinding_code(i) == code)
            return 1;
    return 0;
}

/* ---- the menu ---- */

/* A line of a menu: a key, the name of a group, or nothing. */
typedef struct KeyRow {
    const char *label; /* NULL: an empty line */
    int id;            /* what the key belongs to, or NO_ACTION for a group */
} KeyRow;

/* A tab of the menu: the keys of the game or the keys of the mods. */
typedef struct KeyTab {
    const char *title;
    const char *empty; /* the text with no line */
    int (*rows)(KeyRow *rows);
    int (*code)(int id);
    int (*shared)(int id);
    void (*set)(int id, int code);
    void (*reset)(void);
    void (*save)(void);
} KeyTab;

static int game_rows(KeyRow *rows)
{
    int i;

    for (i = 0; i < ACTION_COUNT; i++) {
        rows[i].label = bindings[i].label;
        rows[i].id = i;
    }
    return ACTION_COUNT;
}

static int game_shared(int action)
{
    return is_shared(action, NO_ACTION);
}

static void game_save(void)
{
    loadsaveoptions(1);
}

static ModEntry local_mods[MOD_MANAGER_MAX];
static int local_mod_count;

/* The name of a mod: the one of the offer of the server, or the one of the folder. A library is in no list, so it shows its id. */
static const char *mod_name(const char *id)
{
    const char *name = session_mod_name(id);
    int i;

    for (i = 0; name == NULL && i < local_mod_count; i++)
        if (mod_name_equal(local_mods[i].id, id))
            name = local_mods[i].name;
    return name != NULL ? name : id;
}

/* Each mod is a group. Its name is never the last line of a column. */
static int mod_rows(KeyRow *rows)
{
    int i, count = 0;

    for (i = 0; i < mod_keybindings_count(); i++) {
        if (i == 0 || strcmp(mod_keybinding_mod(i), mod_keybinding_mod(i - 1)) != 0) {
            const int gap = count % ROWS == 0 ? 0 : count % ROWS >= ROWS - 2 ? ROWS - count % ROWS : 1;
            int k;

            for (k = 0; k < gap; k++) {
                rows[count].label = NULL;
                rows[count++].id = NO_ACTION;
            }
            rows[count].label = mod_name(mod_keybinding_mod(i));
            rows[count++].id = NO_ACTION;
        }
        rows[count].label = mod_keybinding_title(i);
        rows[count++].id = i;
    }
    return count;
}

static int mod_shared(int binding)
{
    return is_shared(NO_ACTION, binding);
}

static float row_x(int place)
{
    return place < ROWS ? 64.0f : 544.0f;
}

static float row_y(int place)
{
    return (float)(96 + place % ROWS * 32);
}

static const KeyTab tabs[TAB_COUNT] = {
    {"Game", "", game_rows, action_code, game_shared, binding_set, bindings_reset, game_save},
    {"Mods", "No mod keybindings", mod_rows, mod_keybinding_code, mod_shared, mod_keybinding_set, mod_keybindings_reset, mod_keybindings_save},
};

/* Item 0 is Back, item 1 is Reset to Defaults, then come the two page keys and the tabs, and each key of the page has one item with its name. */
static void menu_items(int *open_tab, const KeyRow *rows, int count, int page, int waiting)
{
    const KeyTab *tab = &tabs[*open_tab];
    char text[NAME_SIZE + 8];
    int i;

    cl_data_menu_item_count = 0;
    createmenubutton("Back", 4.0f, 4.0f, 160.0f, 20.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
    setmenuitem(ITEM_KEY, KEY_ESCAPE);
    createmenubutton("Reset to Defaults", 640.0f, 4.0f, 160.0f, 20.0f, 16.0f, 2, 1.0f, 1.0f, 1.0f, 1.0f);
    if (page > 0)
        createmenubutton("Page Up", 512.0f, 584.0f, 160.0f, 24.0f, 12.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f);
    else
        createmenuitemempty();
    if ((page + 1) * PAGE_ROWS < count)
        createmenubutton("Page Down", 512.0f, 608.0f, 160.0f, 24.0f, 12.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f);
    else
        createmenuitemempty();
    for (i = 0; i < TAB_COUNT; i++) {
        createmenubutton(tabs[i].title, 348.0f + (float)i * 168.0f, 62.0f, 160.0f, 22.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f);
        setmenuitem(ITEM_CHOICE, open_tab, i);
    }
    for (i = page * PAGE_ROWS; i < count && i < (page + 1) * PAGE_ROWS; i++) {
        const int id = rows[i].id, place = i - page * PAGE_ROWS;
        float other;

        if (id == NO_ACTION) {
            createmenuitemempty();
            continue;
        }
        other = id != waiting && tab->shared(id) ? 0.25f : 1.0f;
        sprintf(text, id == waiting ? "> %s <" : "%s", tab->code(id) != KEY_CODE_NONE ? binding_code_name(tab->code(id)) : TEXT_NOT_BOUND);
        createmenubutton(text, (float)(row_x(place) + 232.0), row_y(place), 160.0f, 24.0f, 16.0f, 0, 1.0f, other, other, 1.0f);
    }
}

/* A label can have a slash, so it is never the format of the text. */
static void menu_texts(const KeyTab *tab, const KeyRow *rows, int count, int page)
{
    int i;

    drawtext("Keybindings", 512.0f, 32.0f, 24.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f);
    if (count == 0)
        drawtext(tab->empty, 512.0f, 320.0f, 16.0f, 1, 1.0f, 1.0f, 1.0f, 1.0f);
    if (count > PAGE_ROWS)
        drawtext("Page /i///i", 688.0f, 600.0f, 16.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f, page + 1, (count + PAGE_ROWS - 1) / PAGE_ROWS);
    for (i = page * PAGE_ROWS; i < count && i < (page + 1) * PAGE_ROWS; i++) {
        const int place = i - page * PAGE_ROWS;
        const float color = rows[i].id == NO_ACTION ? 0.65f : 1.0f;

        if (rows[i].label != NULL)
            drawtext("/s", rows[i].id == NO_ACTION ? row_x(place) - 16.0f : row_x(place), (float)(row_y(place) + 4.0), 16.0f, 0, color, color, color, 1.0f, rows[i].label);
    }
}

/* While an action waits for its key the items do not read the input. After it, the items wait until the button is up, so the click that became
 * a binding does not press an item too. */
void bindingsmenu(void)
{
    static KeyRow rows[KEY_ROWS_MAX];
    int waiting = NO_ACTION, settle = 0, page = 0, open_tab = 0, i;

    mod_manager_init(cache_disk_fs());
    local_mod_count = mod_manager_scan(local_mods, MOD_MANAGER_MAX);
    resetmenuitems();
    while (!cl_data_menu_items[0].pressed && !cl_data_audio_menu_back) {
        /* A game that runs can end its session while the menu is open. */
        const KeyTab *tab = &tabs[open_tab];
        const int count = tab->rows(rows);

        if (page > 0 && page * PAGE_ROWS >= count)
            page = 0;
        menu_items(&open_tab, rows, count, page, waiting);
        checksystemmessages();
        checkkeyboard();
        checkmouse();
        if (waiting != NO_ACTION) {
            int code = captured_code();

            if (code > 0)
                tab->set(waiting, code);
            if (code != 0) {
                waiting = NO_ACTION;
                settle = 1;
            }
        } else if (settle) {
            settle = cl_data_input_mouse.buttons != 0;
        } else {
            int turn;

            checkmenuitems();
            if (cl_data_menu_items[1].pressed)
                tab->reset();
            turn = (cl_data_menu_items[ITEM_PAGE_DOWN].pressed != 0) - (cl_data_menu_items[ITEM_PAGE_UP].pressed != 0);
            for (i = 0; i < PAGE_ROWS && page * PAGE_ROWS + i < count; i++)
                if (rows[page * PAGE_ROWS + i].id != NO_ACTION && cl_data_menu_items[FIRST_ACTION_ITEM + i].pressed)
                    waiting = rows[page * PAGE_ROWS + i].id;
            page += turn;
            /* The item of a tab changes open_tab. */
            if (tab != &tabs[open_tab])
                page = 0;
            for (i = 1; i < FIRST_ACTION_ITEM + PAGE_ROWS; i++)
                cl_data_menu_items[i].pressed = 0;
        }
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(CLEAR_BITS);
        setuptextdisplay();
        drawmenuitems();
        menu_texts(tab, rows, count, page);
        drawmousecursor(cl_data_input_mouse.x, cl_data_input_mouse.y, 16, 1.0f, 1.0f, 1.0f, 1.0f);
        SDL_GL_SwapWindow(cl_data_audio_window);
        if (sr_data_game.running != 0)
            checksimulation(0);
        if (waiting != NO_ACTION && tab->rows(rows) != count)
            waiting = NO_ACTION;
    }
    resetmenuitems();
    /* A crash does not lose the keys. */
    for (i = 0; i < TAB_COUNT; i++)
        tabs[i].save();
}
#endif
