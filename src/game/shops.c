/* The shops of the mods in the game. See shops.h. */
#include "shops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "effect_mods.h"
#include "events.h"
#include "item_containers.h"
#include "item_mods.h"
#include "map_places.h"
#include "mod_files.h"
#include "mod_message.h"
#include "object_types.h"
#include "prop_mods.h"
#include "sr_runtime.h"
#include "statuses.h"
#include "vectors.h"
#include "vehicle_mods.h"
#include "wire.h"

#define PLAYERS 256
#define ITEM_KEY 24
#define GAME_PURCHASES 10 /* the limits of the game, for a shop with no buy_limit */
#define GAME_CARS 3
#define GAMETYPE_WORLD 4
#define TICKS_HOUR 216000.0
#define PLACE_STEP 8      /* a player looks for a shop this often */
#define SHOW_STEP 6
#define PURCHASES_MAX 2048
#define NO_ACCOUNT (-1)
#define ALL_SLOTS 8
#define SAME_PLACE 0.5f

typedef struct ShopState {
    ShopRowState *rows;
    unsigned restock_at; /* 0: the stock is full */
    Condition condition;
    int buy_action, buy_effect, sell_action, sell_effect;
    MapPlaceList places;
} ShopState;

/* What a player bought in a shop that has a buy_limit. */
typedef struct Purchase {
    int shop; /* 0: free */
    int account, player; /* a player with no account has NO_ACCOUNT */
    int count;
    unsigned until; /* 0: until the game gives the purchases back */
} Purchase;

/* The last state of a part that the client has. */
typedef struct Held {
    unsigned short shop;
    unsigned hash;
} Held;

static ShopCatalog catalog;
static ShopState *states; /* for each place of the catalog */
static Purchase purchases[PURCHASES_MAX];
static Held held[PLAYERS][WIRE_SHOP_PARTS];
static int held_account[PLAYERS];
static int near_shop[PLAYERS], near_human[PLAYERS];
static unsigned now = 1; /* ticks since the start of the program */
static int last_round;

/* ---- the records ---- */

static int source_find(ModTarget kind, const char *mod, const char *name)
{
    switch (kind) {
    case MOD_TARGET_ITEM: return item_mods_find(mod, name);
    case MOD_TARGET_VEHICLE: return vehicle_mods_find(mod, name);
    case MOD_TARGET_PROP: return prop_catalog_find(prop_mods_catalog(), mod, name);
    default: return -1;
    }
}

static int source_price(ModTarget kind, int number)
{
    if (kind == MOD_TARGET_ITEM)
        return sr_itemtypes[number].price;
    return kind == MOD_TARGET_PROP ? prop_mods_record(number)->sale.price : sr_objecttypes[number].price;
}

static int put_thing(ShopThing *thing, ModTarget kind, const ModType *type, int place, const char *mod, const char *name, const ModSale *sale)
{
    if (mod[0] == 0 || sale->shop[0] == 0)
        return 0;
    thing->kind = kind;
    thing->number = mod_type_number(type, place);
    thing->mod = mod;
    thing->name = name;
    thing->sale = sale;
    return 1;
}

/* The items, then the vehicles, then the props, each in the order of the records file: the same order on both sides. */
static int source_next(int *at, ShopThing *thing)
{
    const ItemCatalog *items = item_mods_catalog();
    const VehicleCatalog *vehicles = vehicle_mods_catalog();
    const PropCatalog *props = prop_mods_catalog();
    const int item_places = (int)(sizeof items->entries / sizeof items->entries[0]);
    const int vehicle_places = item_places + VEHICLE_CATALOG_PLACES;
    const int all = vehicle_places + (int)(sizeof props->entries / sizeof props->entries[0]);

    while (*at < all) {
        const int place = (*at)++;
        int found;

        if (place < item_places) {
            const ItemCatalogEntry *entry = &items->entries[place];

            found = put_thing(thing, MOD_TARGET_ITEM, &mod_type_item, place, entry->mod, entry->record.name, &entry->record.sale);
        } else if (place < vehicle_places) {
            const VehicleCatalogEntry *entry = &vehicles->entries[place - item_places];

            found = put_thing(thing, MOD_TARGET_VEHICLE, &mod_type_vehicle, place - item_places, entry->mod, entry->record.name, &entry->record.sale);
        } else {
            const PropCatalogEntry *entry = &props->entries[place - vehicle_places];

            found = put_thing(thing, MOD_TARGET_PROP, &mod_type_prop, place - vehicle_places, entry->mod, entry->record.name, &entry->record.sale);
        }
        if (found)
            return 1;
    }
    return 0;
}

static void fill_stock(int shop)
{
    const Shop *s = shop_catalog_entry(&catalog, shop);
    ShopState *state = &states[shop - 1];
    int i;

    state->restock_at = 0;
    for (i = 0; s != NULL && i < s->row_count; i++)
        state->rows[i].left = s->rows[i].stock > 0 ? s->rows[i].stock : -1;
}

static void free_states(void)
{
    int i;

    for (i = 0; states != NULL && i < catalog.count; i++) {
        free(states[i].rows);
        map_places_free(&states[i].places);
    }
    free(states);
    states = NULL;
}

int shops_reload(void)
{
    static const ShopSource source = {source_find, source_price, source_next};
    size_t length;
    const char *text = mod_files_records(&length);
    int number, i, failed = 0;

    free_states();
    memset(purchases, 0, sizeof purchases);
    memset(held, 0, sizeof held);
    memset(near_shop, 0, sizeof near_shop);
    shop_catalog_build(&catalog, text, length, &source);
    states = catalog.count > 0 ? calloc((size_t)catalog.count, sizeof *states) : NULL;
    if (states == NULL)
        shop_catalog_free(&catalog);
    for (number = 1; number <= catalog.count; number++) {
        const Shop *shop = shop_catalog_entry(&catalog, number);
        ShopState *state = &states[number - 1];

        if (shop == NULL)
            continue;
        state->rows = calloc((size_t)shop->row_count + 1, sizeof *state->rows);
        if (state->rows == NULL) {
            failed = 1;
            break;
        }
        for (i = 0; i < shop->row_count; i++)
            state->rows[i].price = shop->rows[i].price;
        fill_stock(number);
        condition_read(shop->condition, &state->condition, NULL, 0);
        condition_find_names(&state->condition, shop->mod, actions_condition_name);
        state->buy_action = actions_find(shop->mod, shop->buy_action);
        state->sell_action = actions_find(shop->mod, shop->sell_action);
        state->buy_effect = effect_mods_find(shop->mod, shop->buy_effect);
        state->sell_effect = effect_mods_find(shop->mod, shop->sell_effect);
    }
    if (failed) {
        free_states();
        shop_catalog_free(&catalog);
    }
    shops_level_changed();
    return catalog.count;
}

const ShopCatalog *shops_catalog(void)
{
    return &catalog;
}

ShopRowState *shops_row_state(int shop, int row)
{
    const Shop *s = shop_catalog_entry(&catalog, shop);

    return s != NULL && row >= 0 && row < s->row_count ? &states[shop - 1].rows[row] : NULL;
}

static int same_place(const MapPlace *a, const MapPlace *b)
{
    if (a->kind != b->kind || a->prop != b->prop)
        return 0;
    return a->kind == MAP_PLACE_PROP || (vectordistance(&a->pos, &b->pos) < SAME_PLACE && a->width == b->width && a->depth == b->depth && a->radius == b->radius);
}

/* Two shops with their own hours or their own condition can share a place. */
static int is_always_open(const Shop *shop, const ShopState *state)
{
    return state->condition.count == 0 && shop->open_hours[0] == shop->open_hours[1];
}

/* Tell the owner about a shop that never opens, because another one has the same place. */
static void warn_same_place(int number)
{
    const Shop *shop = shop_catalog_entry(&catalog, number);
    const MapPlaceList *mine = &states[number - 1].places;
    int other, i, k;

    for (other = 1; other < number; other++) {
        const Shop *first = shop_catalog_entry(&catalog, other);
        const MapPlaceList *places = &states[other - 1].places;

        if (first == NULL || !is_always_open(first, &states[other - 1]))
            continue;
        for (i = 0; i < mine->count; i++)
            for (k = 0; k < places->count; k++)
                if (same_place(&mine->items[i], &places->items[k])) {
                    char text[MESSAGE_SIZE];

                    snprintf(text, sizeof text, "%s: [%s] location: shop \"%s:%s\" has the same place, only that one opens there", shop->mod, shop->name, first->mod,
                             first->name);
                    actions_warn(text);
                    return;
                }
    }
}

void shops_level_changed(void)
{
    int number;

    memset(near_shop, 0, sizeof near_shop);
    for (number = 1; number <= catalog.count; number++) {
        const Shop *shop = shop_catalog_entry(&catalog, number);
        MapPlaceList *places = &states[number - 1].places, delivery = {0};
        int tell = map_places_ready() && sr_server;

        map_places_free(places);
        if (shop == NULL)
            continue;
        map_places_find(places, shop->mod, shop->location);
        if (!tell)
            continue;
        if (places->count == 0)
            map_places_warn(shop->mod, shop->name, "location", shop->location, "the shop does not open");
        warn_same_place(number);
        if (shop->delivery_spawn[0] == 0)
            continue;
        if (map_places_find(&delivery, shop->mod, shop->delivery_spawn) == 0)
            map_places_warn(shop->mod, shop->name, "delivery_spawn", shop->delivery_spawn, "the shop sells no vehicle and no prop");
        map_places_free(&delivery);
    }
}

int shops_place_count(int shop)
{
    return shop_catalog_entry(&catalog, shop) != NULL ? states[shop - 1].places.count : 0;
}

/* ---- the purchases of a player ---- */

static Purchase *purchase_of(int player, int shop, int make)
{
    const int account = sr_players[player].account;
    Purchase *best = &purchases[0];
    int i;

    for (i = 0; i < PURCHASES_MAX; i++) {
        Purchase *p = &purchases[i];

        if (p->shop != 0 && p->until != 0 && p->until <= now)
            memset(p, 0, sizeof *p);
        if (p->shop == shop && p->account == account && (account != NO_ACCOUNT || p->player == player))
            return p;
        /* With no free place, the one that ends first goes. */
        if (best->shop != 0 && (p->shop == 0 || p->until - 1 < best->until - 1))
            best = p;
    }
    if (!make)
        return NULL;
    memset(best, 0, sizeof *best);
    best->shop = shop;
    best->account = account;
    best->player = player;
    return best;
}

static int is_at_limit(int player, int shop, ModTarget kind)
{
    const Shop *s = shop_catalog_entry(&catalog, shop);
    const Purchase *p;

    if (s->buy_limit > 0) {
        p = purchase_of(player, shop, 0);
        return p != NULL && p->count >= s->buy_limit;
    }
    switch (kind) {
    case MOD_TARGET_VEHICLE: return sr_players[player].num_cars >= GAME_CARS;
    case MOD_TARGET_ACTION: return 0;
    default: return sr_players[player].num_purchases >= GAME_PURCHASES;
    }
}

static void count_purchase(int player, int shop, ModTarget kind)
{
    const Shop *s = shop_catalog_entry(&catalog, shop);

    if (s->buy_limit > 0) {
        Purchase *p = purchase_of(player, shop, 1);

        if (p->count++ == 0 && s->buy_limit_time > 0)
            p->until = now + (unsigned)s->buy_limit_time;
    } else if (kind == MOD_TARGET_VEHICLE) {
        ++sr_players[player].num_cars;
    } else if (kind != MOD_TARGET_ACTION) {
        ++sr_players[player].num_purchases;
    }
}

void shops_reset_purchases(void)
{
    int i;

    for (i = 0; i < PURCHASES_MAX; i++)
        if (purchases[i].until == 0)
            purchases[i].shop = 0;
}

/* ---- the place ---- */

/* The day has hours only in the world mode. In the other modes a shop never closes. */
static int is_open(const Shop *shop)
{
    return sr_game.gametype != GAMETYPE_WORLD || shop_is_open(shop, sr_data_game_world.clock / TICKS_HOUR);
}

/* The ground that a place takes. The smaller one wins, so a counter in a building is found before the building. */
static float place_size(const MapPlace *place)
{
    switch (place->kind) {
    case MAP_PLACE_PROP: return -1.0f;
    case MAP_PLACE_POINT: return 0.0f;
    case MAP_PLACE_CIRCLE: return place->radius * place->radius * 3.14159265f;
    default: return place->width * place->depth;
    }
}

static int find_shop(int player, int human)
{
    const Human *h = &sr_humans[human];
    int shop, best = 0, i;
    float size = 0.0f;

    if (h->active == 0 || h->health < 1 || !actions_player_has_records(player))
        return 0;
    for (shop = 1; shop <= catalog.count; shop++) {
        const Shop *s = shop_catalog_entry(&catalog, shop);
        const MapPlaceList *places = &states[shop - 1].places;

        for (i = 0; s != NULL && i < places->count; i++) {
            const MapPlace *place = &places->items[i];

            if ((best != 0 && place_size(place) >= size) || !map_place_has(place, &h->pos))
                continue;
            if (!is_open(s) || !actions_condition_true(&states[shop - 1].condition, human, -1, -1))
                break;
            best = shop;
            size = place_size(place);
        }
    }
    return best;
}

int shops_player(int player)
{
    Player *p = &sr_players[player];

    if (catalog.count == 0 || !sr_server || (unsigned)p->human_id >= SR_HUMAN_CAPACITY)
        return 0;
    if (near_human[player] != p->human_id || (now + (unsigned)player) % PLACE_STEP == 0) {
        near_human[player] = p->human_id;
        near_shop[player] = find_shop(player, p->human_id);
    }
    if (near_shop[player] == 0) {
        if (p->menu == MENU_SHOP)
            p->menu = 0;
        return 0;
    }
    p->menu = MENU_SHOP;
    p->menu_building = near_shop[player];
    return 1;
}

/* ---- the trade ---- */

/* Return 1 when the player got the thing and paid for it. */
static int deliver(int player, int human, const Shop *shop, const ShopRow *row, int price)
{
    int made;

    if (row->kind == MOD_TARGET_ACTION)
        return actions_run(row->number, human, price);
    if (row->kind == MOD_TARGET_ITEM)
        made = actions_new_item(row->number, human);
    else if (shop->delivery_spawn[0] != 0)
        made = actions_new_object_at(row->number, human, shop->mod, shop->delivery_spawn);
    else
        made = actions_new_object(row->number, human);
    if (made == -1)
        return 0;
    if (row->kind == MOD_TARGET_VEHICLE) {
        const int key = actions_new_item(ITEM_KEY, human);

        if (key != -1) {
            sr_items[key].vehicle_id = made;
            createevent_updateitem((uint32_t)key);
        }
    }
    return actions_pay(player, -price) || price == 0;
}

static int buy(int player, int human, int shop, int number)
{
    const Shop *s = shop_catalog_entry(&catalog, shop);
    const ShopRow *row = &s->rows[number];
    ShopState *state = &states[shop - 1];
    ShopRowState *stock = &state->rows[row->same];
    const int price = state->rows[number].price;

    if (price < 0 || price > sr_players[player].money || stock->left == 0 || is_at_limit(player, shop, row->kind) || !deliver(player, human, s, row, price))
        return 0;
    if (stock->left > 0) {
        stock->left--;
        if (state->restock_at == 0 && s->restock_time > 0)
            state->restock_at = now + (unsigned)s->restock_time;
    }
    count_purchase(player, shop, row->kind);
    createevent_updateplayer(player);
    actions_human_effect(human, state->buy_effect);
    actions_run(state->buy_action, human, 0);
    return 1;
}

int shops_carried_item(const Human *h, int type)
{
    int slot, i, stored;

    for (slot = 0; slot < ALL_SLOTS; slot++)
        for (i = 0; i < h->inventory[slot].count && i < ALL_SLOTS; i++) {
            const int item = h->inventory[slot].items[i];

            if (sr_items[item].type == type && item_contents_list(item, &stored, 1) == 0)
                return item;
        }
    return -1;
}

static int sell(int player, int human, int shop, int number)
{
    const Shop *s = shop_catalog_entry(&catalog, shop);
    ShopState *state = &states[shop - 1];
    const int item = shops_carried_item(&sr_humans[human], s->rows[number].number), price = state->rows[number].price;

    if (item == -1 || price < 0 || !actions_pay(player, price))
        return 0;
    actions_delete_item(item);
    actions_human_effect(human, state->sell_effect);
    actions_run(state->sell_action, human, 0);
    return 1;
}

int shops_action(int player, int value)
{
    const Player *p = &sr_players[player];
    const int shop = (int)((unsigned)value >> 16), row = value & 0xffff, human = p->human_id;
    const ShopRowState *state = shops_row_state(shop, row);
    const Shop *s = shop_catalog_entry(&catalog, shop);

    if (state == NULL || !sr_server || p->menu != MENU_SHOP || p->menu_building != shop || (unsigned)human >= SR_HUMAN_CAPACITY ||
        find_shop(player, human) != shop || s->rows[row].number == SHOP_NOTHING || (state->flags & (WIRE_SHOP_BLOCKED | WIRE_SHOP_HIDDEN)) != 0)
        return 0;
    return row >= s->sell_first ? sell(player, human, shop, row) : buy(player, human, shop, row);
}

/* ---- what the players see ---- */

/* The rows of a part that differ from the record, for one player. */
static void read_part(int player, int shop, int part, WireShop *out)
{
    const Shop *s = shop_catalog_entry(&catalog, shop);
    const ShopState *state = &states[shop - 1];
    int i;

    memset(out, 0, sizeof *out);
    out->shop = (uint16_t)shop;
    out->part = (uint8_t)part;
    for (i = 0; i < WIRE_SHOP_PART_ROWS && part * WIRE_SHOP_PART_ROWS + i < s->row_count; i++) {
        const int number = part * WIRE_SHOP_PART_ROWS + i;
        const ShopRow *row = &s->rows[number];
        const ShopRowState *now_is = &state->rows[number];
        const int left = state->rows[row->same].left, stock = row->stock > 0 ? row->stock : -1;
        int flags = now_is->flags;
        WireShopRow *shown = &out->rows[out->count];

        if (row->number == SHOP_NOTHING)
            continue;
        if (number < s->sell_first && is_at_limit(player, shop, row->kind))
            flags |= WIRE_SHOP_LIMIT;
        if (flags == 0 && now_is->price == row->price && (number >= s->sell_first || left == stock))
            continue;
        shown->place = (uint8_t)i;
        shown->flags = (uint8_t)flags;
        shown->stock = (uint16_t)(number >= s->sell_first || left < 0 ? WIRE_SHOP_NO_STOCK : left);
        shown->price = now_is->price;
        out->count++;
    }
}

static unsigned part_hash(const WireShop *part)
{
    const uint8_t *bytes = (const uint8_t *)part->rows;
    unsigned hash = 2166136261u;
    size_t i;

    for (i = 0; i < (size_t)part->count * sizeof part->rows[0]; i++)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

/* A client keeps one shop for each part, and it does not use the changes of another shop. So a part with no change needs a packet only when the
 * client has old changes of the same shop. */
static void show_player(int player)
{
    const int shop = sr_players[player].menu_building;
    const Shop *s = shop_catalog_entry(&catalog, shop);
    int part;

    for (part = 0; s != NULL && part * WIRE_SHOP_PART_ROWS < s->row_count; part++) {
        Held *have = &held[player][part];
        WireShop shown;
        unsigned hash;

        read_part(player, shop, part, &shown);
        hash = part_hash(&shown);
        if (have->shop == shop ? have->hash == hash : shown.count == 0)
            continue;
        if (!actions_show_shop(player, &shown))
            return;
        have->shop = (unsigned short)shop;
        have->hash = hash;
    }
}

static void new_round(void)
{
    int number;

    memset(purchases, 0, sizeof purchases);
    for (number = 1; number <= catalog.count; number++)
        fill_stock(number);
}

void shops_tick(void)
{
    int i;

    now++;
    if (!sr_server || catalog.count == 0)
        return;
    if (last_round != sr_game.round_number)
        new_round();
    last_round = sr_game.round_number;
    for (i = 1; i <= catalog.count; i++)
        if (states[i - 1].restock_at != 0 && states[i - 1].restock_at <= now)
            fill_stock(i);
    for (i = 0; i < PLAYERS; i++) {
        /* Another player can have the place of one that left. */
        if (sr_players[i].active == 0 || sr_players[i].account != held_account[i]) {
            memset(held[i], 0, sizeof held[i]);
            held_account[i] = sr_players[i].account;
        }
        if (sr_players[i].active != 0 && sr_players[i].menu == MENU_SHOP && (now + (unsigned)i) % SHOW_STEP == 0)
            show_player(i);
    }
}
