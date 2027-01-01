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
#include "gun_rules.h"
#include "humans.h"
#include "item_mods.h"
#include "mod_files.h"
#include "items.h"
#include "object_types.h"
#include "objects.h"
#include "particles.h"
#include "pool_queries.h"
#include "sr_os.h"
#include "vectors.h"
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

        snprintf(ini, sizeof ini, "format=2\nid=%s\nname=%s\nversion=1.0.0\nrequired=true\n", id, id);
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

/* A patch of every vehicle of the game that changes no value, and then one that changes some. */
static void test_game_things(void)
{
    static ObjectType before[CONTENT_GAME_VEHICLES];
    static char text[4096];
    const char *ids[1] = {"same"};
    size_t used = 0;
    int i, row, towns = 0, trucks = 0, mine;

    memset(sr_objecttypes, 0, sizeof sr_objecttypes[0] * 16);
    setupobjecttypes();
    memcpy(before, sr_objecttypes, sizeof before);
    for (i = 0; i < CONTENT_GAME_VEHICLES; i++)
        used += (size_t)snprintf(text + used, sizeof text - used, "[p%d]\ntype=patch\npatch=overrosa:%s\nx.same=1\n", i, mod_game_name(MOD_TARGET_VEHICLE, i));
    make_mod("same", "all.ini", text);
    asset_mods_set(ids, 1);
    check("a patch adds no vehicle", vehicle_mods_reload() == 0 && mod_files_build()->issues.count == 0);
    for (i = 0; i < CONTENT_GAME_VEHICLES; i++)
        if (vehicle_mods_entry(i) == NULL || memcmp(&before[i], &sr_objecttypes[i], sizeof before[i]) != 0) {
            printf("FAIL: game_records.c and vehicle_types.c differ for %s\n", mod_game_name(MOD_TARGET_VEHICLE, i));
            failures++;
        }
    make_mod("same", "all.ini",
             "[no_town]\ntype=patch\npatch=overrosa:town\nshop=none\nmass*=2\n[truck]\ntype=patch\npatch=overrosa:truck\nshop=overrosa:cars\nprice=5\ntraffic=1\n"
             "[mine]\ntype=vehicle\nparent=overrosa:town\n");
    asset_mods_set(ids, 1);
    check("one new vehicle and two that change", vehicle_mods_reload() == 1 && mod_files_build()->count == 3);
    mine = vehicle_mods_find("same", "mine");
    check("the changes are in the table", sr_objecttypes[0].mass == 2000.0f && sr_objecttypes[9].price == 5 && sr_objecttypes[mine].mass == 2000.0f &&
                                              sr_objecttypes[0].num_particles == before[0].num_particles && vehicle_mods_traffic_type(0) == 9);
    sr_data_city.num_buildings = 1;
    sr_data_city.building_type = 2;
    sr_data_city.shop_count = 0;
    economy_carmarket();
    for (row = 0; row < sr_data_city.shop_count; row++) {
        towns += sr_data_city.shop_rows[row * 3] == 0;
        trucks += sr_data_city.shop_rows[row * 3] == 9 && sr_data_city.shop_rows[row * 3 + 1] == 5;
    }
    check("the market follows the patches", towns == 0 && trucks == 1 && sr_data_city.shop_count == 9);
    asset_mods_set(ids, 0);
    vehicle_mods_reload();
    check("the vehicles of the game come back", memcmp(before, sr_objecttypes, sizeof before) == 0 && vehicle_mods_entry(0) == NULL);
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
             "[racer]\ntype=vehicle\nparent=overrosa:turbo\ntitle=Racer\nmass=700\ndrive.power=1.5\nscale=1,1,1.25\nprice=30000\nshop=overrosa:cars\n"
             "[clone]\ntype=vehicle\nparent=overrosa:town\n"
             "[knife]\ntype=item\nmass=0.4\nsize=0.05,0.02,0.2\nprice=15\n"
             "[broken]\ntype=vehicle\nparent=overrosa:plane\n");
    check("a mod is set", asset_mods_set(ids, 1) == 1);

    count = vehicle_mods_reload();
    check("the server reads two cars and skips the bad one", count == 2 && mod_files_build()->issues.count == 1);
    a = vehicle_mods_find("garage", "racer");
    b = vehicle_mods_find("garage", "clone");
    check("the numbers follow the order of the file", a == CONTENT_OBJECT_TYPES_BASE && b == CONTENT_OBJECT_TYPES_BASE + 1);
    check("the item of the same file goes to the item table", item_mods_reload() == 1 && item_mods_find("garage", "knife") >= 0);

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

    /* The car market has a row for a car with shop=overrosa:cars and no row for the others. */
    sr_data_city.num_buildings = 1;
    sr_data_city.building_type = 2;
    sr_data_city.shop_count = 0;
    economy_carmarket();
    found = 0;
    for (row = 0; row < sr_data_city.shop_count; row++) {
        found += sr_data_city.shop_rows[row * 3] == a && sr_data_city.shop_rows[row * 3 + 1] == 30000;
        check("no row for a car with no shop key", sr_data_city.shop_rows[row * 3] != b);
    }
    check("the car market has one row for the car with shop=overrosa:cars", found == 1);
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

    asset_mods_set(ids, 0);
    check("no mod, no new type", vehicle_mods_reload() == 0 && sr_objecttypes[a].name[0] == 0 && sr_objecttypes[a].num_particles == 0 &&
                                     sr_objecttypes[b].name[0] == 0);
}

/* The keys of the second step: the van bases, the size in meters, the wheel numbers, the cabin and the body, and the names of the
 * model and the texture. */
static void test_keys(void)
{
    const char *ids[1] = {"yard"};
    const ObjectType *van, *mini, *tall, *odd, *look;
    int count, i, ok = 1;

    /* The builders add to a type, so a second setup needs an empty table. */
    memset(sr_objecttypes, 0, sizeof sr_objecttypes);
    setupobjecttypes();
    make_mod("yard", "all.ini",
             "[van1]\ntype=vehicle\nparent=overrosa:van\nsize=2.25,1.25,5.25\n"
             "[mini]\ntype=vehicle\nparent=overrosa:minivan\nscale=1,1,1.5\nwheel.mass=30\nwheel.radius=0.5\n"
             "[tall]\ntype=vehicle\nparent=overrosa:limo\nsize=2,0.875,5.9\n"
             "[odd]\ntype=vehicle\nparent=overrosa:beamer\ncabin=3\nbody=2\nwheel.mass=50\n"
             "[look]\ntype=vehicle\nparent=overrosa:town\nmodel=big_car\ntexture=big_paint\n"
             "[badvan]\ntype=vehicle\nparent=overrosa:van\ncabin=2\n"
             "[badsize]\ntype=vehicle\nparent=overrosa:town\nsize=16,1,1\n"
             "[both]\ntype=vehicle\nparent=overrosa:town\nsize=2,1,5\nscale=1,1,1\n"
             "[badradius]\ntype=vehicle\nparent=overrosa:town\nwheel.radius=3\n"
             "[lorry]\ntype=vehicle\nparent=overrosa:truck\nscale=1,1,1.2\nwheel.mass=90\nwheel.model=rim\nwheel.texture=rim_paint\ntraffic=1\n"
             "[plain]\ntype=vehicle\nparent=overrosa:truck\ntraffic=3\n"
             "[trucked]\ntype=vehicle\nparent=overrosa:truck\ncabin=2\n");
    check("the yard mod is set", asset_mods_set(ids, 1) == 1);
    count = vehicle_mods_reload();
    check("seven good cars and five issues", count == 7 && mod_files_build()->issues.count == 5);
    van = &sr_objecttypes[CONTENT_OBJECT_TYPES_BASE];
    mini = &sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 1];
    tall = &sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 2];
    odd = &sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 3];
    look = &sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 4];

    check("the size of the base van gives the base van", van->num_particles == sr_objecttypes[7].num_particles &&
                                                             memcmp(van->particles, sr_objecttypes[7].particles,
                                                                    (size_t)van->num_particles * sizeof van->particles[0]) == 0 &&
                                                             memcmp(van->wheels, sr_objecttypes[7].wheels,
                                                                    (size_t)van->num_wheels * sizeof van->wheels[0]) == 0 &&
                                                             van->price == sr_objecttypes[7].price && van->num_seats == 6);
    check("the minivan is longer by the scale", fabsf(extent(mini) / extent(&sr_objecttypes[8]) - 1.5f) < 0.001f);
    check("the wheel numbers of the record", fabsf(mini->wheels[0].radius - 0.5f) < 0.0001f && fabsf(mini->wheels[0].mass - 30.0f) < 0.0001f);
    check("the size in meters sets the length", fabsf(extent(tall) - 5.9f) < 0.01f);
    check("another cabin has other faces", odd->num_faces > sr_objecttypes[6].num_faces);
    check("another body changes the points", memcmp(odd->particles, sr_objecttypes[6].particles, sizeof odd->particles[0] * 16) != 0);
    check("the wheel mass of a car", fabsf(odd->wheels[0].mass - 50.0f) < 0.0001f && fabsf(sr_objecttypes[6].wheels[0].mass - 12.0f) < 0.0001f);
    {
        const ObjectType *lorry = &sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 5], *plain = &sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 6];

        check("the truck with no change is the base truck", plain->num_particles == sr_objecttypes[9].num_particles &&
                                                                memcmp(plain->particles, sr_objecttypes[9].particles,
                                                                       (size_t)plain->num_particles * sizeof plain->particles[0]) == 0 &&
                                                                memcmp(plain->bonds, sr_objecttypes[9].bonds,
                                                                       (size_t)plain->num_bonds * sizeof plain->bonds[0]) == 0 &&
                                                                plain->num_wheels == 6 && plain->price == sr_objecttypes[9].price);
        check("the truck scale makes it longer", fabsf(extent(lorry) / extent(&sr_objecttypes[9]) - 1.2f) < 0.001f);
        check("the truck wheel mass", fabsf(lorry->wheels[0].mass - 90.0f) < 0.0001f);
        check("the traffic list has the two trucks", vehicle_mods_traffic_count() == 2 &&
                                                         vehicle_mods_traffic_type(0) == CONTENT_OBJECT_TYPES_BASE + 5 &&
                                                         vehicle_mods_traffic_type(4) == CONTENT_OBJECT_TYPES_BASE + 5);
        check("a truck with traffic=3 comes three times as often", vehicle_mods_traffic_type(1) == CONTENT_OBJECT_TYPES_BASE + 6 &&
                                                                       vehicle_mods_traffic_type(3) == CONTENT_OBJECT_TYPES_BASE + 6);
        check("a wheel name with no registry gives -1", vehicle_mods_wheel_model(CONTENT_OBJECT_TYPES_BASE + 5) == -1 &&
                                                            strcmp(vehicle_mods_catalog()->entries[5].record.wheel.model, "rim") == 0);
    }
    check("the model and the texture names stay as names", look->num_particles == sr_objecttypes[0].num_particles &&
                                                                 vehicle_mods_model(CONTENT_OBJECT_TYPES_BASE + 4) == -1 &&
                                                                 vehicle_mods_texture(CONTENT_OBJECT_TYPES_BASE + 4) == -1);
    check("a type that is not new has no model", vehicle_mods_model(3) == -1 && vehicle_mods_model(CONTENT_OBJECT_TYPES_BASE + 40) == -1);
    check("the record keeps the names", strcmp(vehicle_mods_catalog()->entries[4].record.model, "big_car") == 0 &&
                                              strcmp(vehicle_mods_catalog()->entries[4].record.texture, "big_paint") == 0);

    /* The sizes of the bases are the sizes of the particles of the game. */
    for (i = 0; i < VEHICLE_BASES_FIXED; i++) {
        const ObjectType *t = &sr_objecttypes[i];
        float low = 1e9f, high = -1e9f, left = 1e9f, right = -1e9f, bottom = 1e9f, top = -1e9f;
        int p;

        for (p = 0; p < t->num_frame_particles; p++) {
            const vec3 *v = &t->particles[p].pos;

            low = fminf(low, v->z);
            high = fmaxf(high, v->z);
            left = fminf(left, v->x);
            right = fmaxf(right, v->x);
            bottom = fminf(bottom, v->y);
            top = fmaxf(top, v->y);
        }
        ok &= fabsf((right - left) - vehicle_base_size[i][0]) < 0.001f && fabsf((high - low) - vehicle_base_size[i][2]) < 0.001f &&
              fabsf((top - bottom) - vehicle_base_size[i][1]) < 0.3f;
    }
    check("the table of the base sizes matches the particles", ok);
    asset_mods_set(ids, 0);
    vehicle_mods_reload();
}

/* The body of overrosa:custom (slice S5): a crate of 8 particles with all 28 bonds, a refusal for each rule, and the wheel keys. */
static void test_custom(void)
{
    static char text[16384];
    const char *ids[1] = {"props"};
    const ObjectType *crate, *tuned, *base;
    const int faces[6][4] = {{0, 1, 3, 2}, {4, 6, 7, 5}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 5, 7, 3}};
    int count, i, j, n = 0, ok = 1;

    memset(sr_objecttypes, 0, sizeof sr_objecttypes);
    setupobjecttypes();
    n += snprintf(text + n, sizeof text - (size_t)n, "[crate]\ntype=vehicle\nparent=overrosa:custom\ntitle=Crate\nmass=50\nframe=8\n");
    for (i = 0; i < 8; i++)
        n += snprintf(text + n, sizeof text - (size_t)n, "p%d=%g,%g,%g,1\n", i, (i & 1) ? 0.5 : -0.5, (i & 2) ? 0.5 : -0.5, (i & 4) ? 0.5 : -0.5);
    for (i = 0, count = 0; i < 8; i++)
        for (j = i + 1; j < 8; j++)
            n += snprintf(text + n, sizeof text - (size_t)n, "b%d=%d,%d\n", count++, i, j);
    for (i = 0; i < 6; i++)
        n += snprintf(text + n, sizeof text - (size_t)n, "f%d=%d,%d,%d,%d,1,0\n", i, faces[i][0], faces[i][1], faces[i][2], faces[i][3]);
    /* A custom car with two wheels, and the refused bodies. */
    n += snprintf(text + n, sizeof text - (size_t)n,
                  "[cart]\ntype=vehicle\nparent=overrosa:custom\nstate=1\nmass=300\nshop=overrosa:cars\nprice=400\naxle_width=1\nwheelbase=1.5\n"
                  "p0=-0.5,-0.5,-1,1\np1=0.5,-0.5,-1,1\np2=-0.5,-0.5,1,1\np3=0.5,-0.5,1,1\np4=0,0.5,0,1\n"
                  "b0=0,1\nb1=0,2\nb2=1,3\nb3=2,3\nb4=0,4\nb5=1,4\nb6=2,4\nb7=3,4\n"
                  "f0=0,1,3,2,1,0\nt1=0,1,4,1,0\nw0=0,2,0.5,0.4,12,0\nw1=1,3,0.5,0.4,12,0\ns0=0,0,0\n"
                  "[gap]\ntype=vehicle\nparent=overrosa:custom\nmass=5\np1=0,0,0,1\n"
                  "[short]\ntype=vehicle\nparent=overrosa:custom\nmass=5\np0=0,0,0,1\np1=0,0,0.05,1\np2=1,0,0,1\np3=0,1,0,1\nb0=0,1\nb1=0,2\nb2=0,3\nt0=0,2,3,1,0\n"
                  "[missing]\ntype=vehicle\nparent=overrosa:custom\nmass=5\np0=0,0,0,1\np1=1,0,0,1\np2=0,1,0,1\np3=0,0,1,1\nb0=0,1\nb1=0,2\nb2=0,9\nt0=0,1,2,1,0\n"
                  "[mixed]\ntype=vehicle\nparent=overrosa:town\np0=0,0,0,1\n"
                  "[nomass]\ntype=vehicle\nparent=overrosa:custom\np0=0,0,0,1\np1=1,0,0,1\np2=0,1,0,1\np3=0,0,1,1\nb0=0,1\nb1=0,2\nb2=0,3\nt0=0,1,2,1,0\n"
                  "[prop_shop]\ntype=vehicle\nparent=overrosa:custom\nmass=5\nshop=overrosa:cars\np0=0,0,0,1\np1=1,0,0,1\np2=0,1,0,1\np3=0,0,1,1\nb0=0,1\nb1=0,2\nb2=0,3\nt0=0,1,2,1,0\n"
                  "[tuned]\ntype=vehicle\nparent=overrosa:town\naxle_front=0.5\nwheel.ride_height=0.25\n");
    make_mod("props", "all.ini", text);
    check("the props mod is set", asset_mods_set(ids, 1) == 1);
    count = vehicle_mods_reload();
    check("a crate, a cart and a tuned car are good and six bodies are refused", count == 3 && mod_files_build()->issues.count == 6);
    crate = &sr_objecttypes[CONTENT_OBJECT_TYPES_BASE];
    tuned = &sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 2];
    base = &sr_objecttypes[0];
    check("the crate has the shape of its keys", crate->num_particles == 8 && crate->num_bonds == 28 && crate->num_faces == 6 &&
                                                     crate->num_frame_particles == 8 && crate->state == 0 && crate->num_wheels == 0 &&
                                                     strcmp(crate->name, "Crate") == 0);
    check("the cart has wheels and a seat", sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 1].num_wheels == 2 &&
                                                sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 1].num_seats == 1 &&
                                                sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 1].state == 1 &&
                                                sr_objecttypes[CONTENT_OBJECT_TYPES_BASE + 1].num_faces == 2);
    check("the axle key moves the front wheels", fabsf(tuned->wheels[0].pos.z - base->wheels[0].pos.z) > 0.1f &&
                                                     fabsf(tuned->wheels[2].pos.z - base->wheels[2].pos.z) < 0.0001f);
    check("the wheel ride key sets the height", fabsf(tuned->wheels[0].ride_height - 0.25f) < 0.0001f &&
                                                    fabsf(base->wheels[0].ride_height + 0.125f) < 0.0001f);
    check("a base car after the tuned one is not tuned", fabsf(sr_objecttypes[2].wheels[0].ride_height + 0.125f) < 0.0001f);

    /* A drop: the crate is a rigid body that falls and keeps its shape. */
    {
        vec3 pos = {0.0f, 50.0f, 0.0f}, vel = {0.0f, 0.0f, 0.0f}, rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        int object = createobject(CONTENT_OBJECT_TYPES_BASE, &pos, &vel, rot, 0), step, p;
        const Object *o = &sr_objects[object];
        float before = sr_particles[o->particles[0]].pos.y, d;
        const vec3 *a, *b;

        check("an object of the crate type is made", object >= 0 && o->num_particles == 8);
        sr_data_numofstaticbonds = sr_numofbonds;
        for (step = 0; step < 120; step++) {
            particlesimulation();
            objectsimulation();
            bondsimulation2();
        }
        for (p = 0; p < o->num_particles; p++)
            ok &= isfinite(sr_particles[o->particles[p]].pos.x) && isfinite(sr_particles[o->particles[p]].pos.y) &&
                  isfinite(sr_particles[o->particles[p]].pos.z);
        check("the crate stays finite", ok);
        check("the crate falls", sr_particles[o->particles[0]].pos.y < before);
        a = &sr_particles[o->particles[0]].pos;
        b = &sr_particles[o->particles[1]].pos;
        d = sqrtf((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y) + (a->z - b->z) * (a->z - b->z));
        check("the crate keeps the length of an edge", fabsf(d - 1.0f) < 0.1f);
    }
    /* The cart has 5 particles and 2 wheels. A base car has 8 or more and 4. */
    {
        vec3 pos = {40.0f, 50.0f, 0.0f}, rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, before;
        int object = createobject(CONTENT_OBJECT_TYPES_BASE + 1, &pos, NULL, rot, 0);
        Object *o = &sr_objects[object];

        check("the last wheels of the cart drive", object >= 0 && o->num_driven == 2 && o->driven_wheels[0] == 0 && o->driven_wheels[1] == 1);
        before = sr_particles[0].vel;
        applydamageobject(object, 10000);
        check("the end of the cart moves no particle of another body",
              o->health < 1 && memcmp(&before, &sr_particles[0].vel, sizeof before) == 0);
    }
    asset_mods_set(ids, 0);
    vehicle_mods_reload();
}

/* The base "trailer": the trailer of the game with a scale, no engine, and no shop or traffic. */
static void test_trailer(void)
{
    const char *ids[1] = {"hauler"};
    const ObjectType *plain, *wide, *base = &sr_objecttypes[10];
    int count, first;

    memset(sr_objecttypes, 0, sizeof sr_objecttypes);
    setupobjecttypes();
    make_mod("hauler", "all.ini",
             "[plain]\ntype=vehicle\nparent=overrosa:trailer\n"
             "[wide]\ntype=vehicle\nparent=overrosa:trailer\ntitle=Wide trailer\nscale=1.2,1,0.8\nmass=6000\nwheel.mass=60\n"
             "[powered]\ntype=vehicle\nparent=overrosa:trailer\ndrive.power=2\n"
             "[sold]\ntype=vehicle\nparent=overrosa:trailer\nshop=overrosa:cars\n"
             "[cabin]\ntype=vehicle\nparent=overrosa:trailer\ncabin=2\n");
    check("the hauler mod is set", asset_mods_set(ids, 1) == 1);
    count = vehicle_mods_reload();
    check("the server reads two trailers and refuses three", count == 2 && mod_files_build()->issues.count == 3);
    first = vehicle_mods_find("hauler", "plain");
    check("the numbers follow the order of the file", first == CONTENT_OBJECT_TYPES_BASE && vehicle_mods_find("hauler", "wide") == first + 1);
    plain = &sr_objecttypes[first];
    wide = &sr_objecttypes[first + 1];
    check("a trailer with no change is the base trailer", plain->num_particles == base->num_particles && plain->num_bonds == base->num_bonds &&
                                                              plain->num_faces == base->num_faces && plain->num_wheels == base->num_wheels &&
                                                              memcmp(plain->particles, base->particles,
                                                                     (size_t)base->num_particles * sizeof base->particles[0]) == 0 &&
                                                              plain->mass == base->mass && plain->price == base->price);
    check("a trailer has no engine and no seat", plain->state == 0 && plain->num_seats == 0 && wide->state == 0);
    check("the scale and the mass of the record", fabsf(extent(wide) / extent(base) - 0.8f) < 0.001f && fabsf(wide->mass - 6000.0f) < 0.01f &&
                                                      strcmp(wide->name, "Wide trailer") == 0);
    check("the wheel mass of the record", fabsf(wide->wheels[0].mass - 60.0f) < 0.0001f);
    check("the base trailer is not changed", base->state == 0 && strcmp(base->name, "Trailer") == 0 && base->price == 1000);

    {
        vec3 pos = {0.0f, 50.0f, 0.0f}, vel = {0.0f, 0.0f, 0.0f}, rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        int object = createobject(first + 1, &pos, &vel, rot, 0), step, p, ok = 1;
        const Object *o = &sr_objects[object];

        check("an object of the trailer type is made", object >= 0 && o->type == first + 1);
        sr_data_numofstaticbonds = sr_numofbonds;
        for (step = 0; step < 60; step++) {
            particlesimulation();
            objectsimulation();
            bondsimulation2();
        }
        for (p = 0; p < o->num_particles; p++)
            ok &= isfinite(sr_particles[o->particles[p]].pos.x) && isfinite(sr_particles[o->particles[p]].pos.y) &&
                  isfinite(sr_particles[o->particles[p]].pos.z);
        check("the trailer stays finite in a fall", ok);
    }
    asset_mods_set(ids, 0);
    vehicle_mods_reload();
}

/* Give three corners of a vehicle a speed to its center, as a bullet of a mod does, and run 40 ticks. Return the highest speed of a corner in the last
 * tick, or -1 when a number is not finite. */
static float hit_corners(int type, int first, float speed)
{
    vec3 pos = {0.0f, 50.0f, 0.0f}, vel = {0.0f, 0.0f, 0.0f}, rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const int object = createobject(type, &pos, &vel, rot, 0);
    const Object *o = &sr_objects[object];
    float most = 0.0f;
    int k, step;

    if (object < 0)
        return -1.0f;
    for (k = 0; k < 3; k++) {
        Particle *p = &sr_particles[o->particles[(first + k) % o->num_particles]];

        subtractvectors(&p->vel, &pos, &p->pos);
        normalizevector(&p->vel, &p->vel);
        scalevector(&p->vel, &p->vel, speed);
    }
    sr_data_numofstaticbonds = sr_numofbonds;
    for (step = 0; step < 40; step++) {
        particlesimulation();
        objectsimulation();
        bondsimulation2();
    }
    for (k = 0; k < o->num_particles && most >= 0.0f; k++) {
        const Particle *p = &sr_particles[o->particles[k]];
        const float now = vectorlength(&p->vel);

        if (!isfinite(now) || !isfinite(p->pos.x + p->pos.y + p->pos.z))
            most = -1.0f;
        else if (now > most)
            most = now;
    }
    deleteobject(object);
    return most;
}

/* The two highest speeds that a mod can give a corner. */
static void test_hits(void)
{
    static const float speeds[] = {PART_SPEED_LIMIT, VEHICLE_SPEED_LIMIT};
    int i;

    memset(sr_objecttypes, 0, sizeof sr_objecttypes);
    setupobjecttypes();
    for (i = 0; i < 2; i++) {
        const float car = hit_corners(0, 0, speeds[i]), van = hit_corners(8, 4, speeds[i]);

        check("a vehicle holds the hit of a mod", car >= 0.0f && car < speeds[i] && van >= 0.0f && van < speeds[i]);
    }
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
    test_game_things();
    test_keys();
    test_custom();
    test_trailer();
    test_hits();
    if (failures == 0)
        puts("vehicle mods tests passed");
    return failures == 0 ? 0 : 1;
}
