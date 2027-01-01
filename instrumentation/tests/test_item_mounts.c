/* The mounts of an item (src/game/item_mounts.h) and what a piece changes in a gun (src/game/attachments.h). */
#include <direct.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "actions.h"
#include "assets.h"
#include "attachments.h"
#include "bullets.h"
#include "effect_mods.h"
#include "events.h"
#include "humans.h"
#include "item_mods.h"
#include "item_mounts.h"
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
static int rifle, sight, barrel, grip, toy, fixed;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

static int near_to(double a, double b)
{
    return fabs(a - b) < 0.0002;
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
#define GUN THING "gun.bullet=overrosa:ak47_bullet\ngun.bullet_speed=10\ngun.spread=0.01\ngun.recoil=2\n"

static const char content[] =
    "[rifle]\ntype=item\n" GUN "point.muzzle=0,0,-0.5\nfire_effect=overrosa:smoke\n"
    "mount.sight=0,0.1,-0.2\nmount.sight.accepts=sight\nmount.barrel=0,0,-0.6\nmount.barrel.rotation=0,90,0\nmount.under=0,-0.1,0\n"
    "mount.under.accepts=barrel, grip\n"
    "[sight]\ntype=item\n" THING "attachment.gun.zoom=8\nattachment.gun.zoom_spread_scale=0.5\nattachment.gun.recoil+=1\n"
    "[barrel]\ntype=item\n" THING "fits_in=rifle, overrosa:ak47\nfits_mount=barrel\nattachment.gun.recoil*=0.5\nattachment.gun.spread*=0.5\n"
    "attachment.point.muzzle=0,0,-0.2\nattachment.fire_effect=overrosa:casing\n"
    "[grip]\ntype=item\n" THING "attachment.gun.recoil=4\n"
    "[toy]\ntype=item\n" THING "mount.top=0,1,0\nmount.top.accepts=toy, grip\n"
    "[fixed]\ntype=item\n" GUN "mount.sight=0,0.1,0\nmount.sight.item=sight\nmount.sight.locked=true\nmount.magazine.item=overrosa:ak47_magazine\n"
    "[ak]\ntype=patch\npatch=overrosa:ak47\nmount.barrel=0,0,-0.6\n";

static int make(int type)
{
    static const vec3 rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const vec3 pos = {10.0f, 5.0f, 10.0f};

    return (int)createitem(type, &pos, NULL, rot);
}

static void clear(void)
{
    memset(sr_items, 0, sizeof sr_items[0] * 64);
    memset(&sr_humans[0], 0, sizeof sr_humans[0]);
    sr_humans[0].active = 1;
    sr_humans[0].health = 100;
    sr_humans[0].player_id = -1;
    sr_humans[0].vehicle_id = -1;
    sr_game.state = 2;
}

static int count_items(void)
{
    int i, count = 0;

    for (i = 0; i < 64; i++)
        count += sr_items[i].active != 0;
    return count;
}

static void test_fit(void)
{
    int gun, a, b, on[MOUNTS_MAX];

    clear();
    check("the magazine is a mount that nobody writes", item_mount_count(rifle) == 4 && item_mount_find(rifle, "magazine") == 0);
    check("the other mounts follow in order", item_mount_find(rifle, "sight") == 1 && item_mount_find(rifle, "Barrel") == 2 && item_mount_find(rifle, "under") == 3);
    check("no such mount", item_mount_find(rifle, "stock") == -1 && item_mount_find(ITEM_M16, "sight") == -1);
    check("a type of the game has one mount", item_mount_count(ITEM_M16) == 1 && item_mount_find(ITEM_M16, "magazine") == 0);
    check("accepts decides", item_mount_takes(rifle, sight, 1) && !item_mount_takes(rifle, sight, 2) && !item_mount_takes(rifle, grip, 1));
    check("fits_in with fits_mount decides too", item_mount_takes(rifle, barrel, 2) && item_mount_takes(rifle, barrel, 3) && !item_mount_takes(rifle, barrel, 0));
    gun = make(rifle);
    a = make(barrel);
    b = make(barrel);
    check("the first free mount", item_mount_free(gun, a) == 2 && linkitem((uint32_t)gun, (uint32_t)a, -1, 0) && sr_items[a].parent_slot == 2);
    check("then the next one", linkitem((uint32_t)gun, (uint32_t)b, -1, 0) && sr_items[b].parent_slot == 3 && sr_items[gun].num_children == 2);
    check("no mount is free", item_mount_free(gun, make(barrel)) == -1);
    item_mounts_read(gun, on);
    check("the items on the mounts", on[0] == -1 && on[1] == -1 && on[2] == a && on[3] == b && item_magazine(&sr_items[gun]) == -1);
    item_removeitemlink((uint32_t)a, (uint32_t)gun);
    check("the other piece keeps its mount", sr_items[gun].num_children == 1 && sr_items[gun].children[0] == b && sr_items[b].parent_slot == 3);
}

static void test_no_piece_on_a_piece(void)
{
    int one, two, three;

    clear();
    one = make(toy);
    two = make(toy);
    three = make(grip);
    check("a toy takes a grip", linkitem((uint32_t)two, (uint32_t)three, -1, 0));
    check("an item with a piece is no piece", !linkitem((uint32_t)one, (uint32_t)two, -1, 0));
    item_removeitemlink((uint32_t)three, (uint32_t)two);
    check("an empty one is", linkitem((uint32_t)one, (uint32_t)two, -1, 0));
    check("a piece takes no piece", !linkitem((uint32_t)two, (uint32_t)three, -1, 0) && !item_attach(two, three, 1));
    check("an item does not go on itself", !item_attach(three, three, -1));
}

static void test_values(void)
{
    GunValues v;
    float room[3];
    const float *muzzle;
    int gun, other, a, b, c;

    clear();
    gun = make(rifle);
    other = make(rifle);
    gun_now(gun, &v);
    check("a gun with no piece has the values of its type", v.rules.recoil == 2.0f && v.rules.zoom == 2.0f && v.rules.zoom_overlay == -1 && near_to(v.spread, 0.1) &&
                                                               near_to(v.muzzle.z, -0.5));
    a = make(sight);
    b = make(barrel);
    c = make(grip);
    check("the pieces go on", item_attach(gun, a, -1) && item_attach(gun, b, -1) && item_attach(gun, c, -1));
    gun_now(gun, &v);
    check("= first, then *=, then +=", near_to(v.rules.recoil, 4.0 * 0.5 + 1.0));
    check("each piece changes its keys", v.rules.zoom == 8.0f && v.rules.zoom_spread_scale == 0.5f && near_to(v.spread, 0.05));
    check("the muzzle moves", near_to(v.muzzle.z, -0.7));
    muzzle = item_look_point(gun, "muzzle", room);
    check("the point of an effect moves too", muzzle != NULL && near_to(muzzle[2], -0.7));
    muzzle = item_look_point(gun, "sight", room);
    check("a mount is a point", muzzle != NULL && near_to(muzzle[1], 0.1) && item_look_point(gun, "nothing", room) == NULL);
    check("the effect of a piece", attachment_effect(gun, "fire") == EFFECT_BASE_FIRST + BASE_CASING && attachment_effect(gun, "load") == EFFECT_NOT_SET &&
                                       attachment_effect(other, "fire") == EFFECT_NOT_SET);
    gun_now(other, &v);
    check("the other gun of the type does not change", v.rules.recoil == 2.0f && v.rules.zoom == 2.0f);
    sr_server = 0;
    gun_now(gun, &v);
    check("a client gets the same values", near_to(v.rules.recoil, 3.0) && v.rules.zoom == 8.0f);
    sr_server = 1;
    item_detach(gun, 1, -1, 0);
    gun_now(gun, &v);
    check("the values come back", near_to(v.rules.recoil, 2.0) && v.rules.zoom == 2.0f);
}

/* A gun of the game with no values of a mod but the mount. */
static void test_game_gun(void)
{
    GunValues before, after;
    int gun, piece, magazine;

    clear();
    gun = make(ITEM_AK47);
    piece = make(barrel);
    magazine = make(ITEM_AK47_MAGAZINE);
    gun_now(gun, &before);
    check("a magazine and a piece go on a gun of the game", linkitem((uint32_t)gun, (uint32_t)piece, -1, 0) && linkitem((uint32_t)gun, (uint32_t)magazine, -1, 0));
    check("the magazine is found after a piece", item_magazine(&sr_items[gun]) == magazine && sr_items[magazine].parent_slot == 0);
    gun_now(gun, &after);
    check("only the keys of the piece change", near_to(after.rules.recoil, before.rules.recoil * 0.5) && near_to(after.spread, before.spread * 0.5) &&
                                                   after.bullet_speed == before.bullet_speed && after.fire_delay == before.fire_delay &&
                                                   after.bullet_type == before.bullet_type && after.rules.trigger_delay == before.rules.trigger_delay);
    linkitem((uint32_t)gun, 0xffffffffu, 0, 0);
    sr_items[gun].flags = 0;
    itemweaponsimulation(gun);
    check("the magazine feeds the gun", sr_items[gun].ammo == 1 && sr_items[magazine].ammo == sr_itemtypes[ITEM_AK47_MAGAZINE].ammo - 1);
}

static void test_place(void)
{
    static const vec3 turned[3] = {{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}};
    int gun, a, b;

    clear();
    gun = make(rifle);
    a = make(sight);
    b = make(barrel);
    item_attach(gun, a, -1);
    item_attach(gun, b, -1);
    memcpy(sr_items[gun].rot, turned, sizeof turned);
    check("a piece has a place", item_mount_place(&sr_items[a], &sr_items[gun]) && near_to(sr_items[a].pos.x, 9.8) && near_to(sr_items[a].pos.y, 5.1) &&
                                     near_to(sr_items[a].pos.z, 10.0) && memcmp(sr_items[a].rot, turned, sizeof turned) == 0);
    check("a piece turns on its mount", item_mount_place(&sr_items[b], &sr_items[gun]) && near_to(fabs(sr_items[b].rot[0].x), 1.0) &&
                                            near_to(sr_items[b].rot[1].y, 1.0) && near_to(fabs(sr_items[b].rot[2].z), 1.0));
    sr_items[a].parent_slot = 0;
    check("the game places a magazine with no mount of a mod", !item_mount_place(&sr_items[a], &sr_items[gun]));
}

static void press_load(void)
{
    sr_humans[0].input_buttons = LOAD_KEY | OTHER_HAND;
    human_itemsimulation(0);
    sr_humans[0].input_buttons = 0;
    sr_humans[0].reload_timer = 0;
    human_itemsimulation(0);
}

static void test_load_key(void)
{
    int gun, a, magazine, held;

    clear();
    gun = make(ITEM_AK47);
    a = make(barrel);
    magazine = make(ITEM_AK47_MAGAZINE);
    linkitem((uint32_t)gun, 0xffffffffu, 0, 0);
    linkitem((uint32_t)a, 0xffffffffu, 0, 1);
    press_load();
    check("the key puts a piece on", sr_items[a].parent_item == gun && sr_items[a].parent_human == -1 && sr_humans[0].inventory[1].count == 0);
    linkitem((uint32_t)magazine, 0xffffffffu, 0, 1);
    press_load();
    check("the key puts the magazine in", item_magazine(&sr_items[gun]) == magazine && sr_items[gun].num_children == 2);
    press_load();
    held = sr_humans[0].inventory[1].count == 1 ? sr_humans[0].inventory[1].items[0] : -1;
    check("the magazine comes out first", held == magazine && sr_items[gun].num_children == 1);
    if (held != -1)
        deleteitem(held);
    press_load();
    held = sr_humans[0].inventory[1].count == 1 ? sr_humans[0].inventory[1].items[0] : -1;
    check("then the piece", held == a && sr_items[gun].num_children == 0);
}

static void test_first_items(void)
{
    int gun, on[MOUNTS_MAX], held;

    clear();
    gun = make(fixed);
    item_mounts_read(gun, on);
    check("a new gun has its first items", sr_items[gun].num_children == 2 && on[0] != -1 && sr_items[on[0]].type == ITEM_AK47_MAGAZINE && on[1] != -1 &&
                                               sr_items[on[1]].type == sight);
    check("a locked mount keeps its item", !item_detach(gun, 1, -1, 0) && sr_items[on[1]].parent_item == gun);
    linkitem((uint32_t)gun, 0xffffffffu, 0, 0);
    press_load();
    held = sr_humans[0].inventory[1].count == 1 ? sr_humans[0].inventory[1].items[0] : -1;
    check("the key takes the magazine", held == on[0]);
    if (held != -1)
        deleteitem(held);
    press_load();
    check("the key leaves a locked piece", sr_humans[0].inventory[1].count == 0 && sr_items[gun].num_children == 1);
    deleteitem(gun);
    check("the pieces go away with the gun", count_items() == 0);

    clear();
    sr_item_limit = 1;
    gun = make(fixed);
    check("a full table gives a gun with no piece", gun == 0 && sr_items[gun].num_children == 0);
    sr_item_limit = SR_ITEM_CAPACITY;
}

static void test_life(void)
{
    int gun, a, magazine, i;

    clear();
    gun = make(rifle);
    a = make(sight);
    item_attach(gun, a, -1);
    for (i = 0; i < 400; i++)
        itemlogic();
    check("a piece has no life of its own, and the gun has one", sr_items[a].active != 0 && sr_items[a].time_to_live >= sr_items[gun].time_to_live);
    itemtimetolive();
    clear();
    gun = make(ITEM_AK47);
    a = make(barrel);
    magazine = make(ITEM_AK47_MAGAZINE);
    item_attach(gun, a, -1);
    item_attach(gun, magazine, -1);
    deleteitem(gun);
    check("the piece goes, and the magazine stays as in the game", sr_items[a].active == 0 && sr_items[magazine].active != 0 && sr_items[magazine].parent_item == -1);
}

static void test_saved(void)
{
    SavedPieces saved;
    int gun, a, other;

    clear();
    gun = make(ITEM_AK47);
    a = make(barrel);
    item_attach(gun, a, -1);
    item_attach(gun, make(ITEM_AK47_MAGAZINE), -1);
    item_pieces_save(gun, &saved);
    check("only a piece is saved", saved.types[0] == -1 && saved.types[1] == barrel);
    other = make(ITEM_AK47);
    item_pieces_load(other, &saved);
    check("the piece comes back", sr_items[other].num_children == 1 && sr_items[sr_items[other].children[0]].type == barrel &&
                                      sr_items[sr_items[other].children[0]].parent_slot == 1);
    saved.types[1] = (short)grip;
    other = make(ITEM_AK47);
    item_pieces_load(other, &saved);
    check("a piece that does not fit now stays away", sr_items[other].num_children == 0);
}

int main(void)
{
    const char *ids[1] = {"pieces"};

    if (!sv_record_memory_init())
        return 1;
    x87_init();
    setupbody();
    sr_server = 1;
    os_srand(1);
    setupbullettypes();
    setupitemtypes();
    _mkdir("build");
    _mkdir("build/item_mounts_test");
    if (_chdir("build/item_mounts_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    _mkdir("overrosa/mods/pieces");
    _mkdir("overrosa/mods/pieces/content");
    write_file("overrosa/mods/pieces/mod.ini", "id=pieces\nname=Pieces\nversion=1\nformat=2\nrequired=true\n");
    write_file("overrosa/mods/pieces/content/all.ini", content);
    check("the mod loads", asset_mods_set(ids, 1) == 1);
    item_mods_reload();
    effect_mods_reload();
    actions_reload();
    rifle = item_mods_find("pieces", "rifle");
    sight = item_mods_find("pieces", "sight");
    barrel = item_mods_find("pieces", "barrel");
    grip = item_mods_find("pieces", "grip");
    toy = item_mods_find("pieces", "toy");
    fixed = item_mods_find("pieces", "fixed");
    if (rifle < 0 || sight < 0 || barrel < 0 || grip < 0 || toy < 0 || fixed < 0) {
        printf("FAIL: the items are not there: %s\n", item_mods_catalog()->issue_count > 0 ? item_mods_catalog()->issues[0] : "no reason");
        return 1;
    }
    test_fit();
    test_no_piece_on_a_piece();
    test_values();
    test_game_gun();
    test_place();
    test_load_key();
    test_first_items();
    test_life();
    test_saved();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
