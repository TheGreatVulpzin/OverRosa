/* The menu of a shop of a mod (type=shop): the tabs, the rows in pages and the sale. See game/shops.h. */
#ifndef CL_MENU_SHOP_H
#define CL_MENU_SHOP_H

#include "wire.h"

/* Keep what the server says about one part of a shop. */
void shop_menu_set(const WireShop *shop);
/* Forget all of it. */
void shop_menu_clear(void);

/* Build the items of the menu for the shop in Player.menu_building. */
void shop_menu_build(int player);

/* What the menu shows now, for the tests. */
typedef struct ShopMenuStats {
    int page, pages, rows;
} ShopMenuStats;

const ShopMenuStats *shop_menu_stats(void);

#endif /* CL_MENU_SHOP_H */
