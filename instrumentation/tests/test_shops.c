/* The shops of the mods in the game (src/game/shops.h): the place, a purchase, a sale, the stock, the limits, and what goes to the player. The world
 * has no map, so the test tells the buildings itself, and a vehicle finds no ground. */
#include <direct.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "actions.h"
#include "assets.h"
#include "bullets.h"
#include "effect_mods.h"
#include "gun_rules.h"
#include "humans.h"
#include "item_mods.h"
#include "items.h"
#include "logic.h"
#include "map_places.h"
#include "object_types.h"
#include "objects.h"
#include "prop_mods.h"
#include "shops.h"
#include "sr_os.h"
#include "statuses.h"
#include "vehicle_mods.h"
#include "wire.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

#define THING "mass=1\nsize=0.2,0.2,0.2\n"
#define CELL 4.0f
#define FLOOR 25.0f

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

/* ---- the output ---- */

static int messages, warnings, packets, modded = 1, packet_fails;
static char last_warning[MESSAGE_SIZE];
static WireShop shown[WIRE_SHOP_PARTS];

static void show_message(int player, const char *text)
{
    (void)player;
    (void)text;
    messages++;
}

static void take_warning(const char *text)
{
    warnings++;
    snprintf(last_warning, sizeof last_warning, "%s", text);
}

static int show_shop(int player, const WireShop *shop)
{
    uint8_t packet[WIRE_PACKET_MAX];

    (void)player;
    packets++;
    check("the packet has a good form", wire_shop_write(packet, sizeof packet, shop) > 0);
    if (packet_fails)
        return 0;
    shown[shop->part] = *shop;
    return 1;
}

static int has_records(int player)
{
    return player == 0 && modded;
}

/* ---- the mod and the scene ---- */

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

static void add_building(const char *file, const char *label, int x, int z, int turns, const BuildingAnchor *anchors, int count)
{
    const MapBuilding building = {file, label, "", x, z, turns % 2 != 0 ? 3 : 5, turns % 2 != 0 ? 5 : 3, 1, turns, anchors, count, NULL, -1, NULL, 0, 0};

    map_places_add(&building);
}

static void load(const char *text)
{
    const char *ids[1] = {"act"};
    static const BuildingAnchor counter = {"counter", 0, {0.5f, 0.25f, 1.5f}, 0}; /* in cells */

    write_file("overrosa/mods/act/content/all.ini", text);
    asset_mods_set(ids, 1);
    item_mods_reload();
    vehicle_mods_reload();
    effect_mods_reload();
    map_places_clear();
    map_places_reload();
    actions_reload();
    add_building("bar1", "", 10, 10, 0, NULL, 0);
    add_building("bar1", "", 30, 10, 0, NULL, 0);
    add_building("gunstore", "guns", 50, 10, 0, NULL, 0);
    add_building("diner", "restaurant", 70, 10, 1, &counter, 1);
    warnings = packets = messages = 0;
    memset(shown, 0, sizeof shown);
    shops_reload();
    for (int i = 0; i < shops_catalog()->issue_count; i++) {
        printf("FAIL: %s\n", shops_catalog()->issues[i]);
        failures++;
    }
}

static void stand(float x, float z)
{
    sr_humans[0].pos = (vec3){x, FLOOR, z};
}

/* The middle of a building of the first row. */
static void go_in(int cell_x)
{
    stand(((float)cell_x + 1.5f) * CELL, 11.5f * CELL);
}

static void ticks(int count)
{
    int i;

    for (i = 0; i < count; i++) {
        logic_player(0);
        logic_playeractions(0);
        actions_tick();
        shops_tick();
        sr_data_numofevents = 0;
    }
}

static void start(void)
{
    memset(sr_players, 0, sizeof(Player) * 2);
    memset(sr_items, 0, sizeof(Item) * SR_ITEM_CAPACITY);
    memset(sr_humans, 0, sizeof(Human) * 2);
    sr_players[0].active = 1;
    sr_players[0].money = 1000;
    sr_players[0].account = 3;
    sr_players[0].team = -1;
    sr_humans[0].active = 1;
    sr_humans[0].health = 100;
    sr_humans[0].vehicle_id = -1;
    sr_players[0].human_id = 0;
    go_in(10);
    ticks(8);
}

static void press(int shop, int row)
{
    Player *p = &sr_players[0];

    p->actions[p->num_actions] = (PlayerAction){0};
    p->actions[p->num_actions].arg_a = MENU_SHOP;
    p->actions[p->num_actions].arg_b = SHOP_ACTION(shop, row);
    p->num_actions = (p->num_actions + 1) & 63;
    ticks(1);
}

static int carried(const char *name)
{
    const int type = item_mods_find("act", name);
    int i, count = 0;

    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        count += sr_items[i].active != 0 && sr_items[i].type == type && sr_items[i].parent_human == 0;
    return count;
}

/* ---- the tests ---- */

static void test_places(void)
{
    load("[soda]\ntype=item\n" THING "[a]\ntype=shop\nlocation=overrosa:bar1@30,10\nbuy_list=soda\n[b]\ntype=shop\nlocation=restaurant.counter\nbuy_list=soda\n"
         "[c]\ntype=shop\nlocation=overrosa:guns\nbuy_list=soda\n[d]\ntype=shop\nlocation=nowhere, restaurant.door\nbuy_list=soda\n");
    check("the console tells of a shop with no place", warnings == 1 && strcmp(last_warning, "act: [d] location: no such place on this map, the shop does not open") == 0);
    check("the places", shops_place_count(1) == 1 && shops_place_count(2) == 1 && shops_place_count(3) == 1 && shops_place_count(4) == 0);
    start();
    check("another building of the same file has no shop", sr_players[0].menu == 0);
    go_in(30);
    ticks(8);
    check("the building at the place has it", sr_players[0].menu == MENU_SHOP && sr_players[0].menu_building == 1);
    go_in(50);
    ticks(8);
    check("the shop changes with the building", sr_players[0].menu == MENU_SHOP && sr_players[0].menu_building == 3);
    /* The point 2, 6 of a file of 5 by 3 cells with one turn: x is 12 - 6, and z is 2. */
    stand(70.0f * CELL + 6.0f, 10.0f * CELL + 2.0f);
    sr_humans[0].pos.y = 25.0f;
    ticks(8);
    check("a named point, after the turn of the building", sr_players[0].menu == MENU_SHOP && sr_players[0].menu_building == 2);
    stand(70.0f * CELL + 6.0f, 10.0f * CELL + 5.0f);
    ticks(8);
    check("away from the point the menu closes", sr_players[0].menu == 0);
    go_in(30);
    modded = 0;
    ticks(8);
    check("a client with no OverRosa gets no menu", sr_players[0].menu == 0);
    modded = 1;
    ticks(8);
    sr_humans[0].health = 0;
    ticks(8);
    check("a dead human has no shop", sr_players[0].menu == 0);
}

/* A shop at a prop opens near each prop of this type, and it follows a prop that moves. */
static void test_prop(void)
{
    static const vec3 rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const vec3 at = {900.0f, FLOOR + 1.0f, 900.0f}, still = {0.0f, 0.0f, 0.0f};
    int type, prop;

    load("[soda]\ntype=item\n" THING "[kiosk]\ntype=prop\nmass=300\nsize=2, 2, 1\nmodel=overrosa:key\nuse_distance=2\n"
         "[a]\ntype=shop\nlocation=kiosk\nbuy_list=soda\n");
    check("the prop is a place", warnings == 0 && shops_place_count(1) == 1);
    start();
    type = prop_catalog_find(prop_mods_catalog(), "act", "kiosk");
    prop = createobject(type, &at, &still, rot, 0);
    check("a prop of the test", type >= 0 && prop >= 0);
    stand(900.0f, 902.4f);
    ticks(8);
    check("near the prop the shop opens", sr_players[0].menu == MENU_SHOP && sr_players[0].menu_building == 1);
    stand(900.0f, 902.6f);
    ticks(8);
    check("away from the prop it closes", sr_players[0].menu == 0);
    if (prop >= 0)
        sr_objects[prop].pos.z += 1.0f;
    ticks(8);
    check("the shop follows the prop", sr_players[0].menu == MENU_SHOP);
    if (prop >= 0)
        sr_objects[prop].active = 0;
    ticks(8);
    check("with no prop it closes", sr_players[0].menu == 0);
}

static void test_trade(void)
{
    load("[soda]\ntype=item\nprice=10\n" THING "[rare]\ntype=item\nprice=100\n" THING "[bag]\ntype=item\ncontainer.slots=4\n" THING
         "[cart]\ntype=vehicle\nparent=overrosa:town\nprice=5\n"
         "[shop]\ntype=shop\nlocation=overrosa:bar1\nbuy_list=soda, rare, cart, heal, soda\nsell_list=soda, bag\nsell_price.bag=7\nstock.rare=1\nrestock_time=1s\n"
         "buy_action=thanks\nsell_action=thanks\n"
         "[heal]\ntype=action\ntitle=Heal\nprice=50\naction=heal\namount=40\n[thanks]\ntype=action\naction=message\nmessage=Thanks\n");
    start();
    check("the menu", sr_players[0].menu == MENU_SHOP && packets == 0);
    press(1, 0);
    check("a purchase", carried("soda") == 1 && sr_players[0].money == 990 && sr_players[0].num_purchases == 1 && messages == 1);
    press(1, 9);
    press(2, 0);
    press(1, 200);
    check("a wrong row or shop does nothing", sr_players[0].money == 990);
    press(1, 1);
    check("the last one of the stock", carried("rare") == 1 && sr_players[0].money == 890);
    press(1, 1);
    ticks(6);
    check("no more of it", sr_players[0].money == 890 && packets == 1 && shown[0].shop == 1 && shown[0].count == 1 && shown[0].rows[0].place == 1 &&
                               shown[0].rows[0].stock == 0 && shown[0].rows[0].price == 100);
    ticks(66);
    check("the restock", packets == 2 && shown[0].count == 0 && shops_row_state(1, 1)->left == 1);
    press(1, 2);
    check("a vehicle with no ground costs nothing", sr_players[0].money == 890 && sr_players[0].num_cars == 0);
    press(1, 3);
    check("an action that changes nothing costs nothing", sr_players[0].money == 890);
    sr_humans[0].health = 20;
    messages = 0;
    press(1, 3);
    check("an action", sr_players[0].money == 840 && sr_humans[0].health == 60 && messages == 1);
    press(1, 5);
    check("a sale for half of the price", carried("soda") == 0 && sr_players[0].money == 845);
    press(1, 5);
    check("a sale of nothing", sr_players[0].money == 845);
    sr_players[0].money = 9;
    press(1, 0);
    check("no money, no purchase", carried("soda") == 0 && sr_players[0].money == 9);
    sr_players[0].money = 1000;
    sr_players[0].num_purchases = 10;
    press(1, 0);
    ticks(6);
    check("the limit of the game", carried("soda") == 0 && shown[0].count == 3 && shown[0].rows[0].flags == WIRE_SHOP_LIMIT);
    press(1, 3);
    check("no limit for an action", sr_humans[0].health == 100);
    sr_players[0].num_purchases = 0;
    shops_row_state(1, 0)->price = 3;
    shops_row_state(1, 1)->flags = WIRE_SHOP_HIDDEN;
    shops_row_state(1, 3)->flags = WIRE_SHOP_BLOCKED;
    ticks(6);
    check("the changes of the server", shown[0].count == 3 && shown[0].rows[0].price == 3 && shown[0].rows[1].flags == WIRE_SHOP_HIDDEN &&
                                           shown[0].rows[2].flags == WIRE_SHOP_BLOCKED);
    press(1, 0);
    press(1, 1);
    check("the price of the server, and no hidden row", sr_players[0].money == 947 && carried("rare") == 1);
    packets = 0;
    ticks(60);
    check("no packet when nothing changes", packets == 0);
    go_in(70);
    ticks(8);
    press(1, 0);
    check("no purchase from away", sr_players[0].money == 947);
}

static void test_rules(void)
{
    load("[soda]\ntype=item\n" THING "[mark]\ntype=status\n"
         "[shop]\ntype=shop\nlocation=overrosa:bar1\nbuy_list=soda\nbuy_limit=2\nbuy_limit_time=2s\nopen_hours=8..12\ncondition=!status.mark\n");
    sr_game.gametype = 4;
    sr_data_game_world.clock = 10 * 216000;
    start();
    check("the shop is open", sr_players[0].menu == MENU_SHOP);
    packet_fails = 1;
    press(1, 0);
    press(1, 0);
    press(1, 0);
    check("the limit of a player", carried("soda") == 2);
    ticks(12);
    check("a packet that does not go out comes again", packets >= 2 && shown[0].count == 0);
    packet_fails = 0;
    ticks(6);
    check("the player sees the limit", shown[0].count == 1 && shown[0].rows[0].flags == WIRE_SHOP_LIMIT);
    shops_reset_purchases();
    press(1, 0);
    check("a limit with a time stays until its end", carried("soda") == 2);
    ticks(120);
    press(1, 0);
    check("after the time", carried("soda") == 3);
    sr_data_game_world.clock = 13 * 216000;
    ticks(8);
    check("the shop is closed", sr_players[0].menu == 0);
    sr_game.gametype = 0;
    ticks(8);
    check("a mode with no day has no hours", sr_players[0].menu == MENU_SHOP);
    human_status_add(0, 1, 0);
    ticks(8);
    check("the condition closes the shop", sr_players[0].menu == 0);
}

int main(void)
{
    static const ActionOutput output = {NULL, show_message, NULL, NULL, show_shop, NULL, NULL, NULL, has_records, take_warning};

    if (!sv_record_memory_init())
        return 1;
    x87_init();
    sr_server = 1;
    _mkdir("build");
    _mkdir("build/shops_test");
    if (_chdir("build/shops_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    _mkdir("overrosa/mods/act");
    _mkdir("overrosa/mods/act/content");
    write_file("overrosa/mods/act/mod.ini", "id=act\nname=Shops\nversion=1\nformat=2\nrequired=true\n");
    setupobjecttypes();
    setupbullettypes();
    setupitemtypes();
    actions_set_output(&output);
    test_places();
    test_prop();
    test_trade();
    test_rules();
    printf("shops: %d failures\n", failures);
    return failures != 0;
}
