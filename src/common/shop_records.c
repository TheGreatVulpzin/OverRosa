/* The keys of a shop. See shop_records.h. */
#include "shop_records.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define FIELD(f) offsetof(ShopRecord, f), sizeof(((ShopRecord *)0)->f)
#define PLACE_MAX 100000 /* the largest number after @ */

static const int value_min[SHOP_VALUE_KINDS] = {0, 0, 1};
static const int value_max[SHOP_VALUE_KINDS] = {SHOP_PRICE_MAX, SHOP_PRICE_MAX, SHOP_STOCK_MAX};

/* ---- the places ---- */

static int read_coordinate(const char *text, int *out)
{
    double number;

    if (!mod_read_number(text, MOD_UNIT_NONE, -PLACE_MAX, PLACE_MAX, &number) || number != floor(number))
        return 0;
    *out = (int)number;
    return 1;
}

int shop_place_next(const char **at, ShopPlace *place)
{
    char one[MOD_REF_SIZE], second[MOD_REF_SIZE], *sign, *dot;

    if (!mod_list_next(at, one, sizeof one))
        return 0;
    memset(place, 0, sizeof *place);
    sign = strchr(one, '@');
    if (sign != NULL) {
        *sign = 0;
        /* The two numbers have a comma between them, so the second one is the next part of the list. */
        if (!read_coordinate(sign + 1, &place->x) || !mod_list_next(at, second, sizeof second) || !read_coordinate(second, &place->z))
            return -1;
        place->has_at = 1;
    }
    if (!mod_ref_ok(one) || !mod_ref_split(one, "", place->mod, place->name, sizeof place->mod))
        return -1;
    /* A label, a file name and the name of a prop have no dot, so what comes after one is a point. */
    dot = strchr(place->name, '.');
    if (dot != NULL) {
        *dot = 0;
        snprintf(place->point, sizeof place->point, "%s", dot + 1);
        if (place->name[0] == 0 || !mod_word_ok(place->point, sizeof place->point))
            return -1;
    }
    return 1;
}

static int read_location(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    const char *at = value;
    ShopPlace place;
    int result, count = 0;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    while ((result = shop_place_next(&at, &place)) == 1)
        count++;
    if (result < 0 || count == 0 || strlen(value) >= SHOP_LIST_SIZE)
        return 0;
    strcpy(field, value);
    return 1;
}

/* ---- the hours ---- */

static int read_hours(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    const char *dots = strstr(value, "..");
    char first[16];
    double from, to;
    int hours[2];

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    if (dots == NULL || (size_t)(dots - value) >= sizeof first)
        return 0;
    memcpy(first, value, (size_t)(dots - value));
    first[dots - value] = 0;
    if (!mod_read_number(first, MOD_UNIT_NONE, 0, SHOP_DAY_HOURS, &from) || !mod_read_number(dots + 2, MOD_UNIT_NONE, 0, SHOP_DAY_HOURS, &to) ||
        from != floor(from) || to != floor(to) || from == to)
        return 0;
    hours[0] = (int)from;
    hours[1] = (int)to;
    memcpy(field, hours, sizeof hours);
    return 1;
}

/* ---- the values of the things ---- */

const char *shop_value_name(const ShopRecord *shop, const ShopValue *value)
{
    return shop->values.names + value->name;
}

/* "name" is the whole key, because the part of a family has no room for a long name with the id of its mod. */
static int read_value(ShopValues *values, ShopValueKind kind, const char *name, const char *value, char *why, size_t why_size)
{
    const char *thing = strchr(name, '.') + 1;
    double number;
    size_t length;
    int i;

    if (!mod_ref_ok(thing)) {
        message_invalid(why, why_size, "key", name, "the name of a thing after the dot: name or mod:name");
        return 0;
    }
    if (!mod_read_number(value, MOD_UNIT_NONE, value_min[kind], value_max[kind], &number) || number != floor(number))
        return 0;
    for (i = 0; i < values->count; i++)
        if (values->list[i].kind == (int)kind && mod_name_equal(values->names + values->list[i].name, thing))
            break;
    length = strlen(thing) + 1;
    if (i == values->count) {
        if (values->count == SHOP_VALUES_MAX || (size_t)values->names_length + length > sizeof values->names) {
            snprintf(why, why_size, "too many prices and stocks (max %d)", SHOP_VALUES_MAX);
            return 0;
        }
        values->count++;
        values->list[i].kind = kind;
        values->list[i].name = values->names_length;
        memcpy(values->names + values->names_length, thing, length);
        values->names_length += (int)length;
    }
    values->list[i].value = (int)number;
    return 1;
}

static int read_price(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)part;
    return read_value(field, SHOP_VALUE_PRICE, name, value, why, why_size);
}

static int read_sell_price(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)part;
    return read_value(field, SHOP_VALUE_SELL_PRICE, name, value, why, why_size);
}

static int read_stock(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)part;
    return read_value(field, SHOP_VALUE_STOCK, name, value, why, why_size);
}

void shop_title(const char *name, char *out, size_t size)
{
    size_t i;
    int start = 1;

    for (i = 0; i + 1 < size && name[i] != 0; i++) {
        const char c = name[i] == '_' ? ' ' : name[i];

        out[i] = start && c >= 'a' && c <= 'z' ? (char)(c - 32) : c;
        start = c == ' ';
    }
    out[i] = 0;
}

/* ---- the table ---- */

static const ModList tab_list = {offsetof(ShopRecord, tab_count), offsetof(ShopRecord, tabs), sizeof(ShopTab), SHOP_TABS_MAX, "tabs", NULL};

#define LIST(key, field, text) \
    {key, MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(field), .max = SHOP_LIST_NAMES, .target = MOD_TARGET_PRODUCT, .help = text}
#define VALUE(key, reader, words, text) \
    {key, MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(values), .read = reader, .expected = words, .help = text}
#define AFTER(key, field, kind, text) \
    {key, MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(field), .flags = MOD_KEY_SERVER, .target = kind, .help = text}

static const ModKey own[] = {
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The name that the player sees. With no key it is the name of the section"},
    {"location", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(location), .read = read_location, .flags = MOD_KEY_NEEDED | MOD_KEY_SERVER,
     .expected = "places such as overrosa:bar1@169,82, restaurant or restaurant.counter",
     .help = "Where the shop is: buildings by their file or their label, named points of a building, and props"},
    LIST("buy_list", buy_list, "What a player can buy"),
    {"tab.<name>", MOD_KEY_NAMES, MOD_UNIT_NONE, offsetof(ShopTab, list), SHOP_LIST_SIZE, .max = SHOP_LIST_NAMES, .target = MOD_TARGET_PRODUCT, .list = &tab_list,
     .help = "What a player can buy in a tab of the shop"},
    {"sell_list", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(sell_list), .max = SHOP_LIST_NAMES, .target = MOD_TARGET_ITEM, .help = "The items that a player can sell to the shop"},
    VALUE("price.<name>", read_price, "a whole number from 0 to 1000000", "The price of a thing in this shop"),
    VALUE("sell_price.<name>", read_sell_price, "a whole number from 0 to 1000000", "The money that a player gets for a thing. With no key it is half of the price"),
    VALUE("stock.<name>", read_stock, "a whole number from 1 to 9999", "How many the shop has until the next restock"),
    {"price_scale", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(price_scale), .min = 0, .max = 100, .standard = "1", .help = "All the prices of the shop. 1 is normal"},
    {"restock_time", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(restock_time), .min = 1, .max = MOD_TICKS_DAY, .flags = MOD_KEY_SERVER,
     .help = "The time from the first sale until the stock is full again. With no key a new round fills it"},
    {"buy_limit", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(buy_limit), .min = 1, .max = 100, .flags = MOD_KEY_SERVER,
     .help = "How many things one player can buy here. With no key it is the limit of the game"},
    {"buy_limit_time", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(buy_limit_time), .min = 1, .max = MOD_TICKS_DAY, .flags = MOD_KEY_SERVER,
     .help = "The time after which the buy_limit starts again. With no key it starts again when the game resets the purchases"},
    {"open_hours", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(open_hours), .read = read_hours, .flags = MOD_KEY_SERVER,
     .expected = "two different hours from 0 to 24, such as 8..18", .help = "The hours of the day when the shop is open"},
    {"condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(condition), .read = condition_read_key, .flags = MOD_KEY_SERVER,
     .expected = "a condition such as on_foot or money>=100", .help = "The player can use the shop only when this is true"},
    AFTER("buy_action", buy_action, MOD_TARGET_ACTION, "The action that runs after a purchase"),
    AFTER("buy_effect", buy_effect, MOD_TARGET_EFFECT, "What the players see and hear after a purchase"),
    AFTER("sell_action", sell_action, MOD_TARGET_ACTION, "The action that runs after a player sold something"),
    AFTER("sell_effect", sell_effect, MOD_TARGET_EFFECT, "What the players see and hear after a player sold something"),
};

static const ModKeyGroup groups[] = {MOD_OWN(own)};

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    ShopRecord *r = data;

    if (r->restock_time > 0 && !mod_seen(seen, "stock.<name>")) {
        snprintf(why, why_size, "restock_time: requires stock.<name>");
        return 0;
    }
    if (r->buy_limit_time > 0 && r->buy_limit == 0) {
        snprintf(why, why_size, "buy_limit_time: requires buy_limit");
        return 0;
    }
    if (r->title[0] == 0)
        shop_title(r->name, r->title, sizeof r->title);
    return 1;
}

const ModType mod_type_shop = {
    .name = "shop", .record_size = sizeof(ShopRecord), .max_sections = SHOP_MAX, .max_records = SHOP_MAX, .first_number = SHOP_FIRST,
    .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish, .help = "A shop at a place of the map",
};
