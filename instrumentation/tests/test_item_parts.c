/* The phone, the key and the money of the mods (src/game/item_parts.h). */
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
#include "events.h"
#include "humans.h"
#include "item_containers.h"
#include "item_mods.h"
#include "item_parts.h"
#include "logic.h"
#include "items.h"
#include "object_types.h"
#include "sr_os.h"
#include "vehicle_mods.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

#define USE_KEY 0x1
#define LOAD_KEY 0x1000
#define OTHER_HAND 0x10
#define BANK_MENU 12
#define BANK_DEPOSIT 7

static int failures, checks;
static int bell, radio, office, coin, medal, chest, chest_key, garage_key, any_key, car, copy;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

#define THING "mass=1\nsize=0.1,0.1,0.1\n"

static const char content[] =
    "[radio]\ntype=item\n" THING "phone.number=0\n"
    "[office]\ntype=item\n" THING "phone.number=4821\n"
    "[coin]\ntype=item\n" THING "money.value=50\nmoney.max_stack_size=10\n"
    "[medal]\ntype=item\n" THING "money.value=700\n"
    "[chest]\ntype=item\n" THING "container.slots=2\ncontainer.requires_open=true\ncontainer.locked=true\n"
    "[chest_key]\ntype=item\n" THING "key.unlocks=chest\n"
    "[garage_key]\ntype=item\n" THING "key.unlocks=#garage, chest\n"
    "[any_key]\ntype=item\nparent=overrosa:key\nkey.unlocks+=chest\n"
    "[copy]\ntype=item\nparent=overrosa:cell_phone\n"
    "[bell]\ntype=item\n" THING "phone.number=7000\nring_action=pay\nring_effect=none\ndial_action=pay\n"
    "[pay]\ntype=action\naction=money\namount=5\n"
    "[racer]\ntype=vehicle\nparent=overrosa:turbo\ntags=garage\n";

static const vec3 frame[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};

static int make(int type)
{
    const vec3 pos = {10.0f, 5.0f, 10.0f};

    return (int)createitem(type, &pos, NULL, frame);
}

static int make_in_hand(int type, int hand)
{
    const int item = make(type);

    linkitem((uint32_t)item, UINT32_MAX, 0, hand);
    return item;
}

static void clear(void)
{
    memset(sr_items, 0, sizeof sr_items[0] * 128);
    memset(sr_objects, 0, sizeof sr_objects[0] * 4);
    memset(&sr_humans[0], 0, sizeof sr_humans[0]);
    memset(&sr_players[0], 0, sizeof sr_players[0]);
    sr_players[0].active = 1;
    sr_players[0].human_id = 0;
    sr_humans[0].active = 1;
    sr_humans[0].health = 100;
    sr_humans[0].player_id = 0;
    sr_humans[0].vehicle_id = -1;
    sr_game.state = 2;
}

static int in_hand(int hand)
{
    return sr_humans[0].inventory[hand].count == 1 ? sr_humans[0].inventory[hand].items[0] : -1;
}

static void press(unsigned buttons)
{
    sr_humans[0].input_buttons_prev = 0;
    sr_humans[0].input_buttons = buttons;
    human_itemsimulation(0);
    itemlogic();
    sr_humans[0].input_buttons_prev = buttons;
    sr_humans[0].input_buttons = 0;
    sr_humans[0].reload_timer = 0;
    human_itemsimulation(0);
    itemlogic();
}

static void player_does(int kind, int a, int b)
{
    sr_players[0].actions[0].kind = kind;
    sr_players[0].actions[0].arg_a = a;
    sr_players[0].actions[0].arg_b = b;
    sr_players[0].action_tail = 0;
    sr_players[0].num_actions = 1;
    logic_playeractions(0);
}

static void dial(int phone, int number)
{
    int place;

    press(USE_KEY);
    for (place = 1000; place > 0; place /= 10)
        player_does(2, phone, number / place % 10);
    itemlogic();
}

static void test_phone(void)
{
    int a, b, c, game, i, same = 0;

    clear();
    a = make_in_hand(radio, 0);
    b = make(radio);
    c = make(office);
    game = make(ITEM_CELL_PHONE);
    check("each phone has a number", item_is_phone(radio) && item_is_phone(ITEM_CELL_PHONE) && !item_is_phone(coin) && !item_is_phone(-1));
    check("a number of its own", sr_items[a].phone_id >= 1000 && sr_items[a].phone_id <= 9999 && sr_items[a].phone_id != sr_items[b].phone_id);
    check("phone.number", sr_items[c].phone_id == 4821);
    check("a copy of the phone of the game is a phone", item_is_phone(copy) && sr_items[make(copy)].phone_id >= 1000);
    itemlogic();
    check("an idle phone shows its number", sr_items[a].info == sr_items[a].phone_id && sr_items[c].info == 4821);
    check("a phone of the game does not", sr_items[game].info == 0 && sr_items[game].phone_id == 0);

    dial(a, 4821);
    check("it calls the number", sr_items[a].call_state == 2 && sr_items[a].linked_item == c && sr_items[c].call_state == 2 && sr_items[c].info == sr_items[a].phone_id);
    linkitem((uint32_t)a, UINT32_MAX, 0, 1);
    linkitem((uint32_t)c, UINT32_MAX, 0, 0);
    press(USE_KEY);
    check("the use key answers", sr_items[a].call_state == 3 && sr_items[c].call_state == 3 && sr_items[c].linked_item == a);
    press(USE_KEY);
    check("the same key ends it, and the number comes back", sr_items[a].call_state == 0 && sr_items[c].call_state == 0 && sr_items[a].info == sr_items[a].phone_id);

    clear();
    a = make_in_hand(radio, 0);
    game = make(ITEM_CELL_PHONE);
    sr_items[game].phone_id = 1111;
    dial(a, 1111);
    check("a phone of a mod calls a phone of the game", sr_items[game].call_state == 2 && sr_items[a].linked_item == game);
    for (i = 0; i < 100; i++)
        same += sr_items[make(radio)].phone_id % 1111 == 0;
    check("no phone gets a number of a team", same == 0);
}

static void test_phone_events(void)
{
    int a, b, i;

    clear();
    a = make_in_hand(bell, 0);
    b = make(office);
    press(USE_KEY);
    for (i = 0; i < 3; i++) {
        player_does(2, a, 1);
        itemlogic();
    }
    check("the event dial, one time for each digit", sr_players[0].money == 15);

    clear();
    a = make_in_hand(bell, 1);
    b = make_in_hand(office, 0);
    dial(b, 7000);
    /* A ring each 128 ticks. The phone that rings can get the event one tick later. */
    for (i = 0; i < 260; i++) {
        sr_game_ticks++;
        itemlogic();
    }
    check("the event ring, one time for each ring", sr_items[a].call_state == 2 && sr_players[0].money == 10);
    check("the caller has no ring", actions_item_shows(a, EVENT_RING) && !actions_item_shows(b, EVENT_RING) && !actions_item_shows(a, EVENT_DIAL));
    check("item_key_fits", item_key_fits(chest_key, chest) && !item_key_fits(chest, chest_key) && !item_key_fits(chest_key, coin) && !item_key_fits(coin, chest));
}

static void test_key(void)
{
    int k, c;

    clear();
    c = make_in_hand(chest, 0);
    k = make_in_hand(chest_key, 1);
    press(USE_KEY | OTHER_HAND);
    check("the key unlocks the chest", !item_container_is_locked(c) && !item_container_is_open(&sr_items[c]));
    press(USE_KEY);
    check("and then it opens", item_container_is_open(&sr_items[c]));
    press(USE_KEY);
    press(USE_KEY | OTHER_HAND);
    check("the key locks it again", item_container_is_locked(c));
    sr_items[k].type = coin;
    press(USE_KEY | OTHER_HAND);
    check("another thing does not", item_container_is_locked(c));
    sr_items[k].type = any_key;
    press(USE_KEY | OTHER_HAND);
    check("a copy of the key of the game with one more name", !item_container_is_locked(c) && item_key_owns(any_key) && !item_key_owns(chest_key));

    clear();
    sr_objects[1].active = 1;
    sr_objects[1].type = car;
    k = make(ITEM_KEY);
    sr_items[k].vehicle_id = 1;
    itemlogic();
    check("a car with its key away", sr_objects[1].key_away == 1);
    make_in_hand(garage_key, 0);
    itemlogic();
    check("a key in the hand is not enough", sr_objects[1].key_away == 1);
    sr_humans[0].vehicle_id = 1;
    itemlogic();
    check("the driver has a key for this type of car", sr_objects[1].key_away == 0);
    sr_objects[1].type = 0;
    itemlogic();
    check("and not for another type", sr_objects[1].key_away == 1);
    linkitem((uint32_t)k, UINT32_MAX, 0, 1);
    itemlogic();
    check("the key of the car works as before", sr_objects[1].key_away == 0);
    sr_objects[1].time_to_live = 100;
    deleteitem(k);
    check("the car goes with its key", sr_objects[1].time_to_live == 0);
}

static void test_money(void)
{
    int a, b, i;

    clear();
    a = make_in_hand(coin, 0);
    check("a new stack has one piece", item_is_money(coin) && sr_items[a].ammo == 1 && item_money_value(a) == 50 && item_money_most(coin) == 10);
    press(LOAD_KEY);
    check("one piece does not split", in_hand(0) == a && in_hand(1) == -1);
    sr_items[a].ammo = 5;
    press(LOAD_KEY);
    b = in_hand(1);
    check("the load key gives one piece to the empty hand", b != -1 && sr_items[a].ammo == 4 && sr_items[b].ammo == 1);
    press(LOAD_KEY);
    check("and one more to the stack there", sr_items[a].ammo == 3 && sr_items[b].ammo == 2);
    press(LOAD_KEY | OTHER_HAND);
    check("the other hand gives all of it", in_hand(1) == -1 && sr_items[a].ammo == 5 && sr_items[b].active == 0);
    b = make_in_hand(coin, 1);
    sr_items[b].ammo = 9;
    press(LOAD_KEY | OTHER_HAND);
    check("a stack is full", sr_items[a].ammo == 10 && sr_items[b].ammo == 4);
    press(LOAD_KEY);
    press(LOAD_KEY | OTHER_HAND);
    check("the number of pieces stays the same", sr_items[a].ammo + sr_items[b].ammo == 14 && sr_items[a].ammo == 10);
    sr_items[b].type = medal;
    press(LOAD_KEY);
    check("two kinds of money do not mix", sr_items[a].ammo == 10 && item_money_value(b) == 2800);

    clear();
    a = make_in_hand(coin, 0);
    sr_items[a].ammo = 7;
    sr_players[0].money = 100;
    sr_players[0].menu = BANK_MENU;
    player_does(0, BANK_MENU, BANK_DEPOSIT);
    itemtimetolive();
    check("the bank takes the stack", sr_players[0].money == 450 && sr_items[a].active == 0);

    a = make(coin);
    b = make(chest);
    for (i = 0; i < 50; i++)
        itemlogic();
    check("money on the ground stays", sr_items[a].time_to_live > sr_items[b].time_to_live);
}

static int find(const char *name)
{
    const int type = item_mods_find("parts", name);

    if (type < 0) {
        printf("FAIL: %s is not there: %s\n", name, item_mods_catalog()->issue_count > 0 ? item_mods_catalog()->issues[0] : "no reason");
        failures++;
    }
    return type;
}

int main(void)
{
    const char *ids[1] = {"parts"};

    if (!sv_record_memory_init())
        return 1;
    x87_init();
    setupbody();
    sr_server = 1;
    os_srand(1);
    setupbullettypes();
    setupitemtypes();
    setupobjecttypes();
    _mkdir("build");
    _mkdir("build/item_parts_test");
    if (_chdir("build/item_parts_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    _mkdir("overrosa/mods/parts");
    _mkdir("overrosa/mods/parts/content");
    write_file("overrosa/mods/parts/mod.ini", "id=parts\nname=Parts\nversion=1\nformat=2\nrequired=true\n");
    write_file("overrosa/mods/parts/content/all.ini", content);
    check("the mod loads", asset_mods_set(ids, 1) == 1);
    item_mods_reload();
    vehicle_mods_reload();
    effect_mods_reload();
    actions_reload();
    bell = find("bell");
    radio = find("radio");
    office = find("office");
    coin = find("coin");
    medal = find("medal");
    chest = find("chest");
    chest_key = find("chest_key");
    garage_key = find("garage_key");
    any_key = find("any_key");
    copy = find("copy");
    car = vehicle_mods_find("parts", "racer");
    check("the car is there", car >= 0);
    if (failures > 0)
        return 1;
    test_phone();
    test_phone_events();
    test_key();
    test_money();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
