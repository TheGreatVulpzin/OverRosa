/* The head up display of the viewed player: the map, the phone help, the stance and the voice
 * labels, the items in the hands and in the other slots, the meters of a vehicle and the aim marks. */
#include "render/hud.h"

#include <stdio.h>

#include "input/mod_keybindings.h"
#include "client.h"
#include "input/bindings.h"
#include "render/container_list.h"
#include "render/draw2d.h"
#include "render/indicators.h"
#include "render/map.h"
#include "render/pages.h"
#include "render/scope.h"
#include "render/text.h"
#include "sr_runtime.h"
#include "logic.h"
#include "textures/opengl.h"
#include "vectors.h"
#include "gun_rules.h"
#include "item_containers.h"
#include "item_parts.h"
#include "prop_mods.h"
#include "props.h"
#include "render/world_view.h"

#define GL_LINES 0x0001

#define g_game_state sr_data_game.state
#define g_keyboard cl_data_keyboard
#define g_voice_mode cl_data_audio_voice_mode
#define g_map_shown sr_data_game.map_shown
#define g_spectated_human sr_data_game.spectator_human
#define g_cursor cl_data_input_cursor
#define g_view_zoom cl_data_audio_camera.projection

enum {
    NO_PLAYER = -1,
    NO_HUMAN = -1,
    NO_VEHICLE = -1,
    STATE_ROUND_END = 3,
    PHONE_IDLE = 0,
    PHONE_DIAL = 1,
    PHONE_RING = 2,
    PHONE_TALK = 3,
    INPUT_MODE_CAR = 2,
    INPUT_MODE_HELI = 3,
    SEAT_DRIVER = 0,
    MOVE_RUN = 0,
    MOVE_WALK = 1,
    MOVE_AIM = 2,
    VOICE_WHISPER = 0,
    VOICE_YELL = 2,
    BUTTON_NO_AIM_MARK = 0x10,
    KEY_LEFT_SHIFT = 0xe1,
    HAND_SLOTS = 2,
    FIRST_PACK_SLOT = 2,
    END_PACK_SLOT = 7,
    LABEL_FLAGS = 8,
    HELP_FLAGS = 1,
    HAND_FLAGS = 0x29,
    /* The name of an item type can come from a mod, so it is never read as a format. */
    PLAIN_FLAG = 0x40,
    PACK_NUMBER_FLAGS = 0x20,
    PACK_NAME_FLAGS = 0x28
};
#define TEXTURE_2D 0x0de1
#define PROP_ROW 376.0f
#define PHONE_ROWS 5
#define GAMETYPE_WORLD 4

/* The line of help for a phone: the text, centered at x 512 and y row. */
static void phone_help(const char *text, float row)
{
    drawtext("/s", 512.0f, row, 16.0f, HELP_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f, text);
}

/* The line for the prop that the human looks at. The text of a mod is never read as a format. */
static void draw_prop(const Human *human)
{
    const int object = prop_looked_at(human);
    const PropRecord *r = object != -1 ? prop_mods_record(sr_objects[object].type) : NULL;
    const char *mod;
    char prompt[PROP_PROMPT_SIZE * 2], text[PROP_PROMPT_SIZE * 2];

    if (r == NULL)
        return;
    prop_prompt_text(prompt, sizeof prompt, r, prop_is_open(object), prop_is_locked(object), binding_name(ACTION_USE));
    mod = prop_catalog_entry(prop_mods_catalog(), sr_objects[object].type)->mod;
    mod_keybindings_text(text, sizeof text, prompt, mod);
    if (text[0] != 0)
        drawtext(text, 512.0f, PROP_ROW, 16.0f, HELP_FLAGS | PLAIN_FLAG, 1.0f, 1.0f, 1.0f, 1.0f);
}

/* The numbers of the teams. The list keeps the order of the teams while it fits on one page. A longer list starts with the team of the player. */
static void draw_phone_numbers(int own)
{
    int list[TEAM_NUMBERS], count = 0, team, i, first;
    const int teams = sr_data_game.gametype == GAMETYPE_WORLD ? team_end() : TEAM_COMPANIES;
    char text[24];

    for (team = 0; team < teams; ++team)
        if (team_in_play(team))
            list[count++] = team;
    for (i = 0; count > PHONE_ROWS && i < count; ++i)
        if (list[i] == own) {
            for (; i > 0; --i)
                list[i] = list[i - 1];
            list[0] = own;
            break;
        }
    first = pages_show(PAGES_PHONES, pages_for(count, PHONE_ROWS)) * PHONE_ROWS;
    for (i = first; i < count && i < first + PHONE_ROWS; ++i)
        drawtext("/i - /s", 512.0f, (float)(416 + (i - first) * 16), 16.0f, HELP_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f, team_phone(list[i]), team_short_title(list[i]));
    if (pages_text(PAGES_PHONES, text, sizeof text))
        phone_help(text, 496.0f);
}

/* The help for the phone in the right hand. */
static void draw_phone(const Item *phone, int own_team)
{
    float row = 320.0f;

    if (phone->call_state == PHONE_IDLE)
        phone_help("Left-click to dial", 400.0f);
    /* Only an idle phone of a mod has a number here. It is the one of the phone. */
    if (phone->call_state == PHONE_DIAL) {
        phone_help("Use Numpad or number keys", 400.0f);
        draw_phone_numbers(own_team);
        row = 496.0f;
    }
    if (phone->call_state == PHONE_RING) {
        if (phone->info < 1)
            phone_help("Left-click to hang up", 400.0f);
        else
            phone_help("Left-click to answer", 400.0f);
    }
    if (phone->call_state == PHONE_TALK)
        drawtext("In Use", 640.0f, row, 24.0f, HELP_FLAGS, 0.0f, 1.0f, 0.0f, 1.0f);
    if (phone->call_state != PHONE_TALK && 0 < phone->info)
        drawtext("Number:/i", 640.0f, (float)(row + 24.0), 24.0f, HELP_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f, phone->info);
}

/* The stance, the health and the voice labels at the bottom left. */
static void draw_labels(int player, const Human *human)
{
    const Player *entry = &sr_data_player[player];

    if (entry->crouch_toggle != 0)
        drawtext("Crouch", 4.0f, 612.0f, 24.0f, LABEL_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f);
    if (human->bleeding == 0)
        drawtext("/i", 4.0f, 636.0f, 24.0f, LABEL_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f, entry->hud_health);
    else
        drawtext("/i", 4.0f, 636.0f, 24.0f, LABEL_FLAGS, 0.75f, 0.0f, 0.0f, 1.0f, entry->hud_health);
    if (entry->move_mode == MOVE_RUN)
        drawtext("Run", 64.0f, 636.0f, 24.0f, LABEL_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f);
    else if (entry->move_mode == MOVE_WALK)
        drawtext("Walk", 64.0f, 636.0f, 24.0f, LABEL_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f);
    else if (entry->move_mode == MOVE_AIM)
        drawtext("Aim", 64.0f, 636.0f, 24.0f, LABEL_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f);
    if (g_voice_mode == VOICE_WHISPER)
        drawtext("Whisper", 4.0f, 612.0f, 24.0f, LABEL_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f);
    if (g_voice_mode == VOICE_YELL)
        drawtext("Yell", 4.0f, 612.0f, 24.0f, LABEL_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f);
    if (entry->menu != 0)
        drawtext("Press /s for Menu", 4.0f, 24.0f, 24.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f, binding_name(ACTION_MENU));
}

/* The items of the two hands. The hand that the keyboard selects is white and larger. */
static void draw_hands(const Player *player)
{
    int hand;
    int index;

    for (hand = 0; hand < HAND_SLOTS; ++hand) {
        for (index = 0; index < player->hud_inventory[hand].count; ++index) {
            float size = 16.0f;
            float red = 0.5f;
            float green = 0.5f;
            float blue = 0.5f;
            unsigned code = (unsigned)player->hud_inventory[hand].items[index];
            const ItemType *type = &sr_itemtypes[code & 0xff];
            const GunRules *rules = gun_rules((int)(code & 0xff));
            int magazine = (int)code >> 8;
            const int rounds = type->is_gun ? magazine - 1 : magazine;
            float x;

            if (hand == 0 && !action_held(ACTION_OTHER_HAND)) {
                red = green = blue = 1.0f;
                size = 18.0f;
            } else if (hand == 1 && action_held(ACTION_OTHER_HAND)) {
                red = green = blue = 1.0f;
                size = 18.0f;
            }
            x = (float)(576.0 - (float)hand * 128.0);
            drawtext(type->name, (float)(x + 8.0), 588.0f, size, HAND_FLAGS | PLAIN_FLAG, red, green, blue, 1.0f);
            if (type->is_gun && !rules->show_ammo) {
                const char *text = magazine == GUN_HUD_LOADED ? rules->loaded_text : rules->empty_text;

                if (0 < magazine && text[0] != 0)
                    drawtext(text, (float)(x + 8.0), (float)(size * 0.5 + 588.0), (float)(size * 0.75), HAND_FLAGS | PLAIN_FLAG, red, green,
                             blue, 1.0f);
            } else if (!type->is_gun && item_is_container((int)(code & 0xff))) {
                char text[24];

                /* An empty container shows nothing. */
                if (magazine == 0)
                    continue;
                if (magazine == CONTAINER_HUD_LOCKED)
                    snprintf(text, sizeof text, "+locked");
                else
                    snprintf(text, sizeof text, "+%d/%d", magazine, item_container_slots((int)(code & 0xff)));
                drawtext(text, (float)(x + 8.0), (float)(size * 0.5 + 588.0), (float)(size * 0.75), HAND_FLAGS | PLAIN_FLAG, red, green, blue, 1.0f);
            } else if (type->is_gun ? magazine == GUN_HUD_NOTHING : type->ammo < 1) {
                continue;
            } else if (rounds < 1) {
                drawtext("/i", (float)(x + 8.0), (float)(size * 0.5 + 588.0), (float)(size * 0.75), HAND_FLAGS, red,
                         0.0f, 0.0f, 1.0f, rounds);
            } else {
                drawtext("/i", (float)(x + 8.0), (float)(size * 0.5 + 588.0), (float)(size * 0.75), HAND_FLAGS, red,
                         green, blue, 1.0f, rounds);
            }
        }
    }
}

/* The names of the items in the five slots of the pack, one column for each slot. */
static void draw_pack(const Player *player)
{
    float x = 212.0f;
    int slot;
    int index;

    for (slot = FIRST_PACK_SLOT; slot < END_PACK_SLOT; ++slot) {
        float row = 612.0f;

        drawtext("/i", x, 596.0f, 12.0f, PACK_NUMBER_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f, slot - 1);
        for (index = 0; index < player->hud_inventory[slot].count; ++index) {
            drawtext(sr_itemtypes[player->hud_inventory[slot].items[index] & 0xff].name, (float)(x + 8.0), row,
                     16.0f, PACK_NAME_FLAGS | PLAIN_FLAG, 1.0f, 1.0f, 1.0f, 1.0f);
            row = (float)(row + 16.0);
        }
        x = (float)(x + 128.0);
    }
}

/* A bar of the gear of a helicopter or the stick of a car: a dark frame and a white mark. */
static void draw_frame(float x, float y, float width, float height)
{
    drawbitmap(-1, x, y, width, height, 5, 0.0f, 0.0f, 0.0f, 0.5f);
}

static void draw_mark(float x, float y)
{
    drawbitmap(-1, x, y, 16.0f, 16.0f, 5, 1.0f, 1.0f, 1.0f, 0.5f);
}

/* The meters of the vehicle that the human drives: the stick for the input mode 3, and the
 * speed, the engine and the stick for the input mode 2. */
static void draw_vehicle(const Player *player, const Human *human)
{
    int vehicle = human->vehicle_id;

    if (vehicle != NO_VEHICLE && human->vehicle_seat == SEAT_DRIVER && player->input_mode == INPUT_MODE_HELI) {
        draw_frame(818.0f, 512.0f, 16.0f, 80.0f);
        draw_mark(818.0f, (float)(512.0 - (player->input_axes[3] * 16.0 + player->input_axes[3] * 16.0)));
    }
    if (vehicle != NO_VEHICLE && human->vehicle_seat == SEAT_DRIVER && player->input_mode == INPUT_MODE_CAR) {
        double speed = vectorlength(&sr_data_object[vehicle].vel);
        float turn;

        turn = (float)((speed * 60.0 * 60.0 * 60.0 * 0.6213712096214294) / 1000.0);
        turn = (float)(turn / 180.0);
        turn = (float)(turn * 6.28318530718);
        drawcircleindicator(548.0f, 544.0f, 36.0f, (float)(turn - 2.3561944901925003));
        turn = (float)((float)sr_data_object[vehicle].rpm_net / 5000.0);
        turn = (float)(turn * 3.14159265359);
        drawcircleindicator(480.0f, 544.0f, 32.0f, (float)(turn - 2.3561944901925003));
        draw_frame(818.0f, 512.0f, 16.0f, 80.0f);
        draw_frame(850.0f, 512.0f, 16.0f, 80.0f);
        draw_frame(850.0f, 512.0f, 80.0f, 16.0f);
        draw_frame(882.0f, 528.0f, 16.0f, 48.0f);
        draw_mark((float)(player->input_axes[0] * 16.0 + player->input_axes[0] * 16.0 + 818.0),
                  (float)(player->input_axes[2] * 16.0 + player->input_axes[2] * 16.0 + 512.0));
    }
}

/* The four short marks around the middle of the screen, while a gun is in the right hand and
 * the aim mark is not off. */
static void draw_aim_marks(const Player *player)
{
    float gap;

    if ((player->input_buttons & BUTTON_NO_AIM_MARK) != 0 || player->hud_inventory[0].count <= 0 ||
        sr_itemtypes[player->hud_inventory[0].items[0] & 0xff].is_gun == 0)
        return;
    glDisable(TEXTURE_2D);
    glBegin(GL_LINES);
    glColor4f(1.0f, 1.0f, 1.0f, 0.5f);
    gap = (float)(8.0 / g_view_zoom);
    glVertex2f(512.0f, (float)(320.0 - (gap + gap)));
    glVertex2f(512.0f, (float)(320.0 - gap));
    glVertex2f(512.0f, (float)(gap + 320.0));
    glVertex2f(512.0f, (float)(gap + gap + 320.0));
    glVertex2f((float)(512.0 - (gap + gap)), 320.0f);
    glVertex2f((float)(512.0 - gap), 320.0f);
    glVertex2f((float)(gap + 512.0), 320.0f);
    glVertex2f((float)(gap + gap + 512.0), 320.0f);
    glEnd();
    glEnable(TEXTURE_2D);
}

/* Draw the display of a player. A player with no human sees only the map. */
void __cdecl drawhud(int player)
{
    int index, scope;
    const Human *human;
    const Item *phone;

    if (player == NO_PLAYER)
        return;
    index = sr_data_player[player].human_id;
    if (g_game_state == STATE_ROUND_END)
        return;
    scope = scope_texture(player);
    if (scope != -1)
        scope_draw(scope);
    if (index == NO_HUMAN) {
        if (g_map_shown != 0 && g_cursor == 0)
            drawmap(g_spectated_human);
        return;
    }
    if (g_map_shown != 0 && g_cursor == 0)
        drawmap(index);
    human = &sr_data_human[index];
    phone = &sr_data_item[human->inventory[0].items[0]];
    if (0 < human->inventory[0].count && item_is_phone(phone->type))
        draw_phone(phone, sr_data_player[player].team);
    draw_labels(player, human);
    draw_hands(&sr_data_player[player]);
    if (sr_data_player[player].human_id == index)
        container_list_draw(player);
    draw_pack(&sr_data_player[player]);
    draw_vehicle(&sr_data_player[player], human);
    draw_prop(human);
    if (scope == -1)
        draw_aim_marks(&sr_data_player[player]);
}
