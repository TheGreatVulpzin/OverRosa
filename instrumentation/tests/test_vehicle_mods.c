/* The vehicle types of the mods in the game table (src/game/vehicle_mods.c): files on a real disk in content/, read through the
 * layers of the asset core, for a server and for a client. The new cars are made from the base cars of the game. */
#include <direct.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "assets.h"
#include "bonds.h"
#include "bullets.h"
#include "economy.h"
#include "humans.h"
#include "item_mods.h"
#include "items.h"
#include "object_types.h"
#include "objects.h"
#include "particles.h"
#include "sr_os.h"
#include "vehicle_mods.h"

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

static void make_mod(const char *id, const char *file, const char *text)
{
    char path[256];

    snprintf(path, sizeof path, "overrosa/mods/%s", id);
    _mkdir(path);
    snprintf(path, sizeof path, "overrosa/mods/%s/content", id);
    _mkdir(path);
    snprintf(path, sizeof path, "overrosa/mods/%s/mod.ini", id);
    {
        char ini[200];

        snprintf(ini, sizeof ini, "id=%s\nname=%s\nversion=1.0.0\nmin_api=1\nrequired=1\n", id, id);
        write_file(path, ini);
    }
    snprintf(path, sizeof path, "overrosa/mods/%s/content/%s", id, file);
    write_file(path, text);
}

static float extent(const ObjectType *t)
{
    float low = 1e9f, high = -1e9f;
    int i;

    for (i = 0; i < t->num_frame_particles; i++) {
        if (t->particles[i].pos.z < low)
            low = t->particles[i].pos.z;
        if (t->particles[i].pos.z > high)
            high = t->particles[i].pos.z;
    }
    return high - low;
}

static void test_reload(void)
{
    const char *ids[1] = {"garage"};
    const ObjectType *racer, *clone, *base_turbo, *base_town;
    int count, a, b, row, found, i;

    setupobjecttypes();
    setupbullettypes();
    setupitemtypes();
    make_mod("garage", "all.ini",
             "[racer]\ntype=vehicle\nbase=turbo\ntitle=Racer\nmass=700\npower=1.5\nscale=1,1,1.25\nprice=30000\nshop=1\n"
             "[clone]\ntype=vehicle\nbase=town\n"
             "[knife]\ntype=item\nmass=0.4\nsize=0.05,0.02,0.2\nprice=15\n"
             "[broken]\ntype=vehicle\nbase=plane\n");
    check("a mod is set", asset_mods_set(ids, 1) == 1);

    count = vehicle_mods_reload(0);
    check("the server reads two cars and skips the bad one", count == 2 && vehicle_mods_catalog()->issue_count == 1);
    a = vehicle_mods_find("garage", "racer");
    b = vehicle_mods_find("garage", "clone");
    check("the numbers follow the order of the file", a == CONTENT_OBJECT_TYPES_BASE && b == CONTENT_OBJECT_TYPES_BASE + 1);
    check("the item of the same file goes to the item table", item_mods_reload(0) == 1 && item_mods_find("garage", "knife") >= 0);

    racer = &sr_objecttypes[a];
    clone = &sr_objecttypes[b];
    base_turbo = &sr_objecttypes[4];
    base_town = &sr_objecttypes[0];
    check("the name is the title", strcmp(racer->name, "Racer") == 0 && strcmp(clone->name, "clone") == 0);
    check("a car state is 1", racer->state == 1 && clone->state == 1);
    check("the record changes the mass and the price", fabsf(racer->mass - 700.0f) < 0.01f && racer->price == 30000);
    check("the power is the power of the record", fabsf(racer->engine_power / base_turbo->engine_power - 1.5f / 1.25f) < 0.001f);
    check("the shape counts are the counts of the base", racer->num_particles == base_turbo->num_particles &&
                                                             racer->num_bonds == base_turbo->num_bonds &&
                                                             racer->num_faces == base_turbo->num_faces &&
                                                             racer->num_wheels == base_turbo->num_wheels &&
                                                             racer->num_seats == base_turbo->num_seats);
    check("the length scale makes the car longer", fabsf(extent(racer) / extent(base_turbo) - 1.25f) < 0.001f);
    check("the wheelbase follows the length", fabsf(racer->wheelbase / base_turbo->wheelbase - 1.25f) < 0.001f);
    check("a car with no change is the base car", clone->num_particles == base_town->num_particles &&
                                                      memcmp(clone->particles, base_town->particles,
                                                             (size_t)base_town->num_particles * sizeof base_town->particles[0]) == 0 &&
                                                      memcmp(clone->bonds, base_town->bonds,
                                                             (size_t)base_town->num_bonds * sizeof base_town->bonds[0]) == 0 &&
                                                      clone->price == base_town->price && clone->mass == base_town->mass);
    check("the base types do not change", base_turbo->price == 20000 && base_town->price == 1000);

    /* The car market has a row for a car with shop=1 and no row for the others. */
    sr_data_city.num_buildings = 1;
    sr_data_city.building_type = 2;
    sr_data_city.shop_count = 0;
    economy_carmarket();
    found = 0;
    for (row = 0; row < sr_data_city.shop_count; row++) {
        found += sr_data_city.shop_rows[row * 3] == a && sr_data_city.shop_rows[row * 3 + 1] == 30000;
        check("no row for a car with no shop key", sr_data_city.shop_rows[row * 3] != b);
    }
    check("the car market has one row for the car with shop=1", found == 1);
    for (i = 0; i < 20; i++)
        economy_carmarket();
    found = 0;
    for (row = 0; row < sr_data_city.shop_count; row++)
        found += sr_data_city.shop_rows[row * 3] == a;
    check("the refill does not add the car twice", found == 1 && sr_data_city.shop_count <= 16);

    /* A drop: the new car is a body that holds together while it falls. */
    {
        vec3 pos = {0.0f, 50.0f, 0.0f}, vel = {0.0f, 0.0f, 0.0f}, rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        int object = createobject(a, &pos, &vel, rot, 0), step, p, ok = 1;
        const Object *o = &sr_objects[object];
        float before = sr_particles[o->particles[0]].pos.y;

        check("an object of the new type is made", object >= 0 && o->type == a && o->num_frame_particles == racer->num_frame_particles);
        sr_data_numofstaticbonds = sr_numofbonds;
        for (step = 0; step < 60; step++) {
            particlesimulation();
            objectsimulation();
            bondsimulation2();
        }
        for (p = 0; p < o->num_particles; p++)
            ok &= isfinite(sr_particles[o->particles[p]].pos.x) && isfinite(sr_particles[o->particles[p]].pos.y) &&
                  isfinite(sr_particles[o->particles[p]].pos.z);
        check("the particles stay finite in a fall", ok);
        check("the car falls", sr_particles[o->particles[0]].pos.y < before);
        check("the car keeps its length in a fall", fabsf((sr_particles[o->particles[0]].pos.z - sr_particles[o->particles[11]].pos.z) -
                                                           (racer->particles[0].pos.z - racer->particles[11].pos.z)) < 0.5f);
    }

    count = vehicle_mods_reload(1);
    check("the client reads the same count", count == 2 && vehicle_mods_find("garage", "racer") == a);
    check("the client has the shared fields and not the price", fabsf(sr_objecttypes[a].mass - 700.0f) < 0.01f &&
                                                                   sr_objecttypes[a].price == 20000);

    asset_mods_set(ids, 0);
    check("no mod, no new type", vehicle_mods_reload(0) == 0 && sr_objecttypes[a].name[0] == 0 && sr_objecttypes[a].num_particles == 0 &&
                                     sr_objecttypes[b].name[0] == 0);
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
    _mkdir("build/vehicle_mods_test");
    if (_chdir("build/vehicle_mods_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    test_reload();
    if (failures == 0)
        puts("vehicle mods tests passed");
    return failures == 0 ? 0 : 1;
}
