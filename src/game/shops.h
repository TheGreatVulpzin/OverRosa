/* The shops of the mods in the game (type=shop, common/shop_records.h).
 *
 * A shop opens when the player comes to one of its places (map_places.h). The player gets the menu MENU_SHOP, and Player.menu_building is the number
 * of the shop, so the packets of the game carry both. A client with no OverRosa cannot show this menu, so it keeps the menu of the game in that
 * building.
 *
 * Each side reads the rows and the prices in its own records file, and the server tells only what changed since: the stock, the price of a row, a row
 * that is blocked or hidden, and a limit (WireShop). The client sends the shop and the row, and the server checks all of it again: the place, the
 * hours, the condition, the stock, the limit and the money.
 *
 * All the places of a shop have one stock. A restock and a new round fill it. */
#ifndef SR_SHOPS_H
#define SR_SHOPS_H

#include "shop_catalog.h"
#include "sr_types.h"

#define MENU_SHOP 13

/* The value of a menu action of a shop. */
#define SHOP_ACTION(shop, row) ((int)((unsigned)(shop) << 16 | (unsigned)(row)))

/* What can change in a row while the game runs. */
typedef struct ShopRowState {
    int price;
    int left;  /* the stock, or -1 for a thing that never runs out. A thing in two rows has its stock in the first one (ShopRow.same) */
    int flags; /* WIRE_SHOP_BLOCKED and WIRE_SHOP_HIDDEN */
} ShopRowState;

/* Read the shops of the active mods, after the items, the vehicles, the props, the effects and the actions. Return the number of them. */
int shops_reload(void);
const ShopCatalog *shops_catalog(void);
/* The changes of a row, or NULL for a row that is not there. The caller can write them, and the players see it soon. */
ShopRowState *shops_row_state(int shop, int row);

/* The buildings of the level changed. */
void shops_level_changed(void);
/* The count of the places of a shop on this map. */
int shops_place_count(int shop);

/* Open the shop where the player is, or close it. Return 0 when the player is in no shop, and then the menus of the game count. */
int shops_player(int player);
/* A press in the menu of a shop. Return 1 when the player bought or sold something. */
int shops_action(int player, int value);
/* The item of a type that a human can sell: the first one that the human carries, but no container with things in it. Return -1 for none. */
int shops_carried_item(const Human *human, int type);
/* The game gives the players their purchases back. */
void shops_reset_purchases(void);
/* One tick: the stock, a new round, and what the players see. */
void shops_tick(void);

#endif /* SR_SHOPS_H */
