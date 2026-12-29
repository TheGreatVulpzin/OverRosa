/* The catalog of the shops of the active mods: the records with each name of a thing as a number, and with the prices.
 *
 * Both sides build it from the records file, so the row 12 of a shop is the same thing on the server and on the client. The rows of a shop are in one
 * list: first the things that a player can buy, tab after tab, and then the things that a player can sell. A name that leads to nothing keeps its
 * row, and nobody sees it, so a client that cannot read one record does not move the others. */
#ifndef SR_SHOP_CATALOG_H
#define SR_SHOP_CATALOG_H

#include "mod_parts.h"
#include "shop_records.h"

#define SHOP_NOTHING (-1)
/* The most rows of one shop. The packet of the changes counts them in parts (WireShop). */
#define SHOP_ROWS_MAX 4096

typedef struct ShopRow {
    ModTarget kind; /* MOD_TARGET_ITEM, MOD_TARGET_VEHICLE, MOD_TARGET_PROP or MOD_TARGET_ACTION */
    int number;     /* the type in the game, the number of the action, or SHOP_NOTHING */
    int price;      /* what the player pays, or what the player gets for a row of a sale */
    int stock;      /* 0: the shop never runs out of it */
    int same;       /* the first row of the shop with the same thing. A thing in two tabs has one stock */
} ShopRow;

typedef struct ShopPage {
    char title[MOD_TITLE_SIZE];
    int first, count; /* of the rows */
} ShopPage;

typedef struct Shop {
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE]; /* an empty mod: no shop has this number */
    char title[MOD_TITLE_SIZE];
    int tab_count;
    ShopPage tabs[SHOP_TABS_MAX + 1]; /* the rows of buy_list are a tab too */
    int sell_first; /* the first row that a player sells */
    int row_count;
    ShopRow *rows;
    /* The rest is for the server only. */
    char *location;
    char *delivery_spawn; /* empty: in front of the player */
    char condition[CONDITION_SIZE];
    int restock_time, buy_limit, buy_limit_time;
    int open_hours[2];
    char buy_action[MOD_REF_SIZE], buy_effect[MOD_REF_SIZE], sell_action[MOD_REF_SIZE], sell_effect[MOD_REF_SIZE];
} Shop;

/* What a client knows about an action. */
typedef struct ShopAction {
    char title[MOD_TITLE_SIZE]; /* empty: no shop can sell it */
    int price;
} ShopAction;

typedef struct ShopCatalog {
    int count; /* one more than the last place with a shop */
    Shop *shops;
    int action_count;
    ShopAction *actions; /* in the order of the places of the actions */
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
} ShopCatalog;

/* A thing with a key "shop". */
typedef struct ShopThing {
    ModTarget kind;
    int number;
    const char *mod, *name;
    const ModSale *sale;
} ShopThing;

/* What the program knows about the items, the vehicles and the props. */
typedef struct ShopSource {
    /* The number of <mod>:<name>, or -1. */
    int (*find)(ModTarget kind, const char *mod, const char *name);
    int (*price)(ModTarget kind, int number);
    /* The things that have a key "shop", from *at = 0. Return 0 at the end. */
    int (*next)(int *at, ShopThing *thing);
} ShopSource;

/* Drop the shops and read a records file. No text gives an empty catalog, and no source gives shops with no rows. The first call needs a catalog with
 * only zeros. Return "count". */
int shop_catalog_build(ShopCatalog *catalog, const char *text, size_t length, const ShopSource *source);
void shop_catalog_free(ShopCatalog *catalog);

/* The shop of a number, or NULL. */
const Shop *shop_catalog_entry(const ShopCatalog *catalog, int number);
/* The number of the shop <mod>:<name> (no case), or 0. */
int shop_catalog_find(const ShopCatalog *catalog, const char *mod, const char *name);
/* The action of a number, or NULL. */
const ShopAction *shop_catalog_action(const ShopCatalog *catalog, int number);

/* Say if the shop is open at an hour of the day. */
int shop_is_open(const Shop *shop, double hour);

#endif /* SR_SHOP_CATALOG_H */
