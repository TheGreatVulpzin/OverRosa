/* The keys of the mods on the client. See mod_keybindings.h. */
#include "input/mod_keybindings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_core.h"
#include "client.h"
#include "input/bindings.h"
#include "input_mods.h"
#include "input_records.h"
#include "menu/player_menu.h"
#include "mod_files.h"
#include "mod_options.h"
#include "overrosa/cache_disk.h"
#include "sr_runtime.h"

#define CHOICES_FILE "overrosa/keybindings.ini"
#define ACTION_RING 64
#define ACTION_ROOM 16 /* the places of the ring that stay free for the menus and the chat */

typedef struct ModBinding {
    int number; /* of the input */
    int code;
    int is_down; /* what the server knows */
} ModBinding;

typedef struct Choice {
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    int code;
} Choice;

static InputCatalog catalog;
static ModBinding *bindings;
static int binding_count;
static Choice *choices;
static int choice_count, choice_room, has_choices, has_changed;

/* ---- the choices of the player ---- */

static Choice *find_choice(const char *mod, const char *name)
{
    int i;

    for (i = 0; i < choice_count; i++)
        if (mod_name_equal(choices[i].mod, mod) && mod_name_equal(choices[i].name, name))
            return &choices[i];
    return NULL;
}

static void choose(const char *mod, const char *name, int code)
{
    Choice *choice = find_choice(mod, name);

    if (choice == NULL) {
        if (choice_count == choice_room) {
            const int room = choice_room == 0 ? 32 : choice_room * 2;
            Choice *grown = realloc(choices, (size_t)room * sizeof *grown);

            if (grown == NULL)
                return;
            choices = grown;
            choice_room = room;
        }
        choice = &choices[choice_count++];
        snprintf(choice->mod, sizeof choice->mod, "%s", mod);
        snprintf(choice->name, sizeof choice->name, "%s", name);
    }
    choice->code = code;
}

/* A line that is wrong, or a name of a key that this version does not know, leaves the start key. */
static void read_choices(void)
{
    const CacheFs *fs = cache_disk_fs();
    ModOptionFile file;
    size_t size = 0;
    unsigned char *text;
    int i;

    has_choices = 1;
    text = fs->read(fs->context, CHOICES_FILE, MOD_OPTIONS_FILE_MAX_BYTES, &size);
    if (text == NULL)
        return;
    if (mod_options_read((const char *)text, size, &file)) {
        for (i = 0; i < file.count; i++) {
            const int code = key_code_read(file.values[i].value);

            if ((code != KEY_CODE_NONE || file.values[i].value[0] == 0) && strlen(file.values[i].mod) < MOD_NAME_SIZE && strlen(file.values[i].option) < MOD_NAME_SIZE)
                choose(file.values[i].mod, file.values[i].option, code);
        }
        mod_options_free(&file);
    }
    free(text);
}

void mod_keybindings_save(void)
{
    static const char head[] = "; The keys of the mods that the player chose in Keybindings.\n";
    const CacheFs *fs = cache_disk_fs();
    const size_t room = sizeof head + (size_t)choice_count * (MOD_NAME_SIZE * 2 + KEY_CODE_NAME_SIZE + 8);
    char *text, key[KEY_CODE_NAME_SIZE];
    size_t used;
    int i, k;

    if (!has_changed || (text = malloc(room)) == NULL)
        return;
    used = (size_t)snprintf(text, room, "%s", head);
    for (i = 0; i < choice_count; i++) {
        /* The first choice of a mod writes the whole section. */
        if (find_choice(choices[i].mod, choices[i].name) != &choices[i])
            continue;
        for (k = 0; k < i && !mod_name_equal(choices[k].mod, choices[i].mod); k++)
            ;
        if (k < i)
            continue;
        used += (size_t)snprintf(text + used, room - used, "\n[%s]\n", choices[i].mod);
        for (k = i; k < choice_count; k++)
            if (mod_name_equal(choices[k].mod, choices[i].mod)) {
                key_code_name(choices[k].code, key, sizeof key);
                used += (size_t)snprintf(text + used, room - used, "%s=%s\n", choices[k].name, key);
            }
    }
    if (fs->write_atomic(fs->context, CHOICES_FILE, text, used))
        has_changed = 0;
    free(text);
}

/* ---- the inputs ---- */

static const InputEntry *entry_of(int place)
{
    return input_catalog_entry(&catalog, bindings[place].number);
}

static void use_choices(void)
{
    int i;

    for (i = 0; i < binding_count; i++) {
        const InputEntry *entry = entry_of(i);
        const Choice *choice = find_choice(entry->mod, entry->record.name);

        bindings[i].code = choice != NULL ? choice->code : entry->record.key;
    }
}

void mod_keybindings_reload(void)
{
    size_t length;
    const char *text = mod_files_records(&length);
    int i;

    if (!has_choices)
        read_choices();
    input_catalog_build(&catalog, text, length);
    free(bindings);
    bindings = calloc((size_t)catalog.count + 1, sizeof *bindings);
    binding_count = 0;
    for (i = 0; bindings != NULL && i < catalog.count; i++)
        if (input_catalog_entry(&catalog, i) != NULL)
            bindings[binding_count++].number = i;
    use_choices();
}

int mod_keybindings_count(void)
{
    return binding_count;
}

const char *mod_keybinding_mod(int place)
{
    return entry_of(place)->mod;
}

const char *mod_keybinding_title(int place)
{
    return entry_of(place)->record.title;
}

int mod_keybinding_code(int place)
{
    return bindings[place].code;
}

void mod_keybinding_set(int place, int code)
{
    choose(entry_of(place)->mod, entry_of(place)->record.name, code);
    has_changed = 1;
    use_choices();
}

void mod_keybindings_reset(void)
{
    int i;

    for (i = 0; i < binding_count; i++) {
        Choice *choice = find_choice(entry_of(i)->mod, entry_of(i)->record.name);

        if (choice != NULL) {
            *choice = choices[--choice_count];
            has_changed = 1;
        }
    }
    use_choices();
}

void mod_keybindings_tick(int player, int is_blocked)
{
    const Player *p = &sr_players[player];
    int i;

    /* Another server that offers no mods does not know the inputs of the local mods. */
    if (!sr_server && !asset_core_session_active())
        return;
    for (i = 0; i < binding_count; i++) {
        ModBinding *b = &bindings[i];
        const int is_down = !is_blocked && b->code != KEY_CODE_NONE && binding_code_down(b->code);

        if (is_down == b->is_down)
            continue;
        /* A full queue waits for the server. The key goes out in a later tick. */
        if (((p->num_actions - p->action_tail) & (ACTION_RING - 1)) >= ACTION_RING - ACTION_ROOM)
            return;
        b->is_down = is_down;
        player_addaction_menu(player, MENU_INPUT, INPUT_VALUE(b->number, is_down));
    }
}

/* ---- the texts ---- */

static const char *key_name(void *user, const char *ref)
{
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    int i;

    if (mod_ref_split(ref, user, mod, name, sizeof mod))
        for (i = 0; i < binding_count; i++)
            if (mod_name_equal(entry_of(i)->mod, mod) && mod_name_equal(entry_of(i)->record.name, name))
                return bindings[i].code != KEY_CODE_NONE ? binding_code_name(bindings[i].code) : TEXT_NOT_BOUND;
    return TEXT_NOT_BOUND;
}

void mod_keybindings_text(char *out, size_t size, const char *text, const char *mod)
{
    input_marks_fill(out, size, text, key_name, (void *)mod);
}
