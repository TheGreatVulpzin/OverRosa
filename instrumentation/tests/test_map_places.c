/* The zones, the spawn points and the placements in the game (src/game/map_places.h, zones.h, spawn_points.h, placements.h). The world has no map, so
 * the test tells the buildings itself, and a vehicle finds no ground. */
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
#include "block_mesh.h"
#include "bullets.h"
#include "city_chunks.h"
#include "effect_mods.h"
#include "gun_rules.h"
#include "humans.h"
#include "item_containers.h"
#include "item_mods.h"
#include "items.h"
#include "map_places.h"
#include "object_types.h"
#include "objects.h"
#include "placements.h"
#include "prop_mods.h"
#include "props.h"
#include "shops.h"
#include "spawn_points.h"
#include "sr_os.h"
#include "statuses.h"
#include "vectors.h"
#include "vehicle_mods.h"
#include "zones.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

#define THING "mass=1\nsize=0.2,0.2,0.2\n"
#define CELL 4.0f
#define HIP 25.0f
#define SECOND 60

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

static int is_near(float a, float b)
{
    return fabsf(a - b) < 0.01f;
}

/* ---- the output ---- */

static int messages, warnings, last_player;
static char last_text[256], last_warning[MESSAGE_SIZE];

static void show_message(int player, const char *text)
{
    messages++;
    last_player = player;
    snprintf(last_text, sizeof last_text, "%s", text);
}

static void take_warning(const char *text)
{
    warnings++;
    snprintf(last_warning, sizeof last_warning, "%s", text);
}

static int has_records(int player)
{
    return player == 0;
}

static int was_told(const char *text)
{
    const int told = messages == 1 && strcmp(last_text, text) == 0;

    messages = 0;
    return told;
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

/* The game gives the sizes and the areas after the turn, and the points before it. */
static void add_buildings(void)
{
    static const BuildingAnchor points[2] = {{"counter", 0, {0.5f, 0.25f, 1.5f}, 0}, {"area3", 0, {1.0f, 0.0f, 1.0f}, 0}};
    BuildingArea areas[MAP_AREAS];
    MapBuilding diner = {"diner", "restaurant", "", 70, 10, 3, 5, 2, 1, points, 2, areas};
    const MapBuilding bar = {"bar1", "", "", 10, 10, 5, 3, 1, 0, NULL, 0, NULL};
    const MapBuilding clinic = {"clinic", "st_mary", "hospital", 30, 10, 5, 3, 1, 0, NULL, 0, areas};

    memset(areas, 0, sizeof areas);
    areas[0].x = 1;
    areas[0].size_x = 2;
    areas[0].size_z = 1;
    areas[1].size_x = -1;
    areas[1].size_z = 4;
    map_places_add(&diner);
    map_places_add(&bar);
    map_places_add(&clinic);
}

static void reload(void)
{
    static const char *const ids[1] = {"act"};

    asset_mods_set((const char **)ids, 1);
    item_mods_reload();
    vehicle_mods_reload();
    prop_mods_reload();
    effect_mods_reload();
    map_places_reload();
    actions_reload();
    shops_reload();
    zones_reload();
    placements_reload();
}

static void start(void)
{
    int i;

    memset(sr_players, 0, sizeof(Player) * 3);
    memset(sr_items, 0, sizeof(Item) * SR_ITEM_CAPACITY);
    memset(sr_humans, 0, sizeof(Human) * 3);
    memset(sr_objects, 0, sizeof(Object) * SR_OBJECT_CAPACITY);
    for (i = 0; i < 2; i++) {
        sr_players[i].active = 1;
        sr_players[i].money = 1000;
        sr_players[i].team = -1;
        sr_players[i].human_id = i;
        sr_humans[i].active = 1;
        sr_humans[i].player_id = i;
        sr_humans[i].health = 100;
        sr_humans[i].vehicle_id = -1;
        sr_humans[i].pos = (vec3){-500.0f, HIP, -500.0f - 10.0f * (float)i};
        zones_human_created(i);
    }
    warnings = messages = 0;
}

static void load(const char *text)
{
    write_file("overrosa/mods/act/content/all.ini", text);
    map_places_clear();
    add_buildings();
    start();
    reload();
}

static void ticks(int count)
{
    int i;

    for (i = 0; i < count; i++) {
        actions_tick();
        zones_tick();
        placements_tick();
        statuses_tick();
        sr_data_numofevents = 0;
    }
}

static void stand(int human, float x, float z)
{
    sr_humans[human].pos = (vec3){x, HIP, z};
    ticks(6);
}

static int count_items(const char *name)
{
    const int type = item_mods_find("act", name);
    int i, count = 0;

    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        count += sr_items[i].active != 0 && sr_items[i].type == type;
    return count;
}

static int first_item(const char *name)
{
    const int type = item_mods_find("act", name);
    int i;

    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active != 0 && sr_items[i].type == type)
            return i;
    return -1;
}

static int find(MapPlaceList *list, const char *location)
{
    map_places_free(list);
    return map_places_find(list, "act", location);
}

/* ---- the tests ---- */

static void test_names(void)
{
    MapPlaceList list = {0};
    const vec3 in_area = {71.0f * CELL + 0.5f, HIP, 40.5f}, next_to_it = {70.0f * CELL + 3.5f, HIP, 40.5f};

    load("[kitchen]\ntype=zone\nlocation=restaurant.area1\n[yard]\ntype=zone\nposition=100, 30, 200\nsize=10, 3, 2\nheading=90\n"
         "[ring]\ntype=zone\nposition=300, 300\nradius=5\n"
         "[a]\ntype=zone\nlocation=b\n[b]\ntype=zone\nlocation=a, a, bar1\n[restaurant]\ntype=zone\nlocation=restaurant, bar1\nsize=1, 1, 1\n");
    check("a whole building", find(&list, "overrosa:bar1") == 1 && list.items[0].kind == MAP_PLACE_BOX && is_near(list.items[0].width, 20.0f) && is_near(list.items[0].height, 4.0f) &&
                                  is_near(list.items[0].pos.x, 50.0f) && is_near(list.items[0].pos.y, 24.0f));
    check("an area of a building", find(&list, "diner.area1") == 1 && map_place_has(&list.items[0], &in_area) && !map_place_has(&list.items[0], &next_to_it));
    check("a zone gives a name to an area", find(&list, "kitchen") == 1 && map_place_has(&list.items[0], &in_area));
    check("an area with a bad size is no place", find(&list, "diner.area2") == 0 && find(&list, "diner.area17") == 0 && find(&list, "diner.area9") == 0);
    check("a point can have the name of an area", find(&list, "diner.area3") == 1 && list.items[0].kind == MAP_PLACE_POINT);
    check("the zone of a kind of building", find(&list, "overrosa:hospital") == 1 && find(&list, "overrosa:bar") == 1 && find(&list, "overrosa:guns") == 0);
    check("the label and the kind of a building", find(&list, "st_mary") == 1 && find(&list, "hospital") == 1 && find(&list, "clinic@30,10") == 1 && find(&list, "clinic@31,10") == 0);
    check("a zone with the name of a label", find(&list, "restaurant") == 2 && is_near(list.items[0].width, 1.0f));
    check("zones that name each other", find(&list, "a") == 1 && find(&list, "b") == 1);
    check("the box of a zone turns", find(&list, "yard") == 1 && map_place_has(&list.items[0], &(vec3){100.0f, 31.0f, 204.5f}) &&
                                         !map_place_has(&list.items[0], &(vec3){104.5f, 31.0f, 200.0f}) && !map_place_has(&list.items[0], &(vec3){100.0f, 34.0f, 200.0f}));
    check("a round zone", find(&list, "ring") == 1 && map_place_has(&list.items[0], &(vec3){303.0f, 90.0f, 303.0f}) && !map_place_has(&list.items[0], &(vec3){304.0f, 25.0f, 304.0f}));
    map_places_free(&list);
}

static void test_position(void)
{
    MapPlaceList list = {0};

    load("[door]\ntype=spawn_point\nlocation=diner\nposition=1, 2\nheading=90\n");
    /* The middle of the building is 286, 50. One turn takes x to z, and z to the smaller x. */
    check("the position from the middle of a building", find(&list, "door") == 1 && is_near(list.items[0].pos.x, 286.0f - 2.0f) && is_near(list.items[0].pos.z, 50.0f + 1.0f));
    check("the heading of the building counts", list.count == 1 && is_near(list.items[0].heading, 3.14159f));
    map_places_free(&list);
}

static void test_events(void)
{
    static const vec3 rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const vec3 at = {900.0f, 25.0f, 900.0f}, still = {0.0f, 0.0f, 0.0f};
    int type, thing;

    load("[soda]\ntype=item\n" THING "[crate]\ntype=prop\nmass=30\nsize=1, 1, 1\nmodel=overrosa:key\n"
         "[in]\ntype=action\naction=message\nmessage=in\n[out]\ntype=action\naction=message\nmessage=out\n"
         "[bar]\ntype=zone\nlocation=overrosa:bar\nenter_action=in\nleave_action=out\n"
         "[rich]\ntype=zone\nlocation=diner\ncondition=money>=2000\nenter_action=in\nleave_action=out\n"
         "[goal]\ntype=zone\nposition=900, 900\nradius=5\ntriggered_by=all\nenter_action=in\nleave_action=out\n"
         "[road]\ntype=zone\nposition=700, 700\nradius=5\ntriggered_by=driver\nenter_action=in\n"
         "[belt]\ntype=zone\nposition=500, 500\nradius=5\ntriggered_by=item\nenter_action=in\nleave_action=out\n"
         "[nowhere]\ntype=zone\nlocation=moon\nstatus=none\nenter_action=in\n");
    check("the console tells of a zone with no place", warnings == 1 && strcmp(last_warning, "act: [nowhere] location: no such place on this map, the zone does nothing") == 0);
    stand(0, 50.0f, 46.0f);
    check("a player comes in", was_told("in") && last_player == 0);
    ticks(20);
    check("one time only", messages == 0);
    stand(1, 51.0f, 46.0f);
    check("each player has an own event", was_told("in") && last_player == 1);
    stand(0, 0.0f, 0.0f);
    check("a player goes out", was_told("out") && last_player == 0);
    sr_humans[1].health = 0;
    ticks(6);
    check("a dead player goes out with no event", messages == 0);
    stand(0, 286.0f, 50.0f);
    check("the condition is false", messages == 0);
    sr_players[0].money = 2000;
    ticks(6);
    check("the condition is true", was_told("in"));
    sr_players[0].money = 1;
    ticks(6);
    check("the condition ends", was_told("out"));

    thing = createitem(item_mods_find("act", "soda"), &at, &still, rot);
    linkitem((uint32_t)thing, UINT32_MAX, 0, 0);
    linkitem((uint32_t)thing, UINT32_MAX, UINT32_MAX, 0);
    sr_items[thing].pos = at;
    actions_item_tick(thing);
    ticks(6);
    check("an item with no owner has no player to tell", messages == 0);
    type = prop_catalog_find(prop_mods_catalog(), "act", "crate");
    thing = createobject(type, &at, &still, rot, 0);
    actions_object_owner(thing, 1);
    sr_humans[1].health = 100;
    sr_humans[1].pos.x = -500.0f;
    ticks(6);
    check("a thing tells its owner", was_told("in") && last_player == 1);
    sr_humans[0].vehicle_id = thing;
    sr_humans[0].vehicle_seat = 1;
    stand(0, 700.0f, 700.0f);
    check("a passenger is no driver", messages == 0);
    sr_humans[0].vehicle_seat = 0;
    ticks(6);
    check("a driver", was_told("in") && last_player == 0);
    sr_humans[0].vehicle_id = -1;
    stand(0, 500.0f, 500.0f);
    stand(0, 0.0f, 0.0f);
    check("a zone for items has no event of a player", messages == 0);
}

static void test_status(void)
{
    int calm, wet;

    load("[calm]\ntype=status\nwalk_scale=0.5\n[wet]\ntype=status\nduration=2s\n"
         "[a]\ntype=zone\nposition=100, 100\nradius=10\nstatus=calm\n[b]\ntype=zone\nposition=115, 100\nradius=10\nstatus=calm\nallow_weapons=no\n"
         "[pool]\ntype=zone\nposition=300, 100\nradius=10\nstatus=wet\n");
    calm = status_find("act", "calm");
    wet = status_find("act", "wet");
    stand(0, 100.0f, 100.0f);
    check("the zone gives its status", human_has_status(0, calm) && !human_has_status(1, calm) && zones_allow_weapons(0));
    stand(0, 107.0f, 100.0f);
    check("two zones", human_has_status(0, calm) && !zones_allow_weapons(0) && zones_allow_weapons(1));
    stand(0, 115.0f, 100.0f);
    check("the other zone keeps the status", human_has_status(0, calm));
    stand(0, 0.0f, 0.0f);
    check("the last zone takes it away", !human_has_status(0, calm) && zones_allow_weapons(0));
    human_status_add(0, calm, 0);
    stand(0, 100.0f, 100.0f);
    stand(0, 0.0f, 0.0f);
    check("a status that the player had stays", human_has_status(0, calm));
    stand(0, 300.0f, 100.0f);
    ticks(5 * SECOND);
    check("a status with a time goes on inside", human_has_status(0, wet));
    stand(0, 0.0f, 0.0f);
    ticks(SECOND);
    check("it goes on for its time", human_has_status(0, wet));
    ticks(2 * SECOND);
    check("it runs out", !human_has_status(0, wet));
}

static void test_hospital(void)
{
    load("[soda]\ntype=item\n" THING);
    check("the hospitals of the game", zones_in_hospital(&sr_humans[0]) == -1);
    load("[clinic]\ntype=patch\npatch=overrosa:hospital\nlocation=diner\n");
    sr_humans[0].pos = (vec3){286.0f, HIP, 50.0f};
    check("a mod moves the hospital", zones_in_hospital(&sr_humans[0]) == 1 && zones_in_hospital(&sr_humans[1]) == 0);
}

static void test_starts(void)
{
    CityChunks *city = (CityChunks *)city_loaded_chunks();
    vec3 pos;
    float heading;

    load("[plain]\ntype=spawn_point\nposition=1, 1\n");
    check("the start of the game", !spawn_start(&pos, &heading));
    load("[game]\ntype=patch\npatch=overrosa:world_start\nplayer_start=no\n[square]\ntype=spawn_point\nposition=100, 30, 200\nheading=90\nplayer_start=yes\n");
    check("a start of a mod", spawn_start(&pos, &heading) && is_near(pos.x, 100.0f) && is_near(pos.y, 30.0f + SPAWN_HIP) && is_near(heading, 1.5708f));
    sr_humans[0].pos = pos;
    check("a player comes in when the place is taken", spawn_start(&pos, &heading) && is_near(pos.x, 100.0f));
    city->spawn_count = 1;
    strcpy(city->spawns[0].name, "gate");
    city->spawns[0].kind = 0;
    city->spawns[0].pos[0] = 640.0f;
    city->spawns[0].pos[1] = 24.0f;
    city->spawns[0].pos[2] = 10.0f;
    load("[soda]\ntype=item\n" THING);
    check("a map has its own start", spawn_start(&pos, &heading) && is_near(pos.x, 640.0f));
    load("[at_gate]\ntype=zone\nlocation=gate\nradius=3\n");
    {
        MapPlaceList list = {0};

        check("a point of the map has a name", find(&list, "at_gate") == 1 && is_near(list.items[0].pos.x, 640.0f) && is_near(list.items[0].radius, 3.0f));
        map_places_free(&list);
    }
    city->spawn_count = 0;
}

static void test_placements(void)
{
    CityChunks *city = (CityChunks *)city_loaded_chunks();
    int item, i;

    load("[soda]\ntype=item\n" THING "[box]\ntype=item\nmass=1\nsize=0.5,0.5,0.5\ncontainer.slots=2\n[crate]\ntype=prop\nmass=30\nsize=1, 1, 1\nmodel=overrosa:key\n"
         "[drink]\ntype=placement\nentity=soda\nlocation=diner.counter\nrespawn_time=2s\nmax_count=2\n"
         "[safe]\ntype=placement\nentity=box\nposition=100, 100\nlocked=yes\n[crates]\ntype=placement\nentity=crate\nposition=200, 24, 200\nlocked=yes\nrespawn_time=1s\n"
         "[lost]\ntype=placement\nentity=soda\nlocation=moon\n");
    check("the console tells of a thing with no place", warnings == 1 && strstr(last_warning, "[lost] location: no such place on this map, nothing appears") != NULL);
    warnings = 0;
    placements_start();
    item = first_item("soda");
    check("the things of the round", count_items("soda") == 1 && count_items("box") == 1 && item >= 0 && sr_objects[0].active != 0);
    check("the console tells of a thing with no lock", warnings == 1 && strstr(last_warning, "[crates] locked: the entity has no lock") != NULL);
    check("a locked container", item_container_is_locked(first_item("box")));
    if (item < 0)
        return;
    check("the point after the turn of the building", is_near(sr_items[item].pos.x, 280.0f + 6.0f) && is_near(sr_items[item].pos.z, 42.0f));
    check("a crate stands on the ground", is_near(sr_objects[0].pos.y, 24.0f + actions_object_height(sr_objects[0].type)));
    ticks(5 * SECOND);
    check("a thing at its place is enough", count_items("soda") == 1 && placements_holds(item));
    linkitem((uint32_t)item, UINT32_MAX, 0, 0);
    ticks(SECOND);
    check("the next one needs its time", count_items("soda") == 1 && !placements_holds(item));
    ticks(2 * SECOND);
    check("the next one comes", count_items("soda") == 2);
    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active != 0 && sr_items[i].type == sr_items[item].type && i != item)
            linkitem((uint32_t)i, UINT32_MAX, 0, 1);
    ticks(5 * SECOND);
    check("no more than max_count", count_items("soda") == 2);
    deleteitem(item);
    ticks(3 * SECOND);
    check("one goes, and one comes", count_items("soda") == 2);
    sr_objects[0].active = 0;
    sr_humans[1].pos = sr_objects[0].pos;
    ticks(3 * SECOND);
    check("a crate waits for its room", sr_objects[0].active == 0);
    sr_humans[1].pos.x += 50.0f;
    ticks(SECOND);
    check("the crate comes back", sr_objects[0].active != 0);

    city->place_count = 2;
    strcpy(city->places[0].key, "act:soda");
    strcpy(city->places[1].key, "bandage");
    start();
    placements_start();
    check("the objects of the map file", count_items("soda") == 2 && sr_items[1].active != 0 && sr_items[1].type == item_catalog_resolve(item_mods_catalog(), MOD_GAME, "bandage"));
    city->place_count = 0;
}

static void test_actions(void)
{
    int i, held;
    vec3 bone;

    load("[soda]\ntype=item\n" THING
         "[door]\ntype=spawn_point\nposition=100, 30, 200\n[go]\ntype=action\naction=teleport\ndestination=door\n[drop]\ntype=action\naction=spawn\nentity=soda\nlocation=door\n"
         "[lost]\ntype=action\naction=teleport\ndestination=moon\n");
    check("the console tells of an action with no place", warnings == 1 && strcmp(last_warning, "act: [lost] destination: no such place on this map, the action fails") == 0);
    check("a spawn at a place", actions_run(actions_find("act", "drop"), 0, 0) && first_item("soda") >= 0 && is_near(sr_items[first_item("soda")].pos.x, 100.0f));
    held = first_item("soda");
    linkitem((uint32_t)held, UINT32_MAX, 0, 0);
    for (i = 0; i < 15; i++)
        sr_humans[0].bones[i].pos = (vec3){-500.0f, HIP + (float)i * 0.1f, -500.0f};
    sr_items[held].pos = sr_humans[0].pos;
    check("a teleport to no place fails", !actions_run(actions_find("act", "lost"), 0, 0) && is_near(sr_humans[0].pos.x, -500.0f));
    check("a teleport", actions_run(actions_find("act", "go"), 0, 0) && is_near(sr_humans[0].pos.x, 100.0f));
    bone = sr_humans[0].bones[14].pos;
    check("the whole body and the items come", is_near(bone.x, 100.0f) && is_near(bone.y, 30.0f + SPAWN_HIP + 1.4f) && is_near(sr_items[held].pos.x, 100.0f));
    check("another player finds the place taken", !actions_run(actions_find("act", "go"), 1, 0));
    sr_humans[1].vehicle_id = 0;
    sr_humans[0].pos.x = 0.0f;
    check("a player in a vehicle stays", !actions_run(actions_find("act", "go"), 1, 0));
}

static void test_shops(void)
{
    load("[soda]\ntype=item\n" THING "[one]\ntype=shop\nlocation=corner\nbuy_list=soda\n[two]\ntype=shop\nlocation=diner, corner\nbuy_list=soda\n"
         "[corner]\ntype=zone\nlocation=diner.area1\n[night]\ntype=shop\nlocation=corner\nbuy_list=soda\nopen_hours=20..6\n");
    check("a shop in a zone", shops_place_count(1) == 1 && shops_place_count(2) == 2);
    check("the console tells of two shops at one place", warnings == 2 && strcmp(last_warning, "act: [night] location: shop \"act:one\" has the same place, only that one opens there") == 0);
}

int main(void)
{
    static const ActionOutput output = {NULL, show_message, NULL, NULL, NULL, has_records, take_warning};

    if (!sv_record_memory_init())
        return 1;
    x87_init();
    sr_server = 1;
    _mkdir("build");
    _mkdir("build/map_places_test");
    if (_chdir("build/map_places_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    _mkdir("overrosa/mods/act");
    _mkdir("overrosa/mods/act/content");
    write_file("overrosa/mods/act/mod.ini", "id=act\nname=Places\nversion=1\nformat=2\nrequired=yes\n");
    setupobjecttypes();
    setupbullettypes();
    setupitemtypes();
    actions_set_output(&output);
    test_names();
    test_position();
    test_events();
    test_status();
    test_hospital();
    test_starts();
    test_placements();
    test_actions();
    test_shops();
    printf("map_places: %d failures\n", failures);
    return failures != 0;
}
