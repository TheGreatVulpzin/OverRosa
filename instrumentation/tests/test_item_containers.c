/* The containers of the mods (src/game/item_containers.h): what goes in, what comes out, and what a player keeps. */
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
#include "item_mounts.h"
#include "logic.h"
#include "items.h"
#include "player.h"
#include "sr_os.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

#define LOAD_KEY 0x1000
#define OTHER_HAND 0x10

static int failures, checks;
static int bag, pouch, box, safe, holder, brick, long_one, wide, rifle, sight;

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
    "[bag]\ntype=item\n" THING "container.slots=3\ncontainer.max_mass=8\ncontainer.max_item_length=0.5\ncontainer.rejects=overrosa:bandage\n"
    "container.nesting=empty\n"
    "[pouch]\ntype=item\n" THING "container.slots=2\ncontainer.accepts=overrosa:ak47_magazine\ncontainer.condition=other.empty\n"
    "[box]\ntype=item\n" THING "container.slots=64\n"
    "[safe]\ntype=item\n" THING "container.slots=2\ncontainer.requires_open=true\ncontainer.locked=true\ncontainer.nesting=none\n"
    "store_action=lock_it\nopen_action=pay\nlocked_action=pay\n"
    "[holder]\ntype=item\n" THING "mount.top=0,1,0\nmount.top.accepts=sight\ncontainer.slots=7\ncontainer.condition=user.on_foot\n"
    "[brick]\ntype=item\nmass=3\nsize=0.1,0.1,0.1\nfits_in=pouch\n"
    "[long_one]\ntype=item\nmass=1\nsize=0.1,0.1,0.6\n"
    "[wide]\ntype=item\n" THING "slot_size=2\n"
    "[rifle]\ntype=item\n" THING "gun.bullet=overrosa:ak47_bullet\ngun.bullet_speed=10\nmount.sight=0,0.1,-0.2\nmount.sight.accepts=sight\n"
    "[sight]\ntype=item\n" THING
    "[lock_it]\ntype=action\naction=lock\n"
    "[pay]\ntype=action\naction=money\namount=5\n";

static int make(int type)
{
    static const vec3 rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const vec3 pos = {10.0f, 5.0f, 10.0f};

    return (int)createitem(type, &pos, NULL, rot);
}

static void clear(void)
{
    memset(sr_items, 0, sizeof sr_items[0] * 128);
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

static void test_rules(void)
{
    int b, i, one, two, list[64];

    clear();
    b = make(bag);
    one = make(ITEM_CASH);
    check("a bag takes a thing with no list", item_store(b, one) && sr_items[one].parent_item == b && sr_items[one].parent_slot == CONTAINER_SLOT &&
                                                  item_is_stored(&sr_items[one]) && !item_is_piece(&sr_items[one]));
    check("container.rejects", !item_store(b, make(ITEM_BANDAGE)));
    check("container.max_item_length", !item_store(b, make(long_one)));
    two = make(brick);
    check("under the weight", item_store(b, two) && item_contents_last(b) == two && item_contents_before(two) == one);
    check("the weight of all the things counts", item_whole_mass(b) > 4.09f && item_whole_mass(b) < 4.11f);
    check("the things have a weight together", item_store(b, make(brick)) && item_is_full(b));
    check("no slot is free", !item_store(b, make(ITEM_CASH)));
    check("a thing comes out", item_retrieve(one, -1, 0) && sr_items[one].parent_item == -1 && item_contents_before(two) == -1 && item_contents_last(b) != two);
    check("too heavy", !item_store(b, make(brick)));
    check("the light thing goes in again, as the last one", item_store(b, one) && item_contents_last(b) == one);
    check("an item in a container goes in no other one", !item_store(make(box), one));

    clear();
    b = make(bag);
    check("slot_size", item_store(b, make(wide)) && !item_store(b, make(wide)) && item_store(b, make(ITEM_CASH)));

    clear();
    b = make(pouch);
    one = make(ITEM_AK47_MAGAZINE);
    check("container.condition says no to a full magazine", !item_store(b, one));
    sr_items[one].ammo = 0;
    check("and yes to an empty one", item_store(b, one));
    check("container.accepts", !item_store(b, make(ITEM_CASH)));
    check("fits_in goes past container.accepts", item_store(b, make(brick)));

    clear();
    b = make(box);
    for (i = 0; i < 64; i++)
        check("64 things", item_store(b, make(ITEM_CASH)));
    check("and no other one", !item_store(b, make(ITEM_CASH)) && item_container_hud(b) == 64 && sr_items[b].num_children == 0);
    check("the list of the screen has the order", item_contents_list(b, list, 64) == 64 && list[0] == 1 && list[63] == 64 && item_contents_list(b, list, 5) == 5);
    for (i = 0; i < 40; i++)
        itemsimulation();
    check("the things follow the box", sr_items[1].parent_item == b && sr_items[1].pos.x == sr_items[b].pos.x);
    deleteitem(b);
    for (i = 1, one = 0; i <= 64; i++)
        one += sr_items[i].active != 0 && sr_items[i].parent_item == -1;
    check("each thing of a box that goes away stays", one == 64);
}

static void test_nesting(void)
{
    int boxes[6], i, b, other;

    clear();
    for (i = 0; i < 6; i++)
        boxes[i] = make(box);
    check("not in itself", !item_store(boxes[0], boxes[0]));
    check("two boxes", item_store(boxes[0], boxes[1]));
    check("no circle", !item_store(boxes[1], boxes[0]));
    check("three and four", item_store(boxes[1], boxes[2]) && item_store(boxes[2], boxes[3]));
    check("no fifth level", !item_store(boxes[3], boxes[4]));
    check("a thing goes in the last one", item_store(boxes[3], make(ITEM_CASH)));
    check("a box with a box counts both", item_store(boxes[4], boxes[5]) && !item_store(boxes[2], boxes[4]) && item_store(boxes[1], boxes[4]));
    check("the weight goes through the levels", item_whole_mass(boxes[0]) > 6.09f && item_whole_mass(boxes[0]) < 6.11f);
    check("a box with a box in it is not empty", !item_is_empty(boxes[4]) && item_is_empty(boxes[5]));

    clear();
    b = make(box);
    other = make(bag);
    check("container.nesting=empty", item_store(b, other) && item_store(other, make(ITEM_CASH)));
    item_retrieve(other, -1, 0);
    check("a bag with a thing stays out", !item_store(b, other));
    check("container.nesting=none", !item_store(b, make(safe)));
}

static void test_state(void)
{
    int s, one, two;

    clear();
    s = make(safe);
    one = make(ITEM_CASH);
    check("a safe starts locked and closed", item_container_is_locked(s) && !item_container_is_open(&sr_items[s]));
    check("a locked safe does not open", !item_container_open(s, 1) && item_container_use(s) && !item_container_is_open(&sr_items[s]));
    check("the display knows the lock", item_container_hud(s) == CONTAINER_HUD_LOCKED);
    itemlogic();
    check("the lock goes away", item_container_lock(s, 0) && !item_container_lock(s, 0));
    check("a closed safe takes nothing", !item_store(s, one));
    check("the use key opens it", item_container_use(s) && item_container_is_open(&sr_items[s]) && item_store(s, one));
    check("the info of the item has two bits", (sr_items[s].phone_line & ~3) == 0);
    two = make(ITEM_CASH);
    check("the use key closes it", item_container_use(s) && !item_container_is_open(&sr_items[s]) && !item_retrieve(one, -1, 0) && !item_store(s, two));
    item_container_open(s, 1);
    check("a lock closes it", item_container_lock(s, 1) && !item_container_is_open(&sr_items[s]));
    check("a bag has no lid", !item_container_use(make(bag)) && !item_container_open(make(bag), 1));
    deleteitem(s);
    check("the things of a safe that goes away stay", sr_items[one].active != 0 && sr_items[one].parent_item == -1);
    s = make(safe);
    check("a new item in the same place starts again", item_container_is_locked(s) && !item_container_is_open(&sr_items[s]));

    clear();
    s = make(safe);
    linkitem((uint32_t)s, 0xffffffffu, 0, 0);
    itemlogic();
    check("locked_action", !sr_players[0].money && item_container_use(s) && (itemlogic(), sr_players[0].money == 5));
    check("a thing for a locked safe is a try too", !item_store(s, make(ITEM_CASH)) && (itemlogic(), sr_players[0].money == 10));
    item_container_lock(s, 0);
    item_container_open(s, 1);
    itemlogic();
    check("open_action", sr_players[0].money == 15);
    item_store(s, make(ITEM_CASH));
    itemlogic();
    check("store_action with action=lock", item_container_is_locked(s) && !item_container_is_open(&sr_items[s]));
}

/* A loose item goes away after a time. */
static void test_life(void)
{
    int h, other, i, life;

    clear();
    h = make(holder);
    other = make(holder);
    item_attach(h, make(sight), -1);
    item_attach(other, make(sight), -1);
    /* The condition of this container needs a player. */
    linkitem((uint32_t)other, 0xffffffffu, 0, 0);
    check("a thing goes in", item_store(other, make(ITEM_BANDAGE)));
    linkitem((uint32_t)other, 0xffffffffu, -1, 0);
    itemlogic();
    life = sr_items[other].time_to_live;
    for (i = 0; i < 100; i++)
        itemlogic();
    check("a container with a thing stays, and one with only a piece does not", sr_items[other].time_to_live == life && sr_items[h].time_to_live < life - 90);
}

static void press_load(void)
{
    sr_humans[0].input_buttons = LOAD_KEY | OTHER_HAND;
    human_itemsimulation(0);
    sr_humans[0].input_buttons = 0;
    sr_humans[0].reload_timer = 0;
    human_itemsimulation(0);
}

static void test_keys(void)
{
    int h, one, two, piece;

    clear();
    h = make(holder);
    one = make(ITEM_CASH);
    two = make(ITEM_BANDAGE);
    piece = make(sight);
    linkitem((uint32_t)h, 0xffffffffu, 0, 0);
    linkitem((uint32_t)one, 0xffffffffu, 0, 1);
    sr_humans[0].vehicle_id = 3;
    check("the condition knows the player", !item_store(h, one));
    sr_humans[0].vehicle_id = -1;
    press_load();
    check("the load key stores", sr_items[one].parent_item == h && sr_items[one].parent_human == -1 && in_hand(1) == -1);
    linkitem((uint32_t)piece, 0xffffffffu, 0, 1);
    press_load();
    check("a piece goes on its mount", sr_items[piece].parent_slot == 1 && item_is_piece(&sr_items[piece]));
    linkitem((uint32_t)two, 0xffffffffu, 0, 1);
    press_load();
    check("a second thing", item_contents_last(h) == two && sr_items[h].num_children == 1);
    press_load();
    check("the last one comes out first", in_hand(1) == two && sr_items[two].parent_item == -1);
    deleteitem(two);
    press_load();
    check("then the first thing", in_hand(1) == one && item_contents_last(h) == -1);
    deleteitem(one);
    press_load();
    check("then the piece", in_hand(1) == piece && sr_items[h].num_children == 0);
    deleteitem(piece);

    one = make(ITEM_CASH);
    two = make(ITEM_BANDAGE);
    item_store(h, one);
    item_store(h, two);
    human_take_stored(0, h, make(ITEM_CASH));
    human_take_stored(0, h, -1);
    human_take_stored(0, h, 65535);
    check("a wrong choice does nothing", in_hand(1) == -1 && item_contents_last(h) == two);
    sr_players[0].actions[0].kind = 2;
    sr_players[0].actions[0].arg_a = h;
    sr_players[0].actions[0].arg_b = one;
    sr_players[0].action_tail = 0;
    sr_players[0].num_actions = 1;
    logic_playeractions(0);
    check("the player chooses the first thing", in_hand(1) == one && item_contents_last(h) == two && item_contents_before(two) == -1);

    /* The same press reaches the load key of the hand with the container. */
    clear();
    h = make(bag);
    one = make(bag);
    item_store(h, one);
    linkitem((uint32_t)h, 0xffffffffu, 0, 0);
    human_take_stored(0, h, one);
    sr_humans[0].input_buttons = LOAD_KEY;
    human_itemsimulation(0);
    sr_humans[0].input_buttons = 0;
    check("one press does not put the bag into the bag that came out", in_hand(0) == h && in_hand(1) == one && sr_items[h].parent_item == -1);

    /* The briefcase of the game has no record of a mod. */
    clear();
    h = make(ITEM_OPEN_BRIEFCASE);
    one = make(ITEM_CASH);
    linkitem((uint32_t)h, 0xffffffffu, 0, 0);
    linkitem((uint32_t)one, 0xffffffffu, 0, 1);
    press_load();
    check("the briefcase works as before", !item_is_container(ITEM_OPEN_BRIEFCASE) && sr_items[one].parent_item == h && sr_items[one].parent_slot == 0);
    press_load();
    check("and gives back", in_hand(1) == one);
}

static void test_saved(void)
{
    int b, gun, inner, s, i, list[64], found = -1;

    clear();
    b = make(box);
    gun = make(rifle);
    inner = make(box);
    s = make(safe);
    item_attach(gun, make(sight), -1);
    sr_items[gun].ammo = 1;
    item_store(b, gun);
    item_store(inner, make(brick));
    item_store(b, inner);
    item_store(b, make(ITEM_CASH));
    linkitem((uint32_t)b, 0xffffffffu, 0, 0);
    item_container_lock(s, 0);
    linkitem((uint32_t)s, 0xffffffffu, 0, 1);
    player_saveinventory(0);
    memset(sr_items, 0, sizeof sr_items[0] * 128);
    memset(sr_humans[0].inventory, 0, sizeof sr_humans[0].inventory);
    player_loadinventory(0);
    b = in_hand(0);
    s = in_hand(1);
    if (b == -1 || s == -1) {
        check("the containers come back", 0);
        return;
    }
    check("the box has its things, and the cash stays behind", sr_items[b].type == box && item_contents_list(b, list, 64) == 2);
    check("the safe is not locked now", !item_container_is_locked(s));
    for (i = 0; i < 2; i++) {
        const Item *it = &sr_items[list[i]];

        if (it->type == rifle)
            check("a gun with its round and its sight", it->ammo == 1 && it->num_children == 1 && sr_items[it->children[0]].type == sight && i == 0);
        else
            found = it->type == box && item_contents_last(list[i]) != -1 && sr_items[item_contents_last(list[i])].type == brick;
    }
    check("the box in the box has its thing", found == 1);
}

static int find(const char *name)
{
    const int type = item_mods_find("boxes", name);

    if (type < 0) {
        printf("FAIL: %s is not there: %s\n", name, item_mods_catalog()->issue_count > 0 ? item_mods_catalog()->issues[0] : "no reason");
        failures++;
    }
    return type;
}

int main(void)
{
    const char *ids[1] = {"boxes"};

    if (!sv_record_memory_init())
        return 1;
    x87_init();
    setupbody();
    sr_server = 1;
    os_srand(1);
    setupbullettypes();
    setupitemtypes();
    _mkdir("build");
    _mkdir("build/item_containers_test");
    if (_chdir("build/item_containers_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    _mkdir("overrosa/mods/boxes");
    _mkdir("overrosa/mods/boxes/content");
    write_file("overrosa/mods/boxes/mod.ini", "id=boxes\nname=Boxes\nversion=1\nformat=2\nrequired=true\n");
    write_file("overrosa/mods/boxes/content/all.ini", content);
    check("the mod loads", asset_mods_set(ids, 1) == 1);
    item_mods_reload();
    effect_mods_reload();
    actions_reload();
    bag = find("bag");
    pouch = find("pouch");
    box = find("box");
    safe = find("safe");
    holder = find("holder");
    brick = find("brick");
    long_one = find("long_one");
    wide = find("wide");
    rifle = find("rifle");
    sight = find("sight");
    if (failures > 0)
        return 1;
    test_rules();
    test_nesting();
    test_state();
    test_life();
    test_keys();
    test_saved();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
