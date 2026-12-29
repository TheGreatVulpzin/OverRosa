/* The help lines at the left of the screen: they tell which key does something useful with
 * what the viewed human holds. */
#include "render/help.h"

#include "client.h"
#include "input/bindings.h"
#include "render/text.h"
#include "gun_rules.h"
#include "item_containers.h"
#include "item_parts.h"
#include "props.h"
#include "render/container_list.h"
#include "render/pages.h"
#include "render/status_view.h"
#include "options.h"
#include "sr_runtime.h"
#include "system_libs.h"
#include "render/world_view.h"

#define g_view_player cl_data_audio_camera.player

enum {
    HELP_X = 16,
    HELP_FIRST_Y = 64,
    HELP_STATUS_Y = 88,
    HELP_SECOND_Y = 112,
    HELP_LINE = 24,
    HELP_SIZE = 24,
    HELP_FLAGS = 0x20,
    ITEM_BRIEFCASE = 13,
    ITEM_OPEN_BRIEFCASE = 14,
    NO_HUMAN = -1,
    HUD_STATE_SHIFT = 8,
    HUD_STATE_LOADED = 3,
    HUD_STATE_NONE = 0
};

#define HELP_HINT "Press F1 to toggle help"

/* Write one help line at a row. The names of the keys go after the row. */
#define help_line(text, y, ...) \
    drawtext(text, (float)HELP_X, y, (float)HELP_SIZE, HELP_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f, ##__VA_ARGS__)

#ifdef SR_CLIENT_NATIVE
#define HINT_MS 60000u
#define FRAME_MS_MAX 250u /* a longer gap is a load or a menu, and not play */

int cl_help_hint_shown = 1;

void help_hint_end(void)
{
    if (cl_help_hint_shown == 1)
        return;
    cl_help_hint_shown = 1;
    loadsaveoptions(1);
}

void help_hint_draw(void)
{
    static uint32_t last_ms, seen_ms;
    const uint32_t now = SDL_GetTicks(), gap = now - last_ms;

    last_ms = now;
    if (cl_help_hint_shown == 1 || g_view_player == NO_HUMAN)
        return;
    help_line(HELP_HINT, (float)HELP_FIRST_Y);
    seen_ms += gap < FRAME_MS_MAX ? gap : FRAME_MS_MAX;
    if (seen_ms >= HINT_MS)
        help_hint_end();
}
#endif

/* Tell if the item is a gun. */
static int item_is_gun(int item)
{
    return sr_itemtypes[sr_items[item].type].is_gun != 0;
}

/* The lines for a gun in the right hand: what to do with the magazine in the left hand. The
 * result is the next row. */
static float gun_lines(const Human *body, const Player *player, float y)
{
    int right_item = body->inventory[0].items[0];
    int left_item = body->inventory[1].items[0];
    int right_state = gun_hud_plain(sr_items[right_item].type, player->hud_inventory[0].items[0] >> HUD_STATE_SHIFT);
    int left_state = player->hud_inventory[1].items[0] >> HUD_STATE_SHIFT;

    /* The lines are about a magazine. */
    if (gun_rules(sr_items[right_item].type)->ammo_source != GUN_AMMO_MAGAZINE)
        return y;
    if (body->inventory[1].count < 1) {
        if (right_state == HUD_STATE_LOADED) {
            help_line("Press /s+/s to unload magazine", y, binding_name(ACTION_OTHER_HAND), binding_name(ACTION_RELOAD));
            y = (float)(y + HELP_LINE);
        }
        if (right_state == HUD_STATE_NONE) {
            help_line("Press /s+/s-/s to put a magazine in your left hand", y, binding_name(ACTION_OTHER_HAND), binding_name(ACTION_SLOT_2), binding_name(ACTION_SLOT_5));
            y = (float)(y + HELP_LINE);
        }
    } else if (gun_takes(sr_items[right_item].type, sr_items[left_item].type)) {
        if (right_state < 1) {
            if (left_state < 1)
                help_line("Press /s+/s to drop empty magazine", y, binding_name(ACTION_OTHER_HAND), binding_name(ACTION_DROP));
            else
                help_line("Press /s+/s to load magazine", y, binding_name(ACTION_OTHER_HAND), binding_name(ACTION_RELOAD));
            y = (float)(y + HELP_LINE);
        } else {
            if (left_state < 1)
                help_line("Press /s+/s to drop magazine", y, binding_name(ACTION_OTHER_HAND), binding_name(ACTION_DROP));
            else {
                help_line("The gun already has a magazine loaded", y);
                y = (float)(y + HELP_LINE);
                help_line("Press /s+/s-/s to put away this magazine", y, binding_name(ACTION_OTHER_HAND), binding_name(ACTION_SLOT_2), binding_name(ACTION_SLOT_5));
            }
            y = (float)(y + HELP_LINE);
        }
    }
    return y;
}

/* The number over the type of the item in a hand: the pieces of a stack, or the slots of a container. */
static int hand_state(int player, int hand)
{
    return (int)((unsigned)sr_players[player].hud_inventory[hand].items[0] >> HUD_STATE_SHIFT);
}

/* The lines for money in the right hand, when a piece can move. */
static void money_lines(int player, const Human *body, float y)
{
    const int type = sr_items[body->inventory[0].items[0]].type, most = item_money_most(type);
    const int left = body->inventory[1].count > 0, same = left && sr_items[body->inventory[1].items[0]].type == type;

    if (same ? hand_state(player, 1) < most : !left && hand_state(player, 0) > 1) {
        help_line("Press /s to move one to left hand", y, binding_name(ACTION_RELOAD));
        y = (float)(y + HELP_LINE);
    }
    if (same && hand_state(player, 0) < most)
        help_line("Press /s+/s to move all to right hand", y, binding_name(ACTION_OTHER_HAND), binding_name(ACTION_RELOAD));
}

/* The line for a key in one hand and the container that it opens in the other one. The result is the next row. */
static float key_line(int player, const Human *body, float y)
{
    int hand;

    if (body->inventory[0].count < 1 || body->inventory[1].count < 1)
        return y;
    for (hand = 0; hand < 2; hand++) {
        const int locked = hand_state(player, hand ^ 1) == CONTAINER_HUD_LOCKED;

        if (!item_key_fits(sr_items[body->inventory[hand].items[0]].type, sr_items[body->inventory[hand ^ 1].items[0]].type))
            continue;
        if (hand == 0)
            help_line(locked ? "/s to unlock container" : "/s to lock container", y, binding_name(ACTION_FIRE));
        else
            help_line(locked ? "/s+/s to unlock container" : "/s+/s to lock container", y, binding_name(ACTION_OTHER_HAND), binding_name(ACTION_FIRE));
        return (float)(y + HELP_LINE);
    }
    return y;
}

/* The lines for the open chest that the human looks at. The result is the next row. */
static float chest_lines(int player, const Human *body, float y)
{
    const int object = prop_looked_at(body);

    if (object == -1 || !prop_storage_is_reachable(object))
        return y;
    if (body->inventory[0].count > 0) {
        help_line("Press /s to load item into container", y, binding_name(ACTION_RELOAD));
        return (float)(y + HELP_LINE);
    }
    if (container_list_shown(player) == -1)
        return y;
    help_line("Use mouse wheel to select item", y);
    help_line("Press /s to unload selected item from container", (float)(y + HELP_LINE), binding_name(ACTION_RELOAD));
    return (float)(y + 2.0 * HELP_LINE);
}

/* The lines for a container of a mod in the right hand. A locked one has none. */
static void container_lines(int player, const Human *body, float y)
{
    const int item = body->inventory[0].items[0];

    if (hand_state(player, 0) == CONTAINER_HUD_LOCKED)
        return;
    if (item_container_has_lid(sr_items[item].type)) {
        if (!item_container_is_open(&sr_items[item])) {
            help_line("/s to open container", y, binding_name(ACTION_FIRE));
            return;
        }
        help_line("/s to close container", y, binding_name(ACTION_FIRE));
        y = (float)(y + HELP_LINE);
    }
    if (body->inventory[1].count > 0)
        help_line("Press /s+/s to load item into container", y, binding_name(ACTION_OTHER_HAND), binding_name(ACTION_RELOAD));
    else if (container_list_shown(player) != -1) {
        help_line("Use mouse wheel to select item", y);
        help_line("Press /s to unload selected item from container", (float)(y + HELP_LINE), binding_name(ACTION_RELOAD));
    }
}

/* Draw the help lines for the viewed player. The first line always shows. The other lines
 * depend on the hands of the viewed human: a gun in the right hand and a magazine in the left
 * hand, a briefcase, or a container of a mod. */
void __cdecl drawhelp(void)
{
    int player = g_view_player;
    const Human *body;
    int human;
    float y;

    if (player == NO_HUMAN)
        return;
    human = sr_players[player].human_id;
    help_line(HELP_HINT, (float)HELP_FIRST_Y);
    if (status_view_count() > 0)
        help_line("Press /s to toggle status effects", (float)HELP_STATUS_Y, binding_name(ACTION_STATUSES));
    y = (float)HELP_SECOND_Y;
    if (pages_open()) {
        help_line("Press /s///s to change page", y, binding_name(ACTION_PREVIOUS_PAGE), binding_name(ACTION_NEXT_PAGE));
        y = (float)(y + HELP_LINE);
    }
    if (human == NO_HUMAN)
        return;
    body = &sr_humans[human];
    y = chest_lines(player, body, y);
    if (0 < body->inventory[1].count && item_is_gun(body->inventory[1].items[0])) {
        help_line("Press /s to swap your weapon to your right hand", y, binding_name(ACTION_SWAP));
        y = (float)(y + HELP_LINE);
    }
    y = key_line(player, body, y);
    if (0 < body->inventory[0].count) {
        int right_item = body->inventory[0].items[0];
        int right_type = sr_items[right_item].type;

        if (item_is_gun(right_item))
            y = gun_lines(body, &sr_players[player], y);
        else if (item_is_container(right_type)) {
            container_lines(player, body, y);
            return;
        } else if (item_is_money(right_type)) {
            money_lines(player, body, y);
            return;
        }
        if (right_type == ITEM_BRIEFCASE) {
            help_line("/s to open briefcase", y, binding_name(ACTION_FIRE));
            y = (float)(y + HELP_LINE);
        }
        if (right_type == ITEM_OPEN_BRIEFCASE) {
            help_line("/s to close briefcase", y, binding_name(ACTION_FIRE));
            if (body->inventory[1].count < 1)
                help_line("Press /s+/s to unload item from briefcase", (float)(y + HELP_LINE), binding_name(ACTION_OTHER_HAND), binding_name(ACTION_RELOAD));
            else
                help_line("Press /s+/s to load item into briefcase", (float)(y + HELP_LINE), binding_name(ACTION_OTHER_HAND), binding_name(ACTION_RELOAD));
        }
    }
}
