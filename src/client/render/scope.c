/* The picture of a sight in front of the eye: gun.zoom_overlay of the gun, or of a piece on it. */
#include "render/scope.h"

#include "asset_core.h"
#include "attachments.h"
#include "client.h"
#include "render/draw2d.h"
#include "render/frame_list.h"
#include "setup/registry_reload.h"
#include "sr_runtime.h"

#define MOVE_AIM 2
/* The view must come this near to its zoom before the picture shows, so the player sees the gun go up. */
#define NEAR_ZOOM 0.9f
/* The canvas is 1024 by 640. A wide screen shows more at the sides. */
#define CANVAS_WIDTH 1024.0f
#define CANVAS_HEIGHT 640.0f
#define SIDE 4096.0f

static int gun_in_hand(int human)
{
    const InventorySlot *hand = &sr_humans[human].inventory[0];
    const int item = hand->count > 0 ? hand->items[0] : -1;

    return item >= 0 && item < SR_ITEM_CAPACITY && (unsigned)sr_items[item].type < SR_ITEMTYPE_CAPACITY && sr_itemtypes[sr_items[item].type].is_gun != 0
               ? item
               : -1;
}

float scope_zoom(int human)
{
    const int gun = gun_in_hand(human);
    GunValues values;

    if (gun == -1)
        return 0.5f;
    gun_now(gun, &values);
    return values.rules.zoom > 1.0f ? (float)(1.0 - 1.0 / values.rules.zoom) : 0.0f;
}

int scope_texture(int player)
{
    const Player *p;
    GunValues values;
    int gun;

    if (player < 0 || sr_players[player].human_id == -1 || sr_humans[sr_players[player].human_id].health <= 0 ||
        !frame_first_person(sr_players[player].human_id))
        return -1;
    p = &sr_players[player];
    gun = p->move_mode == MOVE_AIM ? gun_in_hand(p->human_id) : -1;
    if (gun == -1)
        return -1;
    gun_now(gun, &values);
    if (values.rules.zoom_overlay < 0 || p->zoom < scope_zoom(p->human_id) * NEAR_ZOOM ||
        !registry_number_loaded(ASSET_KIND_TEXTURE, values.rules.zoom_overlay))
        return -1;
    return values.rules.zoom_overlay;
}

void scope_draw(int texture)
{
    const float left = (CANVAS_WIDTH - CANVAS_HEIGHT) / 2.0f;

    drawbitmap(-1, left - SIDE, 0.0f, SIDE, CANVAS_HEIGHT, 0, 0.0f, 0.0f, 0.0f, 1.0f);
    drawbitmap(-1, left + CANVAS_HEIGHT, 0.0f, SIDE, CANVAS_HEIGHT, 0, 0.0f, 0.0f, 0.0f, 1.0f);
    drawbitmap(texture, left, 0.0f, CANVAS_HEIGHT, CANVAS_HEIGHT, 0, 1.0f, 1.0f, 1.0f, 1.0f);
}
