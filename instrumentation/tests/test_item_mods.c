/* The item types of the mods in the game table (src/game/item_mods.c): files on a real disk, read through the layers of the
 * asset core, for a server and for a client. */
#include <direct.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "assets.h"
#include "block_mesh.h"
#include "block_chunks.h"
#include "block_parts.h"
#include "building_roles.h"
#include "city_chunks.h"
#include "buildings.h"
#include "bullets.h"
#include "economy.h"
#include "effect_mods.h"
#include "gun_rules.h"
#include "humans.h"
#include "item_mods.h"
#include "mod_files.h"
#include "items.h"
#include "player.h"
#include "sr_os.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

static int failures;

static void check(const char *name, int ok)
{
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

static void make_mod(const char *id, const char *file, const char *items)
{
    char path[256];

    snprintf(path, sizeof path, "overrosa/mods/%s", id);
    _mkdir(path);
    snprintf(path, sizeof path, "overrosa/mods/%s/content", id);
    _mkdir(path);
    snprintf(path, sizeof path, "overrosa/mods/%s/mod.ini", id);
    {
        char text[200];

        snprintf(text, sizeof text, "format=2\nid=%s\nname=%s\nversion=1.0.0\nrequired=yes\n", id, id);
        write_file(path, text);
    }
    snprintf(path, sizeof path, "overrosa/mods/%s/content/%s", id, file);
    write_file(path, items);
}

/* The gun that a magazine sound belongs to: the nearest gun in a hand. */
static void test_reload_gun(int new_gun)
{
    Item saved[4];
    vec3 place = {10.0f, 5.0f, 10.0f};
    int i;

    memcpy(saved, sr_items, sizeof saved);
    memset(sr_items, 0, sizeof saved);
    check("no item, no gun", item_mods_reload_gun(&place) == -1);
    for (i = 0; i < 4; i++) {
        sr_items[i].active = 1;
        sr_items[i].parent_human = i;
        sr_items[i].parent_item = -1;
        sr_items[i].pos = place;
    }
    sr_items[0].type = new_gun;
    sr_items[0].pos.x += 1.0f;
    sr_items[1].type = ITEM_AK47;
    sr_items[1].pos.x += 2.0f;
    sr_items[2].type = ITEM_AK47; /* at the place, but in a pocket */
    sr_items[2].parent_slot = 2;
    sr_items[3].type = ITEM_KEY;  /* at the place, but not a gun */
    check("the nearest gun in a hand", item_mods_reload_gun(&place) == 0);
    sr_items[1].pos = place;
    check("a gun of the base that is nearer", item_mods_reload_gun(&place) == 1);
    place.x -= 10.0f;
    check("a gun that is far away does not count", item_mods_reload_gun(&place) == -1);
    memcpy(sr_items, saved, sizeof saved);
}

/* A magazine of a mod sits at its own place in the gun, in the axes of the gun. A magazine of the base keeps its place. */
static void test_mount(int gun, int magazine)
{
    static const vec3 turned[3] = {{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}};
    Item saved[3];
    int i;

    memcpy(saved, sr_items, sizeof saved);
    memset(sr_items, 0, sizeof saved);
    for (i = 0; i < 3; i++) {
        sr_items[i].active = 1;
        sr_items[i].time_to_live = 1000;
        sr_items[i].parent_human = i == 0 ? 0 : -1;
        sr_items[i].parent_slot = i == 0 ? 3 : 0;
        sr_items[i].parent_item = i == 0 ? -1 : 0;
    }
    sr_items[0].type = gun;
    sr_items[0].pos = (vec3){10.0f, 5.0f, 10.0f};
    memcpy(sr_items[0].rot, turned, sizeof turned);
    sr_items[1].type = magazine;
    sr_items[2].type = ITEM_AK47_MAGAZINE;
    itemsimulation();
    check("a magazine sits at the point of the gun", fabsf(sr_items[1].pos.x - 10.3f) < 0.0001f && fabsf(sr_items[1].pos.y - 4.8f) < 0.0001f &&
                                              fabsf(sr_items[1].pos.z - 9.9f) < 0.0001f);
    check("a magazine of the base uses the point of the gun too", sr_items[2].pos.y == sr_items[1].pos.y);
    sr_items[0].type = ITEM_AK47;
    itemsimulation();
    check("a gun of the base holds a magazine of a mod below its center", sr_items[1].pos.x == 10.0f && sr_items[1].pos.y == 4.9375f && sr_items[1].pos.z == 10.0f);
    check("a magazine of the base sits below the center", sr_items[2].pos.x == 10.0f && sr_items[2].pos.y == 4.9375f && sr_items[2].pos.z == 10.0f);
    memcpy(sr_items, saved, sizeof saved);
}

/* A patch of every item and every bullet of the game that changes no value: the key of a script is not a value of the game. */
static void test_same_values(void)
{
    static ItemType items_before[NUM_ITEM_TYPES];
    static char text[8192];
    BulletType bullets_before[BULLET_TYPES_BASE];
    GunRules guns[NUM_ITEM_TYPES];
    BulletRules rounds[BULLET_TYPES_BASE];
    const char *ids[1] = {"same"};
    size_t used = 0;
    int i;

    setupbullettypes();
    setupitemtypes();
    check("the usual rules of a gun", gun_rules(ITEM_M16) == gun_rules(ITEM_AK47) && gun_rules(ITEM_9MM)->release_resets == 1);
    for (i = 0; i < NUM_ITEM_TYPES; i++)
        guns[i] = *gun_rules(i);
    for (i = 0; i < BULLET_TYPES_BASE; i++)
        rounds[i] = *bullet_rules(i);
    memcpy(items_before, sr_itemtypes, sizeof items_before);
    memcpy(bullets_before, g_bullettypes, sizeof bullets_before);
    for (i = 0; i < NUM_ITEM_TYPES + BULLET_TYPES_BASE; i++)
        used += (size_t)snprintf(text + used, sizeof text - used, "[p%d]\ntype=patch\npatch=overrosa:%s\nx.same=1\n", i,
                                 i < NUM_ITEM_TYPES ? mod_game_name(MOD_TARGET_ITEM, i) : mod_game_name(MOD_TARGET_BULLET, i - NUM_ITEM_TYPES));
    make_mod("same", "all.ini", text);
    asset_mods_set(ids, 1);
    check("a patch adds no type", item_mods_reload() == 0 && mod_files_build()->issues.count == 0);
    /* The release of the trigger ends the fire delay of a pistol, so its record has no delay (test_gun_rules). */
    items_before[ITEM_MAGNUM].fire_delay = items_before[ITEM_9MM].fire_delay = 0;
    for (i = 0; i < NUM_ITEM_TYPES; i++)
        if (item_mods_entry(i) == NULL || memcmp(&items_before[i], &sr_itemtypes[i], sizeof items_before[i]) != 0) {
            printf("FAIL: game_records.c and item_types.c differ for %s\n", mod_game_name(MOD_TARGET_ITEM, i));
            failures++;
        }
    for (i = 0; i < NUM_ITEM_TYPES; i++) {
        const GunRules *now = gun_rules(i);

        if (sr_itemtypes[i].is_gun && (now->fire_mode != guns[i].fire_mode || now->trigger_delay != guns[i].trigger_delay || now->pellets != 1 ||
                                       now->recoil != 1.0f || now->recoil_up != 0.0f || now->recoil_side != 0.0f || now->spread_growth != 0.0f ||
                                       now->moving_spread_scale != 1.0f || now->ammo_source != GUN_AMMO_MAGAZINE || now->reload_time != 0 ||
                                       now->bullet_origin != GUN_FROM_CENTER || now->show_ammo || strcmp(now->loaded_text, guns[i].loaded_text) != 0 ||
                                       strcmp(now->empty_text, guns[i].empty_text) != 0)) {
            printf("FAIL: game_records.c and gun_rules.c differ for %s\n", mod_game_name(MOD_TARGET_ITEM, i));
            failures++;
        }
    }
    for (i = 0; i < BULLET_TYPES_BASE; i++) {
        /* A record of a mod has a limit for the speed of its hit, and a bullet of the game has none. */
        rounds[i].speed_limit = PART_SPEED_LIMIT;
        check("game_records.c has the rules of the bullets", memcmp(&rounds[i], bullet_rules(i), sizeof rounds[i]) == 0);
    }
    check("game_records.c has the bullets of bullets.c", item_mods_bullets()->entries[CONTENT_NEW_BULLET_TYPES].mod[0] != 0 &&
                                                            memcmp(bullets_before, g_bullettypes, sizeof bullets_before) == 0);
    sr_data_city.num_buildings = 1;
    sr_data_city.building_type = 7;
    economy_gunmarket();
    check("the gun store has the same rows", sr_data_city.shop_count == 10 && sr_data_city.shop_rows[0] == 6 && sr_data_city.shop_rows[27] == 5);
    asset_mods_set(ids, 0);
    item_mods_reload();
}

/* A mod that changes the game: a patch of a gun, of its magazine and of a bullet, and a gun that starts from one of the game. */
static void test_game_things(void)
{
    static ItemType before[NUM_ITEM_TYPES];
    BulletType bullets_before[BULLET_TYPES_BASE];
    const char *ids[1] = {"balance"};
    int golden, row, sold = 0;

    memcpy(before, sr_itemtypes, sizeof before);
    memcpy(bullets_before, g_bullettypes, sizeof bullets_before);
    make_mod("balance", "all.ini",
             "[ak]\ntype=patch\npatch=overrosa:ak47\nprice*=2\ngun.fire_delay=6\ngun.bullet=nail\nfire_effect=pop\n"
             "[no_m16]\ntype=patch\npatch=overrosa:m16\nshop=none\n"
             "[bandage]\ntype=patch\npatch=overrosa:bandage\nshop=overrosa:guns\n"
             "[mags]\ntype=patch\npatch=overrosa:9mm_magazine\nfits_in+=golden\n"
             "[light]\ntype=patch\npatch=overrosa:9mm_bullet\nmass*=0.5\n"
             "[golden]\ntype=item\nparent=overrosa:9mm\ntitle=Golden 9mm\nprice=5\n"
             "[pop]\ntype=effect\nsound=pop\n[nail]\ntype=bullet\nmass=0.02\ndrag=0.004\ncaliber=0.008\nlength=0.03\n");
    asset_mods_set(ids, 1);
    check("one new type and four that change", item_mods_reload() == 1 && mod_files_build()->issues.count == 0 && mod_files_build()->count == 8);
    golden = item_mods_find("balance", "golden");
    check("a patch changes a gun of the game", sr_itemtypes[ITEM_AK47].price == 1000 && sr_itemtypes[ITEM_AK47].fire_delay == 6 &&
                                                   sr_itemtypes[ITEM_AK47].bullet_type == BULLET_TYPES_BASE);
    check("the values with no key stay", sr_itemtypes[ITEM_AK47].client_param == 90 && sr_itemtypes[ITEM_AK47].shape[1] == 0.5f &&
                                             strcmp(sr_itemtypes[ITEM_AK47].name, "AK-47") == 0);
    check("a gun of the game has an event of a mod", effect_mods_reload() == 1 && effect_mods_item_event(ITEM_AK47, "fire") == 0 &&
                                                         effect_mods_item_event(ITEM_MP5, "fire") == EFFECT_NOT_SET);
    check("a child has the values and the model of its parent", golden == CONTENT_ITEM_TYPES_BASE && sr_itemtypes[golden].one_handed == 1 &&
                                                                    sr_itemtypes[golden].bullet_type == 2 && sr_itemtypes[golden].price == 5 &&
                                                                    sr_itemtypes[golden].grip.y == -0.125f && strcmp(item_mods_entry(golden)->record.model, "overrosa:9mm") == 0);
    check("a magazine of the game fits in the child", sr_itemtypes[ITEM_9MM_MAGAZINE].fits_in[golden] == 1 && sr_itemtypes[ITEM_9MM_MAGAZINE].fits_in[ITEM_9MM] == 1);
    check("a gun follows its bullet", g_bullettypes[2].mass == 0.004f && gun_rules(golden)->recoil == 1.0f && gun_rules(golden)->fire_mode == GUN_SEMI);
    check("a child has the shot of its parent", effect_mods_item_event(golden, "fire") == EFFECT_BASE_FIRST + BASE_FIRE_MAGNUM);
    economy_gunmarket();
    for (row = 0; row < sr_data_city.shop_count; row++)
        sold |= sr_data_city.shop_rows[row * 3] == ITEM_M16 ? 1 : sr_data_city.shop_rows[row * 3] == ITEM_BANDAGE ? 2 : 0;
    check("a patch takes a gun out of the store and puts a bandage in", sold == 2 && sr_data_city.shop_count == 10);
    asset_mods_set(ids, 0);
    item_mods_reload();
    effect_mods_reload();
    check("the game comes back", memcmp(before, sr_itemtypes, sizeof before) == 0 && memcmp(bullets_before, g_bullettypes, sizeof bullets_before) == 0 &&
                                     item_mods_entry(ITEM_AK47) == NULL && sr_itemtypes[golden].name[0] == 0);
}

static void test_reload(void)
{
    const char *ids[2] = {"guns", "tools"};
    ItemType base_before;
    const ItemType *t;
    int count, ak, knife;

    setupbullettypes();
    setupitemtypes();
    base_before = sr_itemtypes[ITEM_AK47];
    make_mod("guns", "all.ini",
             "[ak_x]\ntype=item\ntitle=AK X\nmass=3.5\nsize=0.0625,0.09375,0.625\ngun.fire_delay=9\ngun.bullet=overrosa:ak47_bullet\n"
             "gun.bullet_speed=10\nammo=25\ngun.spread=0.003\npoint.muzzle=0,0,-0.6\nmount.magazine=0.1,-0.2,0.3\nfire_effect=pop\n"
             "load_effect=none\nhit_wall_effect=overrosa:hit_metal\nunload_effect=missing\nprice=777\nshop=overrosa:guns\nmodel=ak_x\n"
             "[ak_x_mag]\ntype=item\nmass=0.5\nsize=0.0625,0.125,0.25\nammo=25\nfits_in=ak_x, overrosa:ak47 , nothing_here\n");
    make_mod("tools", "knives.ini", "[knife]\ntype=item\nmass=0.4\nsize=0.05,0.02,0.2\nprice=15\n"
             "[pea]\ntype=item\nmass=0.2\nsize=0.05,0.05,0.3\ngun.bullet=pea_round\ngun.bullet_speed=20\n"
             "[pea_round]\ntype=bullet\nmass=0.01\ndrag=0.004\ncaliber=0.008\nlength=0.03\n");
    write_file("overrosa/mods/guns/content/effects.ini", "[pop]\ntype=effect\nsound=pop\n");
    check("two mods are set", asset_mods_set(ids, 2) == 2);

    count = item_mods_reload();
    check("the server reads four item types", count == 4);
    ak = item_mods_find("guns", "ak_x");
    knife = item_mods_find("tools", "knife");
    check("the numbers follow the order of the mods", ak == CONTENT_ITEM_TYPES_BASE && knife == CONTENT_ITEM_TYPES_BASE + 2);
    t = &sr_itemtypes[ak];
    check("the server has the fields and the price", strcmp(t->name, "AK X") == 0 && t->price == 777 && t->is_gun == 1 &&
                                                         t->fire_delay == 9 && t->ammo == 25 && fabsf(t->mass - 3.5f) < 0.001f);
    check("the recoil comes from the bullet", fabs((double)t->recoil - (double)g_bullettypes[0].mass * 10.0 * 0.25) < 0.001);
    check("the inertia is set", t->inv_inertia.x > 0.0f && t->inv_inertia.y > 0.0f && t->inv_inertia.z > 0.0f);
    {
        const int mag = item_mods_find("guns", "ak_x_mag");

        check("a magazine fits in a new gun and in a base gun", sr_itemtypes[mag].fits_in[ak] == 1 &&
                                                                   sr_itemtypes[mag].fits_in[ITEM_AK47] == 1);
        check("a name that gives no type is left out", sr_itemtypes[mag].fits_in[ITEM_M16] == 0 && sr_itemtypes[mag].fits_in[mag] == 0);
        check("a gun does not fit in its magazine", sr_itemtypes[ak].fits_in[mag] == 0);
    }
    check("a name with no title is the title", strcmp(sr_itemtypes[knife].name, "knife") == 0);
    check("the base types do not change", memcmp(&base_before, &sr_itemtypes[ITEM_AK47], offsetof(ItemType, fits_in)) == 0);
    check("a type with no model file has no model number", item_mods_model(ak) == -1 && item_mods_texture(ak) == -1);
    check("a base type has no model of a mod", item_mods_model(ITEM_AK47) == -1 && item_mods_entry(ITEM_AK47) == NULL && item_mods_entry(-1) == NULL);
    test_reload_gun(ak);
    test_mount(ak, item_mods_find("guns", "ak_x_mag"));
    check("only a gun with the point has a place for its magazine", item_mods_magazine(ITEM_AK47) == NULL && item_mods_magazine(knife) == NULL &&
                                                                         item_mods_magazine(ak) != NULL && item_mods_magazine(ak)->y == -0.2f);
    check("the server reads the effect of a mod", effect_mods_reload() == 1);
    check("an event gives its effect", effect_mods_item_event(ak, "fire") == 0 && effect_mods_item_event(ak, "load") == EFFECT_NONE &&
                                           effect_mods_item_event(ak, "hit_wall") == EFFECT_BASE_FIRST + BASE_HIT_METAL);
    check("an event with no effect keeps the base", effect_mods_item_event(ak, "unload") == EFFECT_NOT_SET && effect_mods_item_event(ak, "hit_body") == EFFECT_NOT_SET &&
                                                        effect_mods_item_event(ITEM_AK47, "fire") == EFFECT_NOT_SET);

    {
        const int pea = item_mods_find("tools", "pea");

        check("a type with an own bullet gets a bullet number", sr_itemtypes[pea].bullet_type == BULLET_TYPES_BASE &&
                                                                  bullettype_get(sr_itemtypes[pea].bullet_type)->caliber > 0.0079f);
        check("the recoil of an own bullet uses its mass", fabs((double)sr_itemtypes[pea].recoil - 0.01 * 20.0 * 0.25) < 0.001);
        check("a type with no own bullet keeps its base bullet", sr_itemtypes[ak].bullet_type == 0);
    }
    check("a number out of range gives the first type", bullettype_get(9999) == bullettype_get(0) && bullettype_get(-1) == bullettype_get(0));

    /* A gun store sells the 10 types of the base and the types of the mods that ask for a place. */
    sr_data_city.num_buildings = 1;
    sr_data_city.building_type = 7;
    economy_gunmarket();
    check("the gun store has a row for the type with shop=overrosa:guns", sr_data_city.shop_count == 11 && sr_data_city.shop_rows[0] == 6 &&
                                                                 sr_data_city.shop_rows[30] == ak && sr_data_city.shop_rows[31] == 777);
    check("a type with no shop key has no row", sr_data_city.shop_count == 11);

    asset_mods_set(ids, 1);
    count = item_mods_reload();
    check("a mod that stops takes its types away", count == 2 && item_mods_find("tools", "knife") == -1 &&
                                                       sr_itemtypes[knife].name[0] == 0 && sr_itemtypes[knife].mass == 0.0f);
    asset_mods_set(ids, 0);
    check("no mod, no new type", item_mods_reload() == 0 && sr_itemtypes[ak].name[0] == 0);
}

/* A building file of 0 by 0 cells with no name: the header, the two counts, no cell and the 16 areas, then a trailer. */
/* A block of version 3 with one part, and the model that the part names: a triangle, in the diner mod. */
static void put_word(unsigned char *file, size_t *n, uint32_t value)
{
    memcpy(file + *n, &value, 4);
    *n += 4;
}

static void put_float(unsigned char *file, size_t *n, float value)
{
    memcpy(file + *n, &value, 4);
    *n += 4;
}

static void write_part_files(void)
{
    static unsigned char file[1024];
    size_t n = 0, i;
    FILE *f;
    /* The corners of the triangle. */
    static const float corner[3][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};

    memcpy(file, "CSMo", 4);
    n = 4;
    put_word(file, &n, 1);
    put_word(file, &n, 3);
    put_word(file, &n, 8);
    put_word(file, &n, 1);
    for (i = 0; i < 3; i++)
        for (size_t k = 0; k < 3; k++)
            put_float(file, &n, corner[i][k]);
    for (i = 0; i < 6; i++)
        for (size_t k = 0; k < 3; k++)
            put_float(file, &n, k == i % 3 ? 1.0f : 0.0f);
    for (i = 0; i < 3; i++)
        put_word(file, &n, (uint32_t)i);
    put_float(file, &n, 0.0f);
    put_float(file, &n, 0.0f);
    put_float(file, &n, 1.0f);
    for (i = 0; i < 3; i++)
        put_word(file, &n, 0);
    _mkdir("overrosa/mods/diner/model");
    f = fopen("overrosa/mods/diner/model/crate.csm", "wb");
    if (f != NULL) {
        fwrite(file, 1, n, f);
        fclose(f);
    }

    /* A model of version 2 with one triangle, a UV pair for each corner and one normal for each vertex. */
    {
        static const float corners[3][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
        static const float uvs[3][2] = {{0.25f, 0.5f}, {0.75f, 0.5f}, {0.25f, 1.5f}};

        n = 0;
        memcpy(file, "CSMo", 4);
        n = 4;
        put_word(file, &n, 2);
        memcpy(file + n, "VERT", 4);
        n += 4;
        put_word(file, &n, 36);
        for (i = 0; i < 3; i++)
            for (size_t k = 0; k < 3; k++)
                put_float(file, &n, corners[i][k]);
        memcpy(file + n, "TRIS", 4);
        n += 4;
        put_word(file, &n, 12);
        for (i = 0; i < 3; i++)
            put_word(file, &n, (uint32_t)i);
        memcpy(file + n, "TEXC", 4);
        n += 4;
        put_word(file, &n, 24);
        for (i = 0; i < 3; i++) {
            put_float(file, &n, uvs[i][0]);
            put_float(file, &n, uvs[i][1]);
        }
        memcpy(file + n, "NORM", 4);
        n += 4;
        put_word(file, &n, 36);
        for (i = 0; i < 3; i++) {
            put_float(file, &n, 0.0f);
            put_float(file, &n, 2.0f);
            put_float(file, &n, 0.0f);
        }
        f = fopen("overrosa/mods/diner/model/smooth.csm", "wb");
        if (f != NULL) {
            fwrite(file, 1, n, f);
            fclose(f);
        }
    }

    n = 0;
    memset(file, 0, sizeof file);
    put_word(file, &n, 3);
    for (i = 0; i < 3; i++)
        put_word(file, &n, 1);
    n += 6 * 4;
    put_word(file, &n, 0);
    put_word(file, &n, 0);
    memcpy(file + n, "MESH", 4);
    n += 4;
    put_word(file, &n, 4 + 4 + 1 + 11 + 1 + 12 + 1 + 4);
    put_word(file, &n, 1);
    put_word(file, &n, 1);
    file[n++] = 11;
    memcpy(file + n, "diner:crate", 11);
    n += 11;
    file[n++] = 5;
    put_float(file, &n, 3.0f);
    put_float(file, &n, 0.0f);
    put_float(file, &n, 4.0f);
    file[n++] = 1;
    put_float(file, &n, 2.0f);
    _mkdir("overrosa/mods/diner/data/block");
    f = fopen("overrosa/mods/diner/data/block/pblock.sbl", "wb");
    if (f != NULL) {
        fwrite(file, 1, n, f);
        fclose(f);
    }
}

/* A city of version 7 in the diner mod: no intersection, no street, one building and the chunks that follow. */
static void write_city(const unsigned char *trailer, size_t trailer_size)
{
    static unsigned char file[12 + 0x100000 + 4 + 80 + 512];
    size_t size = 0;
    FILE *f;

    memset(file, 0, sizeof file);
    file[0] = 7;
    size = 12 + 0x100000;
    file[size] = 1;
    size += 4;
    memcpy(file + size, "bld_good", 8);
    size += 80;
    memcpy(file + size, trailer, trailer_size);
    size += trailer_size;
    f = fopen("overrosa/mods/diner/data/city.sbc", "wb");
    if (f != NULL) {
        fwrite(file, 1, size, f);
        fclose(f);
    }
}

static void write_building(const char *id, const char *name, unsigned version, const unsigned char *trailer, size_t trailer_size)
{
    unsigned char file[600];
    size_t size = 0;
    char path[256];
    FILE *f;

    memset(file, 0, sizeof file);
    file[0] = (unsigned char)version;
    size = 4 + 64 + 12 + 8 + 384;
    memcpy(file + size, trailer, trailer_size);
    size += trailer_size;
    snprintf(path, sizeof path, "overrosa/mods/%s/data", id);
    _mkdir(path);
    snprintf(path, sizeof path, "overrosa/mods/%s/data/building", id);
    _mkdir(path);
    snprintf(path, sizeof path, "overrosa/mods/%s/data/building/%s.sbb", id, name);
    f = fopen(path, "wb");
    if (f != NULL) {
        fwrite(file, 1, size, f);
        fclose(f);
    }
}

/* The label of a shop (docs/modular.md, S5b): an item with shop=<label> sells only in a shop with that label. */
static int *shop_row(int building, int row)
{
    return (int *)((uint8_t *)sr_data_city.shop_rows + building * 0x9dc) + row * 3;
}

static int shop_rows_count(int building)
{
    return *(int *)((uint8_t *)&sr_data_city.shop_count + building * 0x9dc);
}

static void set_building_type(int building, int type)
{
    *(int *)((uint8_t *)&sr_data_city.building_type + building * 0x9dc) = type;
}

static void test_labels(void)
{
    const char *ids[1] = {"diner"};
    BuildingChunks chunks;
    int burger, gunny, row, found_burger, found_gunny;

    setupbullettypes();
    setupitemtypes();
    /* The loader reads files through this pointer, which the game sets at start. */
    sr_data_file_read = (SrFileTransfer)fread;
    make_mod("diner", "food.ini",
             "[burger]\ntype=item\nmass=0.3\nsize=0.1,0.05,0.1\nprice=8\nshop=restaurant\n"
             "[gunny]\ntype=item\nmass=1\nsize=0.1,0.1,0.5\nprice=50\nshop=overrosa:guns\n"
             "[free]\ntype=item\nmass=0.1\nsize=0.1,0.1,0.1\nprice=1\n"
             "[badlabel]\ntype=item\nmass=0.1\nsize=0.1,0.1,0.1\nprice=1\nshop=Big Label\n");
    {
        /* ROLE: version 1, kind 14, 4 rows, the label "restaurant" and an empty title. */
        static const unsigned char good[] = {'R', 'O', 'L', 'E', 25, 0, 0, 0, 1, 0, 0, 0, 14, 0, 0, 0, 4, 0, 0, 0, 10,
                                              'r', 'e', 's', 't', 'a', 'u', 'r', 'a', 'n', 't', 0, 0};
        static unsigned char bad[sizeof good];

        memcpy(bad, good, sizeof good);
        bad[12] = 99;
        write_building("diner", "bld_good", 11, good, sizeof good);
        write_building("diner", "bld_bad", 11, bad, sizeof bad);
        write_building("diner", "bld_old", 10, good, sizeof good);
        write_building("diner", "bld_none", 11, good, 0);
    }
    check("the diner mod is set", asset_mods_set(ids, 1) == 1);
    check("the server reads three items and refuses the bad label", item_mods_reload() == 3);
    burger = item_mods_find("diner", "burger");
    gunny = item_mods_find("diner", "gunny");
    check("a label is in the record of the item",
          strcmp(item_mods_catalog()->entries[burger - CONTENT_ITEM_TYPES_BASE].record.sale.shop, "restaurant") == 0);
    check("the gun store of the game has its own label",
          mod_sale_in(&item_mods_catalog()->entries[gunny - CONTENT_ITEM_TYPES_BASE].record.sale, "overrosa:guns") &&
              !mod_sale_in(&item_mods_catalog()->entries[gunny - CONTENT_ITEM_TYPES_BASE].record.sale, "restaurant"));

    /* The loader of the game reads the chunks of a building of version 11, and drops a bad chunk. */
    {
        building_load("bld_good", 0);
        check("a building of version 11 gives its role", building_loaded_chunks()->role.present &&
                                                             building_loaded_chunks()->role.kind == 14 &&
                                                             strcmp(building_loaded_chunks()->role.label, "restaurant") == 0);
        building_load("bld_bad", 0);
        check("a bad chunk is dropped", !building_loaded_chunks()->role.present && building_loaded_chunks()->issue_count == 1);
        building_load("bld_old", 0);
        check("a building of version 10 has no chunks, as before", !building_loaded_chunks()->role.present &&
                                                                       building_loaded_chunks()->issue_count == 0);
        building_load("bld_none", 0);
        check("a building of version 11 with no chunk has no role", !building_loaded_chunks()->role.present);
        building_load("bld_good", 1);
        check("a header only read leaves the old chunks empty", !building_loaded_chunks()->role.present);
    }

    /* The loader of the city reads the chunks of a city of version 7 and drops a bad chunk. */
    {
        unsigned char trailer[200];
        size_t n = 0;
        static const unsigned char role[] = {'R', 'O', 'L', 'E', 24, 0, 0, 0,
                                             1, 0, 0, 0,   /* chunk version */
                                             1, 0, 0, 0,   /* one role */
                                             0, 0, 0, 0,   /* building 0 */
                                             14, 0, 0, 0,  /* kind: gun store */
                                             4, 0, 0, 0,   /* rows */
                                             1, 'a',       /* label */
                                             0, 0};        /* title */
        static const unsigned char place[] = {'P', 'L', 'C', 'E', 41, 0, 0, 0,
                                              1, 0, 0, 0,  /* chunk version */
                                              1, 0, 0, 0,  /* one object */
                                              12, 'd', 'i', 'n', 'e', 'r', ':', 'b', 'u', 'r', 'g', 'e', 'r',
                                              0, 0, 0xc8, 0x42, /* x: 100 */
                                              0, 0, 0, 0,       /* y */
                                              0, 0, 0x16, 0x43, /* z: 150 */
                                              0, 0, 0, 0,       /* turn */
                                              0, 0, 0, 0};      /* state */

        memcpy(trailer + n, role, sizeof role);
        n += sizeof role;
        memcpy(trailer + n, place, sizeof place);
        n += sizeof place;
        write_city(trailer, n);
        asset_mods_set(ids, 1);
        leveleditor_load();
        check("a city of version 7 gives its role and its object", city_loaded_chunks()->role_count == 1 &&
                                                                          city_loaded_chunks()->roles[0].kind == 14 &&
                                                                          city_loaded_chunks()->place_count == 1 &&
                                                                          strcmp(city_loaded_chunks()->places[0].key, "diner:burger") == 0);
        write_city(role, sizeof role - 1);
        asset_mods_set(ids, 1);
        leveleditor_load();
        check("a cut chunk is dropped and the city loads", city_loaded_chunks()->role_count == 0 && city_loaded_chunks()->issue_count == 1);
    }

    /* A block of version 3: the part is a model of the registry, and its triangle joins the mesh of the block. */
    {
        extern TempMesh sr_data_tempmesh;

        write_part_files();
        check("the diner mod is set again", asset_mods_set(ids, 1) == 1);
        loadblock("pblock");
        check("a block of version 3 gives its part", block_loaded_chunks()->part_count == 1 &&
                                                           block_loaded_chunks()->parts[0].slot == 5);
        sr_data_tempmesh.num_verts = 0;
        sr_data_tempmesh.num_tris = 0;
        check("the part is added to the mesh", block_parts_add(block_loaded_chunks()) == 1 && sr_data_tempmesh.num_verts == 3 &&
                                                   sr_data_tempmesh.num_tris == 1 && sr_data_tempmesh.tri_slots[0] == 5);
        /* The corner (1, 0, 0) turns once to (0, 0, 1), is scaled by 2 and moves by (3, 0, 4). */
        check("the part is turned, scaled and moved", sr_data_tempmesh.verts[1].x == 3.0f && sr_data_tempmesh.verts[1].y == 0.0f &&
                                                          sr_data_tempmesh.verts[1].z == 6.0f);
        sr_data_tempmesh.num_verts = 0;
        sr_data_tempmesh.num_tris = 0;
        {
            BlockChunks smooth;

            memset(&smooth, 0, sizeof smooth);
            smooth.part_count = 1;
            strcpy(smooth.parts[0].model, "diner:smooth");
            smooth.parts[0].scale = 1.0f;
            check("a model of version 2 is added", block_parts_add(&smooth) == 1 && sr_data_tempmesh.num_tris == 1);
            check("the part takes the UV pairs of the file", sr_data_tempmesh.uvs[0].x == 0.25f && sr_data_tempmesh.uvs[0].y == 0.5f &&
                                                                 sr_data_tempmesh.uvs[2].x == 0.25f && sr_data_tempmesh.uvs[2].y == 1.5f);
            check("the part takes the normals of the vertices, as unit vectors", sr_data_tempmesh.normals[0].y == 1.0f &&
                                                                                 sr_data_tempmesh.normals[1].y == 1.0f &&
                                                                                 sr_data_tempmesh.normals[0].z == 0.0f);
        }
        sr_data_tempmesh.num_verts = 0;
        sr_data_tempmesh.num_tris = 0;
        {
            BlockChunks none;

            memset(&none, 0, sizeof none);
            none.part_count = 1;
            strcpy(none.parts[0].model, "diner:nothing");
            none.parts[0].scale = 1.0f;
            check("a model that is not in the registry is skipped", block_parts_add(&none) == 0 && sr_data_tempmesh.num_tris == 0);
        }
    }

    /* Building 0 is a plain gun store. Building 1 is a gun store with the role restaurant and 4 rows at most. */
    memset(&sr_data_city.shop_count, 0, 4);
    sr_data_city.num_buildings = 2;
    set_building_type(0, 7);
    set_building_type(1, 7);
    building_roles_clear();
    memset(&chunks, 0, sizeof chunks);
    chunks.role.present = 1;
    chunks.role.kind = 14;
    chunks.role.max_rows = 4;
    strcpy(chunks.role.label, "restaurant");
    strcpy(chunks.role.title, "Burger Joint");
    building_roles_set(1, &chunks);
    economy_gunmarket();
    found_burger = found_gunny = 0;
    for (row = 0; row < shop_rows_count(0); row++) {
        found_burger += shop_row(0, row)[0] == burger;
        found_gunny += shop_row(0, row)[0] == gunny;
    }
    check("the default gun store has the base rows and the gun label, not the restaurant", shop_rows_count(0) == 11 &&
                                                                                          found_gunny == 1 && found_burger == 0);
    check("the restaurant sells only its label", shop_rows_count(1) == 1 && shop_row(1, 0)[0] == burger && shop_row(1, 0)[1] == 8);
    check("the role gives the label and the rows", strcmp(building_shop_label(1, 7), "restaurant") == 0 &&
                                                     strcmp(building_shop_label(0, 7), "overrosa:guns") == 0 && building_shop_rows(1, 16) == 4 &&
                                                     building_shop_rows(0, 16) == 16);

    /* A building of the car market with a label sells no base car. */
    sr_data_city.num_buildings = 3;
    set_building_type(2, 2);
    economy_carmarket();
    check("a car market with no role keeps the base cars", shop_rows_count(2) >= 8);
    building_roles_clear();
    asset_mods_set(ids, 0);
    item_mods_reload();
}

/* The simulation of the server with types of a mod: a new type makes an item with the fields of its record, and the rule of
 * fits_in decides what goes into what, for new types and for base types. */
static void test_play(void)
{
    const char *ids[1] = {"play"};
    const vec3 where = {1.0f, 2.0f, 3.0f};
    const vec3 rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    int gun, mag, rock, item_gun, item_mag, item_mag2, item_rock, item_ak;
    uint32_t id;

    setupbullettypes();
    setupitemtypes();
    memset(sr_items, 0, sizeof sr_items[0] * 16);
    make_mod("play", "all.ini",
             "[laser]\ntype=item\nmass=2.0\nsize=0.06,0.1,0.5\ngun.fire_delay=4\ngun.bullet=overrosa:m16_bullet\ngun.bullet_speed=12\nammo=40\n"
             "point.muzzle=0,0,-0.5\n"
             "[laser_cell]\ntype=item\nmass=0.3\nsize=0.05,0.05,0.1\nammo=40\nfits_in=laser, overrosa:m16\n"
             "[rock]\ntype=item\nmass=1.5\nsize=0.2,0.2,0.2\n");
    check("the play mod is set", asset_mods_set(ids, 1) == 1);
    check("the server reads three types", item_mods_reload() == 3);
    gun = item_mods_find("play", "laser");
    mag = item_mods_find("play", "laser_cell");
    rock = item_mods_find("play", "rock");

    id = createitem(gun, &where, NULL, rot);
    check("createitem makes an item of a new type", id != 0xffffffffu && sr_items[id].type == gun && sr_items[id].active == 1);
    item_gun = (int)id;
    check("the item has the mass, the ammo and the inertia of its record",
          fabsf(sr_items[item_gun].mass - 2.0f) < 0.001f && sr_items[item_gun].ammo == 40 && sr_items[item_gun].inertia.x > 0.0f &&
              sr_items[item_gun].parent_human == -1 && sr_items[item_gun].parent_item == -1);
    id = createitem(rock, &where, NULL, rot);
    item_rock = (int)id;
    check("an item that is not a gun has its own values", id != 0xffffffffu && sr_items[item_rock].ammo == 0 && sr_itemtypes[rock].is_gun == 0);
    item_mag = (int)createitem(mag, &where, NULL, rot);
    item_mag2 = (int)createitem(mag, &where, NULL, rot);
    item_ak = (int)createitem(ITEM_AK47, &where, NULL, rot);

    check("a cell goes into the gun that its record names", linkitemtoitem(item_gun, item_mag) == 1 &&
                                                                sr_items[item_mag].parent_item == item_gun &&
                                                                sr_items[item_gun].num_children == 1);
    check("a gun holds one magazine only", linkitemtoitem(item_gun, item_mag2) == 0 && sr_items[item_gun].num_children == 1);
    check("a rock does not go into the gun", linkitemtoitem(item_gun, item_rock) == 0 && sr_items[item_rock].parent_item == -1);
    check("a cell does not go into a base gun that its record does not name", linkitemtoitem(item_ak, item_mag2) == 0);
    check("a base magazine does not go into the new gun", linkitemtoitem(item_gun, (int)createitem(ITEM_AK47_MAGAZINE, &where, NULL, rot)) == 0);

    /* Between two rounds a player keeps the items of a mod, and the gun keeps its own magazine. */
    {
        Player *player = &sr_players[0];
        Human *human = &sr_humans[0];
        const InventorySlot *slot = &human->inventory[0];

        memset(human, 0, sizeof *human);
        human->active = 1;
        player->human_id = 0;
        sr_items[item_mag].ammo = 17;
        linkitem(item_gun, UINT32_MAX, 0, 0);
        check("the player holds the gun", slot->count == 1 && slot->items[0] == item_gun);
        player_saveinventory(0);
        memset(human->inventory, 0, sizeof human->inventory);
        player_loadinventory(0);
        check("the gun of the mod comes back", slot->count == 1 && sr_items[slot->items[0]].type == gun);
        check("its magazine comes back with its ammo", sr_items[slot->items[0]].num_children == 1 &&
                                                           sr_items[sr_items[slot->items[0]].children[0]].type == mag &&
                                                           sr_items[sr_items[slot->items[0]].children[0]].ammo >= 17);
        player->human_id = -1;
    }

    deleteitem(item_gun);
    check("a deleted item is not active", sr_items[item_gun].active == 0);
    asset_mods_set(ids, 0);
    item_mods_reload();
}

int main(void)
{
    if (!sv_record_memory_init())
        return 1;
    x87_init();
    setupbody();
    sr_server = 1;
    os_srand(1);
    _mkdir("build");
    _mkdir("build/item_mods_test");
    if (_chdir("build/item_mods_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    test_reload();
    test_same_values();
    test_game_things();
    test_labels();
    test_play();
    if (failures == 0)
        puts("item mods tests passed");
    return failures == 0 ? 0 : 1;
}
