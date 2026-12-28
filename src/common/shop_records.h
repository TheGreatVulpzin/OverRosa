/* The records of shops: the sections of content/<file>.ini with type=shop.
 *
 * A shop sells and buys things of the game and of the mods: items, vehicles, props and actions. It stands at one or more places of a map: a
 * building, a named point in a building, or a prop. The building needs no change, so a shop works on the map of the game and on a new map.
 *
 * Both sides read the lists and the prices, so the client draws the pages with no packet. The server alone has the places, the rules and what
 * happens after a purchase. The code here has no dependency on the game.
 */
#ifndef SR_SHOP_RECORDS_H
#define SR_SHOP_RECORDS_H

#include "mod_condition.h"
#include "mod_records.h"

#define SHOP_MAX 1024 /* of all the mods together */
#define SHOP_FIRST 1  /* the number of the first shop. 0 is no shop */
#define SHOP_TABS_MAX 16
#define SHOP_LIST_SIZE (MOD_LINE_MAX + 1)
#define SHOP_LIST_NAMES 256 /* the most names in one list */
#define SHOP_VALUES_MAX 512 /* the prices and the stocks of one shop */
#define SHOP_NAMES_SIZE 16384
#define SHOP_PRICE_MAX 1000000
#define SHOP_STOCK_MAX 9999
#define SHOP_DAY_HOURS 24

typedef struct ShopTab {
    char name[MOD_WORD_SIZE];
    char list[SHOP_LIST_SIZE];
} ShopTab;

/* The families price.<name>, sell_price.<name> and stock.<name>. */
typedef enum ShopValueKind { SHOP_VALUE_PRICE, SHOP_VALUE_SELL_PRICE, SHOP_VALUE_STOCK, SHOP_VALUE_KINDS } ShopValueKind;

typedef struct ShopValue {
    int kind; /* ShopValueKind */
    int name; /* the place of the name of the thing in "names" */
    int value;
} ShopValue;

typedef struct ShopValues {
    int count;
    int names_length;
    ShopValue list[SHOP_VALUES_MAX];
    char names[SHOP_NAMES_SIZE];
} ShopValues;

typedef struct ShopRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE];
    char location[SHOP_LIST_SIZE]; /* shop_place_next reads it */
    char buy_list[SHOP_LIST_SIZE];
    char sell_list[SHOP_LIST_SIZE];
    int tab_count;
    ShopTab tabs[SHOP_TABS_MAX];
    ShopValues values;
    float price_scale;
    int restock_time; /* ticks. 0: only a new round fills the stock */
    int buy_limit;    /* 0: the limit of the game */
    int buy_limit_time;
    int open_hours[2]; /* the shop is open from the first to the second hour. The two are equal for a shop that never closes */
    char condition[CONDITION_SIZE];
    char buy_action[MOD_REF_SIZE], buy_effect[MOD_REF_SIZE], sell_action[MOD_REF_SIZE], sell_effect[MOD_REF_SIZE];
} ShopRecord;

/* One place of the key "location": overrosa:bar1@169,82  restaurant.counter  my_mod:kiosk */
typedef struct ShopPlace {
    char mod[MOD_NAME_SIZE];     /* empty: the name has no mod id */
    char name[MOD_NAME_SIZE];    /* a label, the file of a building, or a prop */
    char point[MOD_NAME_SIZE];   /* a named point of the building, or empty */
    int has_at;                  /* 1: only the building that stands at x, z of the map file */
    int x, z;
} ShopPlace;

/* Take the next place of the text and move "at" after it. Return 1, 0 at the end, or -1 for a place with a wrong form. */
int shop_place_next(const char **at, ShopPlace *place);

/* A name of a section as a title: "toy_store" gives "Toy Store". */
void shop_title(const char *name, char *out, size_t size);

/* The name of a thing in the values of the shop, as the mod wrote it. */
const char *shop_value_name(const ShopRecord *shop, const ShopValue *value);

extern const ModType mod_type_shop;

#endif /* SR_SHOP_RECORDS_H */
