/* The list of what is in the container of the right hand or in the chest in view. See container_list.h. */
#include "render/container_list.h"

#include "client.h"
#include "input/bindings.h"
#include "input/mouse.h"
#include "item_containers.h"
#include "player_actions.h"
#include "props.h"
#include "render/text.h"
#include "sr_runtime.h"

#define ROWS 8
#define ROW 16.0f
#define LIST_X 584.0f
#define LIST_END 568.0f
/* The flags of the names of the hands in hud.c. A name can come from a mod, so it is never read as a format. */
#define NAME_FLAGS (0x29 | 0x40)
#define HUD_STATE_SHIFT 8

/* The item that the player chose, and its place in the list. */
static int chosen = -1, place, shown = -1;

int container_list_shown(int player)
{
    const Player *p = &sr_players[player];
    const Human *human = p->human_id >= 0 && p->human_id < SR_HUMAN_CAPACITY ? &sr_humans[p->human_id] : NULL;
    const int item = human != NULL && human->inventory[0].count > 0 && human->vehicle_id == -1 ? human->inventory[0].items[0] : -1;
    const int object = human != NULL ? prop_looked_at(human) : -1;
    int first;

    if (object != -1 && prop_storage_is_reachable(object)) {
        const int chest = prop_storage(object);

        return chest != -1 && item_contents_list(chest, &first, 1) > 0 ? chest : -1;
    }
    if (item < 0 || item >= SR_ITEM_CAPACITY || !item_is_container(sr_items[item].type) || !item_container_is_reachable(item) ||
        (p->hud_inventory[0].items[0] >> HUD_STATE_SHIFT) == CONTAINER_HUD_LOCKED)
        return -1;
    return item_contents_list(item, &first, 1) > 0 ? item : -1;
}

/* Read the list and find the chosen item in it. When the item is gone, its neighbor is the chosen one. */
static int read_list(int container, int *list)
{
    const int count = item_contents_list(container, list, CONTAINER_SLOTS_MAX);
    int i;

    if (container != shown) {
        shown = container;
        place = count - 1;
    } else {
        for (i = 0; i < count; i++)
            if (list[i] == chosen)
                place = i;
    }
    place = place < 0 ? 0 : place >= count ? count - 1 : place;
    chosen = list[place];
    return count;
}

int container_list_input(int player)
{
    InputMouse *mouse = &cl_data_input_mouse;
    const int container = container_list_shown(player);
    const int chest = container != -1 && item_storage_object(&sr_items[container]) != -1;
    const int other = action_held(ACTION_OTHER_HAND) != 0;
    int list[CONTAINER_SLOTS_MAX], count;

    if (container == -1 || (other && !chest))
        return 0;
    count = read_list(container, list);
    place += mouse->wheel_down - mouse->wheel_up;
    mouse->wheel_down = mouse->wheel_up = 0;
    place = place < 0 ? 0 : place >= count ? count - 1 : place;
    chosen = list[place];
    /* An item comes out of a container into the left hand, and out of a chest into the hand that the keys use. */
    if (action_pressed(ACTION_RELOAD) && sr_humans[sr_players[player].human_id].inventory[chest ? other : 1].count == 0)
        player_addaction_item(player, container, chosen);
    return 1;
}

void container_list_draw(int player)
{
    const int container = container_list_shown(player);
    int list[CONTAINER_SLOTS_MAX], count, first, last, i;

    if (container == -1) {
        shown = -1;
        return;
    }
    count = read_list(container, list);
    first = place - ROWS / 2;
    if (first > count - ROWS)
        first = count - ROWS;
    if (first < 0)
        first = 0;
    last = first + ROWS < count ? first + ROWS : count;
    for (i = first; i < last; i++) {
        const float light = i == place ? 1.0f : 0.5f;

        drawtext(sr_itemtypes[sr_items[list[i]].type].name, LIST_X, LIST_END - ROW * (float)(last - 1 - i), i == place ? 18.0f : 16.0f, NAME_FLAGS,
                 light, light, light, 1.0f);
    }
}
