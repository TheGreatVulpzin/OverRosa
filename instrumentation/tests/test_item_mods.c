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
#include "bullets.h"
#include "humans.h"
#include "item_mods.h"
#include "items.h"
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
    snprintf(path, sizeof path, "overrosa/mods/%s/items", id);
    _mkdir(path);
    snprintf(path, sizeof path, "overrosa/mods/%s/mod.ini", id);
    {
        char text[200];

        snprintf(text, sizeof text, "id=%s\nname=%s\nversion=1.0.0\nmin_api=1\nrequired=1\n", id, id);
        write_file(path, text);
    }
    snprintf(path, sizeof path, "overrosa/mods/%s/items/%s", id, file);
    write_file(path, items);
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
             "[ak_x]\ntitle=AK X\nmass=3.5\nsize=0.0625,0.09375,0.625\ngun=1\nfire_delay=9\nbullet_type=0\nbullet_speed=10\nammo=25\n"
             "spread=0.03\nmuzzle=0,0,-0.6\nprice=777\nmodel=ak_x\n"
             "[ak_x_mag]\nmass=0.5\nsize=0.0625,0.125,0.25\nammo=25\nfits_in=ak_x, AK-47 , nothing_here\n");
    make_mod("tools", "knives.ini", "[knife]\nmass=0.4\nsize=0.05,0.02,0.2\nprice=15\n");
    check("two mods are set", asset_mods_set(ids, 2) == 2);

    count = item_mods_reload(0);
    check("the server reads three item types", count == 3);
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
    check("a base type has no model of a mod", item_mods_model(ITEM_AK47) == -1 && item_mods_sound_fire(ITEM_KEY) == -1);

    count = item_mods_reload(1);
    check("the client reads the same count", count == 3 && item_mods_find("guns", "ak_x") == ak);
    t = &sr_itemtypes[ak];
    check("the client has no price", t->price == 0);
    check("the client has the shared fields", strcmp(t->name, "AK X") == 0 && t->fire_delay == 9 && t->ammo == 25 &&
                                                  fabsf(t->mass - 3.5f) < 0.001f);

    asset_mods_set(ids, 1);
    count = item_mods_reload(0);
    check("a mod that stops takes its types away", count == 2 && item_mods_find("tools", "knife") == -1 &&
                                                       sr_itemtypes[knife].name[0] == 0 && sr_itemtypes[knife].mass == 0.0f);
    asset_mods_set(ids, 0);
    check("no mod, no new type", item_mods_reload(0) == 0 && sr_itemtypes[ak].name[0] == 0);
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
    if (failures == 0)
        puts("item mods tests passed");
    return failures == 0 ? 0 : 1;
}
