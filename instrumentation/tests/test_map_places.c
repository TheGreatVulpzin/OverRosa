/* The locations, the spawn points and the placements in the game (src/game/map_places.h, locations.h, spawn_points.h, placements.h). The world has no map, so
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
#include "area.h"
#include "assets.h"
#include "block_mesh.h"
#include "building_roles.h"
#include "buildings.h"
#include "bullets.h"
#include "city.h"
#include "city_chunks.h"
#include "effect_mods.h"
#include "gun_rules.h"
#include "humans.h"
#include "item_containers.h"
#include "item_mods.h"
#include "item_parts.h"
#include "items.h"
#include "logic.h"
#include "locations.h"
#include "map_buildings.h"
#include "map_places.h"
#include "map_read.h"
#include "mission_mods.h"
#include "object_types.h"
#include "objects.h"
#include "placements.h"
#include "prop_mods.h"
#include "props.h"
#include "shops.h"
#include "spawn_points.h"
#include "sr_os.h"
#include "statuses.h"
#include "teams.h"
#include "vectors.h"
#include "vehicle_mods.h"
#include "wire.h"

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

static WireTeam team_told[8];
static int team_told_count, tell_fails;

static int show_team(int player, const WireTeam *team)
{
    if (tell_fails || player != 0)
        return 0;
    if (team_told_count < 8)
        team_told[team_told_count] = *team;
    team_told_count++;
    return 1;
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
    MapBuilding diner = {"diner", "restaurant", "", 70, 10, 3, 5, 2, 1, points, 2, areas, -1, NULL, 0, 0};
    const MapBuilding bar = {"bar1", "", "", 10, 10, 5, 3, 1, 0, NULL, 0, NULL, -1, NULL, 0, 0};
    const MapBuilding clinic = {"clinic", "st_mary", "hospital", 30, 10, 5, 3, 1, 0, NULL, 0, areas, -1, NULL, 0, 0};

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
    teams_reload();
    actions_reload();
    shops_reload();
    locations_reload();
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
        locations_human_created(i);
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
        locations_tick();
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

/* ---- the city with buildings of files ---- */

/* A file with a wall in the last corner, so it has this size. */
static void write_building(const char *name, int size_x, int size_z, int floors)
{
    memset(&sr_data_building, 0, sizeof sr_data_building);
    snprintf(sr_data_building.name, sizeof sr_data_building.name, "%s", name);
    sr_data_building.size_x = size_x;
    sr_data_building.size_z = size_z;
    sr_data_building.floors = floors;
    sr_data_building.cells[((floors - 1) * 64 + size_z - 1) * 64 + size_x - 1].outer = 0x40000000u;
    building_save(name);
}

static void add_to_city(const char *name, int x, int z, int turns)
{
    LevelBuilding *b = &sr_data_level_editor.buildings[sr_data_level_editor.num_buildings++];

    memset(b, 0, sizeof *b);
    snprintf(b->name, sizeof b->name, "%s", name);
    b->x = x;
    b->z = z;
    b->turns = turns;
}

static void make_city(void)
{
    static const struct {
        const char *name;
        int size_x, size_z, floors;
    } files[] = {{"factory", 4, 3, 2}, {"office1", 5, 3, 1}, {"aoffice1", 5, 5, 2}, {"base1", 6, 6, 1}, {"hut", 2, 3, 1}, {"tower", 7, 7, 20}, {"high", 2, 2, 60}};
    size_t i;

    sr_data_file_read = (SrFileTransfer)fread;
    sr_data_file_write = (SrFileTransfer)fwrite;
    _mkdir("data");
    _mkdir("data/building");
    for (i = 0; i < sizeof files / sizeof files[0]; i++)
        write_building(files[i].name, files[i].size_x, files[i].size_z, files[i].floors);
    sr_data_level_editor.num_buildings = 0;
    add_to_city("factory", 100, 20, 1);
    add_to_city("office1", 200, 20, 0);
    add_to_city("aoffice1", 300, 20, 2);
    add_to_city("base1", 20, 200, 0);
    add_to_city("office1", 220, 20, 0);
    sr_data_city.num_intersections = 0;
    sr_data_city.num_roads = 0;
    city_addintersection(50, 5, 50);
    city_addintersection(90, 5, 50);
    city_addintersection(50, 5, 90);
    addcitystreet(0, 1, 3, 3, "Main");
    addcitystreet(0, 2, 3, 3, "Side");
}

/* The part of createlevel that places the buildings, with no walls. */
static int build_city(const char *text)
{
    int i, k, count;

    write_file("overrosa/mods/act/content/all.ini", text);
    start();
    reload();
    warnings = 0;
    map_places_clear();
    teams_level_begin();
    count = map_buildings_plan();
    for (i = 0; i < count; i++) {
        const PlannedBuilding *b = map_buildings_at(i);
        BuildingRole room;
        const BuildingRole *role;
        int kind, team;

        if (b->gone) {
            map_buildings_placed(b, NULL, NULL, 9);
            continue;
        }
        building_load(b->name, 0);
        building_setupbuild();
        for (k = b->turns; k > 0; k--)
            building_rotatefloorplan();
        role = map_buildings_role(b, building_loaded_chunks(), &room);
        kind = map_buildings_kind(b, role);
        team = teams_take_building(b, role, kind);
        if (team >= 0) {
            vec3 *min = TEAM_FIELD(team0_base_min, team), *max = TEAM_FIELD(team0_base_max, team);

            *min = (vec3){(float)b->x * 4.0f, 24.0f, (float)b->z * 4.0f};
            *max = (vec3){min->x + (float)sr_data_building.build_size_x * 4.0f, 28.0f, min->z + (float)sr_data_building.build_size_z * 4.0f};
        }
        map_buildings_placed(b, building_loaded_chunks(), role, kind);
    }
    map_places_level_changed();
    return count;
}

static int is_at(int number, const char *name, int x, int z, int turns)
{
    const PlannedBuilding *b = map_buildings_at(number);

    return !b->gone && strcmp(b->name, name) == 0 && b->x == x && b->z == z && b->turns == turns;
}

static int kind_of(int number)
{
    BuildingChunks none;
    BuildingRole room;

    memset(&none, 0, sizeof none);
    return map_buildings_kind(map_buildings_at(number), map_buildings_role(map_buildings_at(number), &none, &room));
}

/* ---- the tests ---- */

#define PLACE "type=location\n"

static void test_new_buildings(void)
{
    MapPlaceList list = {0};

    make_city();
    check("a city with no change", build_city("[a]\n" PLACE "location=office1\n") == 5 && is_at(0, "factory", 100, 20, 1) && is_at(3, "base1", 20, 200, 0));
    check("the kinds of the game", kind_of(0) == 9 && kind_of(2) == 10 && kind_of(3) == 0);

    check("a new building", build_city("[corner]\n" PLACE "position=724, 366\nbuilding=hut\nallow_weapons=false\n") == 6 && is_at(5, "hut", 180, 90, 0) && warnings == 0);
    check("the location is the building", find(&list, "corner") == 1 && is_near(list.items[0].width, 8.0f) && is_near(list.items[0].depth, 12.0f) &&
                                              is_near(list.items[0].pos.x, 724.0f) && is_near(list.items[0].pos.z, 366.0f));
    check("the name of the file leads to it", find(&list, "act:hut") == 1);
    stand(0, 725.0f, 362.0f);
    check("the rules count in the new building", !locations_allow_weapons(0) && locations_allow_weapons(1));

    check("a new building turns", build_city("[corner]\n" PLACE "position=724, 366\nheading=-90\nbuilding=hut\n") == 6 && is_at(5, "hut", 180, 91, 3));
    check("a place next to a building", build_city("[side]\n" PLACE "location=factory\nposition=40, 0\nbuilding=hut\n") == 6 && is_at(5, "hut", 100, 31, 1));
    check("a place at each building", build_city("[side]\n" PLACE "location=office1\nposition=0, 40\nbuilding=hut\n") == 7);
    check("a second base is only walls", build_city("[b]\n" PLACE "position=1600, 1600\nbuilding=overrosa:base1\n") == 6 && kind_of(5) == 9 && kind_of(3) == 0);

    check("a street is in the way", build_city("[b]\n" PLACE "position=280, 204\nbuilding=hut\n") == 5 && warnings == 1 &&
                                        strcmp(last_warning, "act: [b] building: \"hut\" (8 x 12 m) does not fit at 280, 204, a street is in the way") == 0);
    check("a crossing is in the way", build_city("[b]\n" PLACE "position=192, 200\nbuilding=hut\n") == 5 && strstr(last_warning, "a street") != NULL);
    check("a place next to the street is free", build_city("[b]\n" PLACE "position=280, 218\nbuilding=hut\n") == 6 && warnings == 0);
    check("a building is in the way", build_city("[b]\n" PLACE "position=804, 84\nbuilding=hut\n") == 5 && strstr(last_warning, "office1 is in the way") != NULL);
    check("the canal is in the way", build_city("[b]\n" PLACE "position=804, 580\nbuilding=hut\n") == 5 && strstr(last_warning, "the canal is in the way") != NULL);
    check("the edge of the map", build_city("[b]\n" PLACE "position=-40, 900\nbuilding=hut\n") == 5 && strstr(last_warning, "the edge of the map") != NULL);
    check("a building that is too high", build_city("[b]\n" PLACE "position=804, 900\nbuilding=high\n") == 5 && strstr(last_warning, "the edge of the map") != NULL);
    check("a file that is not there", build_city("[b]\n" PLACE "position=804, 900\nbuilding=shed\n") == 5 &&
                                          strcmp(last_warning, "act: [b] building: building \"shed\" not found, expected data/building/shed.sbb") == 0);
    check("two new buildings at one place", build_city("[a]\n" PLACE "position=804, 900\nbuilding=hut\n[b]\n" PLACE "position=804, 900\nbuilding=hut\n") == 6 && warnings == 1);
    map_places_free(&list);
}

static void test_changed_buildings(void)
{
    MapPlaceList list = {0};

    make_city();
    check("another building in the same place", build_city("[big]\n" PLACE "location=overrosa:aoffice1@300,20\nbuilding=tower\n") == 5 && is_at(2, "tower", 299, 19, 2) &&
                                                    warnings == 0 && kind_of(2) == 10);
    check("the old name leads to it", find(&list, "overrosa:aoffice1@300,20") == 1 && is_near(list.items[0].width, 28.0f));
    check("the new name, the kind and the location too", find(&list, "tower") == 1 && find(&list, "overrosa:office") == 1 && find(&list, "big") == 1);
    check("one of two", build_city("[big]\n" PLACE "location=office1@220,20\nheading=90\nbuilding=hut\n") == 5 && is_at(1, "office1", 200, 20, 0) &&
                            is_at(4, "hut", 221, 21, 1));
    check("each building with the name", build_city("[big]\n" PLACE "location=office1\nbuilding=hut\n") == 5 && is_at(1, "hut", 202, 20, 0) && is_at(4, "hut", 222, 20, 0));
    check("a location of the game", build_city("[big]\n" PLACE "location=overrosa:office\nbuilding=hut\n") == 5 && is_at(2, "hut", 302, 21, 2));
    check("a building that is too large stays out", build_city("[big]\n" PLACE "location=office1@220,20\nbuilding=tower\n[wall]\n" PLACE "position=868, 84\nbuilding=hut\n") == 6 &&
                                                        is_at(4, "tower", 219, 18, 0) && strstr(last_warning, "tower is in the way") == NULL);
    check("the base stays a base", build_city("[hq]\n" PLACE "location=base1\nbuilding=tower\n") == 5 && is_at(3, "tower", 20, 200, 0) && kind_of(3) == 0);
    check("a location of the mod is no building", build_city("[a]\n" PLACE "location=office1\n[b]\n" PLACE "location=a\nbuilding=hut\n") == 5 && warnings == 1 &&
                                                      strcmp(last_warning, "act: [b] location: no such building on this map, the building does not enter") == 0);

    check("a building goes away", build_city("[park]\n" PLACE "location=factory\nbuilding=none\nallow_weapons=false\n") == 5 && map_buildings_at(0)->gone && warnings == 0);
    check("its name leads to nothing, and the location to the empty place", find(&list, "overrosa:factory") == 0 && find(&list, "park") == 1 &&
                                                                                 is_near(list.items[0].width, 16.0f) && is_near(list.items[0].pos.x, 406.0f));
    stand(0, 406.0f, 88.0f);
    check("the rules count in the empty place", !locations_allow_weapons(0));
    check("the empty place is free", build_city("[park]\n" PLACE "location=factory\nbuilding=none\n[b]\n" PLACE "position=406, 88\nbuilding=hut\n") == 6 && warnings == 0);
    check("a base cannot go away", build_city("[b]\n" PLACE "location=base1\nbuilding=none\n") == 5 && !map_buildings_at(3)->gone && warnings == 1);
    check("the last change counts", build_city("[a]\n" PLACE "location=factory\nbuilding=none\n[b]\n" PLACE "location=factory\nbuilding=hut\n") == 5 && is_at(0, "hut", 100, 21, 1) &&
                                        strcmp(last_warning, "act: [b] building: location \"act:a\" changes the same building, only this one counts") == 0);
    check("the city has no change after the mod", build_city("[a]\n" PLACE "location=factory\n") == 5 && is_at(0, "factory", 100, 20, 1));
    sr_data_level_editor.num_buildings = 0;
    sr_data_city.num_intersections = sr_data_city.num_roads = 0;
    map_places_free(&list);
}

static void test_names(void)
{
    MapPlaceList list = {0};
    const vec3 in_area = {71.0f * CELL + 0.5f, HIP, 40.5f}, next_to_it = {70.0f * CELL + 3.5f, HIP, 40.5f};

    load("[kitchen]\ntype=location\nlocation=restaurant.area1\n[yard]\ntype=location\nposition=100, 30, 200\nsize=10, 3, 2\nheading=90\n"
         "[ring]\ntype=location\nposition=300, 300\nradius=5\n"
         "[a]\ntype=location\nlocation=b\n[b]\ntype=location\nlocation=a, a, bar1\n[restaurant]\ntype=location\nlocation=restaurant, bar1\nsize=1, 1, 1\n");
    check("a whole building", find(&list, "overrosa:bar1") == 1 && list.items[0].kind == MAP_PLACE_BOX && is_near(list.items[0].width, 20.0f) && is_near(list.items[0].height, 4.0f) &&
                                  is_near(list.items[0].pos.x, 50.0f) && is_near(list.items[0].pos.y, 24.0f));
    check("an area of a building", find(&list, "diner.area1") == 1 && map_place_has(&list.items[0], &in_area) && !map_place_has(&list.items[0], &next_to_it));
    check("a location gives a name to an area", find(&list, "kitchen") == 1 && map_place_has(&list.items[0], &in_area));
    check("an area with a bad size is no place", find(&list, "diner.area2") == 0 && find(&list, "diner.area17") == 0 && find(&list, "diner.area9") == 0);
    check("a point can have the name of an area", find(&list, "diner.area3") == 1 && list.items[0].kind == MAP_PLACE_POINT);
    check("the location of a kind of building", find(&list, "overrosa:hospital") == 1 && find(&list, "overrosa:bar") == 1 && find(&list, "overrosa:guns") == 0);
    check("the label and the kind of a building", find(&list, "st_mary") == 1 && find(&list, "hospital") == 1 && find(&list, "clinic@30,10") == 1 && find(&list, "clinic@31,10") == 0);
    check("a location with the name of a label", find(&list, "restaurant") == 2 && is_near(list.items[0].width, 1.0f));
    check("locations that name each other", find(&list, "a") == 1 && find(&list, "b") == 1);
    check("the box of a location turns", find(&list, "yard") == 1 && map_place_has(&list.items[0], &(vec3){100.0f, 31.0f, 204.5f}) &&
                                         !map_place_has(&list.items[0], &(vec3){104.5f, 31.0f, 200.0f}) && !map_place_has(&list.items[0], &(vec3){100.0f, 34.0f, 200.0f}));
    check("a round location", find(&list, "ring") == 1 && map_place_has(&list.items[0], &(vec3){303.0f, 90.0f, 303.0f}) && !map_place_has(&list.items[0], &(vec3){304.0f, 25.0f, 304.0f}));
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
         "[bar]\ntype=location\nlocation=overrosa:bar\nenter_action=in\nleave_action=out\n"
         "[rich]\ntype=location\nlocation=diner\ncondition=money>=2000\nenter_action=in\nleave_action=out\n"
         "[goal]\ntype=location\nposition=900, 900\nradius=5\ntriggered_by=all\nenter_action=in\nleave_action=out\n"
         "[road]\ntype=location\nposition=700, 700\nradius=5\ntriggered_by=driver\nenter_action=in\n"
         "[belt]\ntype=location\nposition=500, 500\nradius=5\ntriggered_by=item\nenter_action=in\nleave_action=out\n"
         "[nowhere]\ntype=location\nlocation=moon\nstatus=none\nenter_action=in\n");
    check("the console tells of a location with no place", warnings == 1 && strcmp(last_warning, "act: [nowhere] location: no such place on this map, the location does nothing") == 0);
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
    check("a location for items has no event of a player", messages == 0);
}

static void test_status(void)
{
    int calm, wet;

    load("[calm]\ntype=status\nwalk_scale=0.5\n[wet]\ntype=status\nduration=2s\n"
         "[a]\ntype=location\nposition=100, 100\nradius=10\nstatus=calm\n[b]\ntype=location\nposition=115, 100\nradius=10\nstatus=calm\nallow_weapons=false\n"
         "[pool]\ntype=location\nposition=300, 100\nradius=10\nstatus=wet\n");
    calm = status_find("act", "calm");
    wet = status_find("act", "wet");
    stand(0, 100.0f, 100.0f);
    check("the location gives its status", human_has_status(0, calm) && !human_has_status(1, calm) && locations_allow_weapons(0));
    stand(0, 107.0f, 100.0f);
    check("two locations", human_has_status(0, calm) && !locations_allow_weapons(0) && locations_allow_weapons(1));
    stand(0, 115.0f, 100.0f);
    check("the other location keeps the status", human_has_status(0, calm));
    stand(0, 0.0f, 0.0f);
    check("the last location takes it away", !human_has_status(0, calm) && locations_allow_weapons(0));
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
    check("the hospitals of the game", locations_in_hospital(&sr_humans[0]) == -1);
    load("[clinic]\ntype=patch\npatch=overrosa:hospital\nlocation=diner\n");
    sr_humans[0].pos = (vec3){286.0f, HIP, 50.0f};
    check("a mod moves the hospital", locations_in_hospital(&sr_humans[0]) == 1 && locations_in_hospital(&sr_humans[1]) == 0);
}

static void test_starts(void)
{
    vec3 pos;
    float heading;

    load("[plain]\ntype=spawn_point\nposition=1, 1\n");
    check("the start of the game", !spawn_start(&pos, &heading));
    load("[game]\ntype=patch\npatch=overrosa:world_start\nplayer_start=false\n[square]\ntype=spawn_point\nposition=100, 30, 200\nheading=90\nplayer_start=true\n");
    check("a start of a mod", spawn_start(&pos, &heading) && is_near(pos.x, 100.0f) && is_near(pos.y, 30.0f + SPAWN_HIP) && is_near(heading, 1.5708f));
    sr_humans[0].pos = pos;
    check("a player comes in when the place is taken", spawn_start(&pos, &heading) && is_near(pos.x, 100.0f));
}

/* Two files of blocks. The lamp is 1 by 3 by 2 cells and stands on the map 3 times, one of them in the interior layer, and a brick stands there too. */
static void add_blocks(void)
{
    static int index[2];
    static const int sizes[2][3] = {{1, 3, 2}, {1, 1, 1}};
    static const char *const names[2] = {"lamp", "brick"};
    AreaChunk *chunk = &((AreaChunk *)(uintptr_t)g_areas[0].chunks)[0];
    int file, turn;

    sr_data_blocklist.file_blocks[0] = 40;
    sr_data_blocklist.corner_up[0] = 48;
    for (file = 0; file < 2; file++)
        for (turn = 0; turn < 4; turn++) {
            AreaBlock *b = &sr_data_area_block[40 + file * 4 + turn];

            snprintf(b->name, sizeof b->name, "%s", names[file]);
            b->size_x = sizes[file][turn % 2 != 0 ? 2 : 0];
            b->size_y = sizes[file][1];
            b->size_z = sizes[file][turn % 2 != 0 ? 0 : 2];
        }
    index[0] = -1;
    index[1] = 0;
    g_areas[0].active = 1;
    g_areas[0].size_x = 2;
    g_areas[0].size_y = g_areas[0].size_z = 1;
    g_areas[0].chunk_index = (uint32_t)(uintptr_t)index;
    memset(chunk->sectors, 0xff, sizeof chunk->sectors);
    chunk->sectors[0] = 0;
    chunk->sectors[1 + 8] = 1;
    memset(&g_sectors[0], 0, sizeof g_sectors[0] * 2);
    g_sectors[0].blocks[0] = BLOCK_SPEC | 40;
    g_sectors[0].blocks[5 + 8 * 2 + 64] = BLOCK_SPEC | 44;
    g_sectors[1].blocks[3] = BLOCK_SPEC | 41;
    g_sectors[1].interior[7] = BLOCK_SPEC | 42;
}

static void test_files_of_places(void)
{
    MapPlaceList list = {0};

    load("[a]\ntype=location\nlocation=block/lamp\n[b]\ntype=spawn_point\nlocation=block/lamp\nposition=0, 8, 2\nheading=90\n[c]\ntype=spawn_point\nlocation=b\n"
         "[diner.seat]\ntype=spawn_point\nlocation=building/diner\nposition=1, 0, 2\n[d]\ntype=location\nlocation=diner.seat\nradius=2\n"
         "[e]\ntype=location\nlocation=block/nothing\n");
    check("a map with no such block is no problem", find(&list, "a") == 0 && find(&list, "e") == 0 && warnings == 0);
    add_blocks();
    map_places_level_changed();
    check("each copy of a block", find(&list, "block/lamp") == 3 && find(&list, "a") == 3 && find(&list, "block/brick") == 1 && find(&list, "building/lamp") == 0);
    find(&list, "a");
    /* Chunk 1 starts at 64 cells. */
    check("a block with no turn", is_near(list.items[0].pos.x, 258.0f) && is_near(list.items[0].pos.y, 0.0f) && is_near(list.items[0].pos.z, 4.0f) && is_near(list.items[0].width, 4.0f) &&
                                      is_near(list.items[0].depth, 8.0f) && is_near(list.items[0].height, 12.0f) && is_near(list.items[0].heading, 0.0f));
    check("a block with a turn", is_near(list.items[1].pos.x, 4.0f * (64 + 8 + 3 + 1)) && is_near(list.items[1].pos.z, 4.0f * 8.5f) && is_near(list.items[1].width, 4.0f) &&
                                     is_near(list.items[1].depth, 8.0f) && is_near(list.items[1].heading, 1.5708f));
    check("a block of the interior", is_near(list.items[2].pos.x, 4.0f * (64 + 8 + 7.5f)) && is_near(list.items[2].heading, 3.1416f));
    check("a point of a block turns with each copy", find(&list, "b") == 3 && is_near(list.items[0].pos.x, 258.0f) && is_near(list.items[0].pos.y, 8.0f) && is_near(list.items[0].pos.z, 6.0f) &&
                                                         is_near(list.items[1].pos.x, 304.0f - 2.0f) && is_near(list.items[1].pos.z, 34.0f) && is_near(list.items[2].pos.z, 36.0f - 2.0f));
    check("a name leads to it", find(&list, "c") == 3);
    check("a building by its file only", find(&list, "building/diner") == 1 && find(&list, "building/restaurant") == 0 && find(&list, "building/clinic") == 1 && find(&list, "block/diner") == 0);
    check("a record of a building file", find(&list, "diner.seat") == 1 && find(&list, "d") == 1 && is_near(list.items[0].radius, 2.0f));
    check("the point of the building keeps its name", find(&list, "diner.counter") == 1);
    map_places_free(&list);
    g_areas[0].active = 0;
    map_places_level_changed();
}

static void test_placements(void)
{
    int item, i;

    load("[soda]\ntype=item\n" THING "[box]\ntype=item\nmass=1\nsize=0.5,0.5,0.5\ncontainer.slots=2\n[crate]\ntype=prop\nmass=30\nsize=1, 1, 1\nmodel=overrosa:key\n"
         "[drink]\ntype=placement\nentity=soda\nlocation=diner.counter\nrespawn_time=2s\nmax_count=2\n"
         "[safe]\ntype=placement\nentity=box\nposition=100, 100\nlocked=true\n[crates]\ntype=placement\nentity=crate\nposition=200, 24, 200\nlocked=true\nrespawn_time=1s\n"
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
         "[corner]\ntype=location\nlocation=diner.area1\n[night]\ntype=shop\nlocation=corner\nbuy_list=soda\nopen_hours=20..6\n");
    check("a shop in a location", shops_place_count(1) == 1 && shops_place_count(2) == 2);
    check("the console tells of two shops at one place", warnings == 2 && strcmp(last_warning, "act: [night] location: shop \"act:one\" has the same place, only that one opens there") == 0);
}

/* The tool overrosa_map reads the files with a code of its own, so it must find the same things as the loaders of the game. */
static void test_map_files(void)
{
    static MapFileCity city;
    static MapFileBuilding building;
    static uint8_t data[4 * 1024 * 1024];
    size_t size;
    FILE *file;

    make_city();
    building_load("hut", 0);
    sr_data_building.areas[2].x = 1;
    sr_data_building.areas[2].size_x = 2;
    sr_data_building.areas[2].size_z = 3;
    building_save("hut");
    leveleditor_save();
    file = fopen("data/building/hut.sbb", "rb");
    size = file != NULL ? fread(data, 1, sizeof data, file) : 0;
    if (file != NULL)
        fclose(file);
    check("a tool reads a building", map_read_building(data, size, &building) == NULL && building.size_x == 2 && building.size_z == 3 && building.floors == 1);
    check("a tool reads the areas", building.areas[2].x == 1 && building.areas[2].size_x == 2 && building.areas[2].size_z == 3 && building.areas[0].size_x == 0);
    check("a short building", map_read_building(data, size - 1, &building) != NULL && building.size_x == 0);
    file = fopen("data/city.sbc", "rb");
    size = file != NULL ? fread(data, 1, sizeof data, file) : 0;
    if (file != NULL)
        fclose(file);
    check("a tool reads a city", map_read_city(data, size, &city) == NULL && city.count == 5 && strcmp(city.buildings[2].name, "aoffice1") == 0 &&
                                     city.buildings[2].x == 300 && city.buildings[2].z == 20 && city.buildings[2].turns == 2);
    check("a short city", map_read_city(data, size - 1, &city) != NULL && city.count == 0);
    check("the job of a file", building_file_team("base5") == 4 && building_file_team("base6") == -1 && building_file_team("base55") == -1 &&
                                   strcmp(building_kind_word(building_file_kind("gunshop")), "guns") == 0 && building_kind_word(building_file_kind("bar1"))[0] == 0);
}

/* ---- the teams ---- */

#define TEAM "type=team\n"
#define YARD "[yard]\ntype=location\nposition=1600, 1600\nsize=20, 0, 12\n"

static const vec3 *base_of(int team)
{
    return TEAM_FIELD(team0_base_min, team);
}

static int has_base(int team)
{
    return base_of(team)->x < ((const vec3 *)TEAM_FIELD(team0_base_max, team))->x;
}

static void tick_teams(int count)
{
    while (count-- > 0)
        teams_tick();
}

static void visit(int team, int has_manager, int manager_there)
{
    team_tell_visitor(0, team, has_manager, manager_there);
}

static void test_team_texts(void)
{
    char text[64];

    build_city("[a]\n" TEAM "title=City Police\nshort_title=Police\nbase=factory\njoin_rule=closed\n[b]\n" TEAM "title=B\nbase=office1\njoin_rule=open\nmax_players=2\n"
               "[c]\n" TEAM "base=aoffice1\nmanager_away_message=Wait for the manager of {team}, {player}{x}\njoin_message=none\nmanager_message=none\n[d]\n" TEAM "base=bar\n");
    snprintf(sr_players[0].name, sizeof sr_players[0].name, "Ann");
    check("a short title", strcmp(team_short_title(8), "Police") == 0 && strcmp(team_short_title(9), "B") == 0 && strcmp(team_short_title(0), "Goldmen") == 0 &&
                               strcmp(team_short_title(3), "Nexaco") == 0 && team_icon(8) == -1);
    check("the text of a manager", team_manager_text(8, 0, text, sizeof text) && strcmp(text, "Ann is now manager of City Police") == 0 &&
                                       team_manager_text(0, 0, text, sizeof text) && strcmp(text, "Ann is now manager of Goldmen Inc") == 0 &&
                                       !team_manager_text(10, 0, text, sizeof text));
    messages = 0;
    visit(8, 0, 0);
    check("a closed team", was_told("City Police closed"));
    tick_teams(1);
    visit(8, 0, 0);
    tick_teams(1);
    visit(8, 0, 0);
    check("one text for each visit", messages == 0);
    tick_teams(2);
    visit(8, 0, 0);
    check("a second visit", was_told("City Police closed"));
    visit(9, 0, 0);
    check("a player that becomes the manager gets no text of the join", messages == 0);
    tick_teams(2);
    visit(9, 1, 0);
    check("a join", was_told("You are now a member of B"));
    *(int *)TEAM_FIELD(team0_members, 9) = 2;
    tick_teams(2);
    visit(9, 1, 1);
    check("a full team", was_told("B full: 2/2"));
    *(int *)TEAM_FIELD(team0_members, 9) = 0;
    visit(10, 1, 0);
    check("the marks of a text", was_told("Wait for the manager of c, Ann{x}"));
    tick_teams(2);
    visit(10, 1, 1);
    check("a text that a mod takes away", messages == 0);
    visit(11, 1, 0);
    visit(0, 1, 0);
    check("with no key the player reads nothing while the manager is away", messages == 0);
}

/* What the server tells a client: the middle of a base with no building, and the price of a share of a new company. */
static void test_team_client(void)
{
    float x, z;

    build_city("[police]\n" TEAM "base=factory\nshares=false\n[taxi]\n" TEAM "base=yard\n" YARD);
    TEAM_STOCK(9)->price_int = 100;
    team_told_count = 0;
    tell_fails = 1;
    tick_teams(30);
    tell_fails = 0;
    tick_teams(30);
    check("a client hears of the base and the price", team_told_count == 2 && team_told[0].team == 9 && team_told[0].part == WIRE_TEAM_BASE && team_told[0].has_value &&
                                                          is_near(team_told[0].base[0], 1600.0f) && is_near(team_told[0].base[1], 1600.0f) && team_told[1].team == 9 &&
                                                          team_told[1].part == WIRE_TEAM_PRICE && team_told[1].price == 100);
    tick_teams(60);
    check("it hears nothing twice", team_told_count == 2);
    TEAM_STOCK(9)->price_int = 90;
    tick_teams(30);
    check("it hears of a new price", team_told_count == 3 && team_told[2].price == 90);
    sr_players[0].active = 0;
    tick_teams(1);
    sr_players[0].active = 1;
    team_told_count = 0;
    tick_teams(30);
    check("a new player hears all of it", team_told_count == 2);

    sr_server = 0;
    teams_told(&team_told[0]);
    teams_told(&team_told[1]);
    teams_level_begin();
    check("a client knows the middle", team_base_middle(9, &x, &z) && x == 1600.0f && z == 1600.0f && !team_base_middle(8, &x, &z) && TEAM_STOCK(9)->price_int == 90);
    teams_told_clear();
    check("a client forgets it", !team_base_middle(9, &x, &z) && TEAM_STOCK(9)->price_int == 0);
    sr_server = 1;
}

static void test_teams(void)
{
    static char text[16384];
    vec3 pos;
    float heading;
    int i, team;

    make_city();
    build_city("[a]\n" PLACE "location=office1\n");
    check("the companies of the game", team_end() == TEAM_FIRST_NEW && team_in_play(0) && team_in_play(4) && !team_in_play(5) && !team_in_play(TEAM_NONE) &&
                                           !team_in_play(-1) && !team_in_play(TEAM_NUMBERS) && team_has_shares(4) && team_phone(0) == 1111 && team_phone(4) == 5555);
    check("the base of a company", base_of(0)->x == 80.0f && base_of(0)->z == 800.0f && !has_base(1));
    check("the name of a company", strcmp(team_title(0), "Goldmen Inc") == 0 && strcmp(team_title(TEAM_NONE), sr_data_teamname[TEAM_NONE]) == 0);

    team = TEAM_FIRST_NEW;
    build_city("[police]\n" TEAM "title=The Police\ncolor=0, 0, 1\nbase=factory\nshares=false\n");
    check("a team in a building of the map", team_end() == team + 1 && team_in_play(team) && base_of(team)->x == 400.0f && warnings == 0);
    check("the title, the color, no shares", strcmp(team_title(team), "The Police") == 0 && team_color(team)[2] == 1.0f && !team_has_shares(team));
    check("the players join in the base", ((const vec3 *)TEAM_FIELD(team0_safe_min, team))->x == 400.0f);
    check("a team with no number gets a free one", team_phone(team) >= TEAM_PHONE_MIN && !item_phone_is_free(team_phone(team)) && !item_phone_is_free(team_phone(team) + 1) &&
                                                       item_phone_is_free(team_phone(team) + 2));
    check("the garage of a team with no doors", !team_has_doors(team));

    build_city("[police]\n" TEAM "base=office1\n");
    check("the first of two buildings is the base", base_of(team)->x == 800.0f && has_base(team));
    build_city("[police]\n" TEAM "base=station\n[station]\n" PLACE "position=1600, 1600\nbuilding=hut\n");
    check("a new building is the base", has_base(team) && warnings == 0 && base_of(team)->x == 1596.0f);
    build_city("[police]\n" TEAM "base=yard\njoin_location=door\nplayer_spawn=door\nvehicle_spawn=door\n[door]\ntype=location\nposition=1604, 1600\nradius=3\n" YARD);
    check("a base with no building", has_base(team) && warnings == 0 && base_of(team)->x == 1590.0f && base_of(team)->z == 1594.0f &&
                                         is_near(((const vec3 *)TEAM_FIELD(team0_base_max, team))->y, base_of(team)->y + 4.0f));
    check("the place to join", ((const vec3 *)TEAM_FIELD(team0_safe_min, team))->x == 1601.0f);
    check("the place of a player", team_player_place(team, &pos, &heading) && fabsf(pos.x - 1604.0f) <= 3.0f && !team_player_place(0, &pos, &heading));
    i = team_new_vehicle(team, 3, 0);
    check("the place of a vehicle", i >= 0 && fabsf(sr_objects[i].pos.x - 1604.0f) <= 3.0f && team_new_vehicle(0, 3, 0) == TEAM_NO_PLACES);
    build_city("[police]\n" TEAM "base=castle\n");
    check("a base that is not on the map", team_in_play(team) && !has_base(team) && warnings == 1 && strcmp(last_warning, "act: [police] base: no such place on this map, nobody can join the team") == 0);

    build_city("[a]\n" TEAM "base=factory\njoin_rule=open\nmax_players=2\n[b]\n" TEAM "base=office1\njoin_rule=closed\n[c]\n" TEAM "base=aoffice1\n");
    check("who can join", team_lets_in(8, 1, 0) && !team_lets_in(9, 0, 0) && !team_lets_in(9, 1, 1) && team_lets_in(10, 0, 0) && !team_lets_in(10, 1, 0) &&
                              team_lets_in(10, 1, 1));
    *(int *)TEAM_FIELD(team0_members, 8) = 2;
    check("a team that is full", !team_lets_in(8, 1, 1));
    *(int *)TEAM_FIELD(team0_members, 8) = 0;

    build_city("[gold]\ntype=patch\npatch=overrosa:goldmen\ntitle=Gold\nbase=factory\nphone_number=2000\n");
    check("a company moves", strcmp(team_title(0), "Gold") == 0 && base_of(0)->x == 400.0f && team_phone(0) == 2000);
    build_city("[gold]\ntype=patch\npatch=overrosa:goldmen\nbase=none\n");
    check("a company goes away", !team_in_play(0) && !has_base(0) && team_in_play(1) && warnings == 0);
    build_city("[police]\n" TEAM "base=factory\nphone_number=2222\n");
    check("a number of a company", team_phone(1) == 2222 && team_phone(team) != 2222 && team_phone(team) != 0);

    text[0] = 0;
    for (i = 0; i < TEAM_NUMBERS - TEAM_FIRST_NEW; i++)
        snprintf(text + strlen(text), sizeof text - strlen(text), "[t%d]\n" TEAM "base=office1\n", i);
    build_city(text);
    check("a team for each player", team_end() == TEAM_NUMBERS && team_in_play(TEAM_NUMBERS - 1) && team_phone(TEAM_NUMBERS - 1) != 0 &&
                                        team_phone(TEAM_NUMBERS - 1) + 1 <= TEAM_PHONE_MAX + 1);
    TEAM_STOCK(TEAM_NUMBERS - 1)->price = 5.0f;
    *(int *)TEAM_FIELD(team0_members, TEAM_NUMBERS - 1) = 3;
    check("the last team has its own record", TEAM_STOCK(0)->price != 5.0f && *(int *)TEAM_FIELD(team0_members, TEAM_NUMBERS - 1) == 3);
    *(int *)TEAM_FIELD(team0_members, TEAM_NUMBERS - 1) = 0;
    start();
    reload();
}

/* ---- the missions ---- */

#define MISSION "type=mission\n"
#define SPOTS "[here]\ntype=location\nposition=1600, 1600\nradius=2\n[there]\ntype=location\nposition=1700, 1600\nradius=2\n"

static WireMission mission_shown[WIRE_MISSION_SLOTS];
static int missions_told_count;

static int show_mission(int player, const WireMission *mission)
{
    if (player != 0)
        return 0;
    mission_shown[mission->slot] = *mission;
    missions_told_count++;
    return 1;
}

static void mission_ticks(int count)
{
    while (count-- > 0) {
        mission_mods_tick();
        sr_data_numofevents = 0;
    }
}

static int begin(const char *name, int player)
{
    return mission_mods_start("act", name, player);
}

static int has_mission(const char *name, int player)
{
    return mission_mods_active(mission_mods_find("act", name), player);
}

static int did_mission(const char *name, int player)
{
    return mission_mods_completed(mission_mods_find("act", name), player);
}

/* A city with two companies that have one player each. */
static void mission_city(const char *text)
{
    int i;

    build_city(text);
    for (i = 0; i < 2; i++) {
        sr_players[i].team = i;
        *(int *)TEAM_FIELD(team0_members, i) = 1;
        TEAM_STOCK(i)->price = 100.0f;
        TEAM_STOCK(i)->shares = 100;
        TEAM_STOCK(i)->stake = 0;
    }
    mission_ticks(1);
}

static void test_missions(void)
{
    int item, i, teams[2] = {0, 1};

    mission_city("[soda]\ntype=item\n" THING "[a]\n" MISSION "objective=deliver\nitems=soda\nlocation=here\ndestination=there\nreward=500\ncomplete_message=Done\nstart_message=Go\n"
                 "[b]\n" MISSION "objective=deliver\nitems=soda\nlocation=here\ngoal=2\nmax_teams=1\nshare_price_change=0.1\nfail_message=Lost\n"
                 "[c]\n" MISSION "title=C\ndescription=D\ngoal=3\ncondition=mission.a.complete\n" SPOTS);
    check("with no weight the draw of the game stays", !mission_mods_change_draw() && mission_mods_count() == 3 && mission_mods_find("act", "overrosa:acquisition") == MISSION_ACQUISITION);
    messages = 0;
    check("a condition that waits for another mission", !begin("c", 0));
    check("a mission starts", begin("a", 0) && has_mission("a", 0) && has_mission("a", 1) && !did_mission("a", 0) && count_items("soda") == 1 && messages == 2);
    check("it does not start twice", !begin("a", 0) && count_items("soda") == 1);
    mission_ticks(20);
    check("a client hears of it", missions_told_count == 1 && mission_shown[0].mission == mission_mods_find("act", "a") && mission_shown[0].reward == 500 &&
                                      strcmp(mission_shown[0].location, "Main and Side intersection") == 0);
    item = first_item("soda");
    check("the item is at the place", item >= 0 && fabsf(sr_items[item].pos.x - 1600.0f) <= 2.0f);
    linkitem((uint32_t)item, UINT32_MAX, 0, 0);
    sr_humans[0].pos = (vec3){1600.0f, HIP, 1600.0f};
    mission_ticks(12);
    check("the item is not there yet", has_mission("a", 0));
    messages = 0;
    sr_humans[0].pos = (vec3){1700.0f, HIP, 1600.0f};
    mission_ticks(12);
    check("a delivery", !has_mission("a", 0) && !has_mission("a", 1) && did_mission("a", 0) && !did_mission("a", 1) && sr_players[0].money == 1500 && sr_players[1].money == 1000 &&
                            messages == 1 && strcmp(last_text, "Done") == 0);
    check("the price of the shares", is_near(TEAM_STOCK(0)->price, 101.25f) && is_near(TEAM_STOCK(1)->price, 100.0f));
    mission_ticks(20);
    check("a client hears of the end", mission_shown[0].mission == WIRE_NO_MISSION);
    check("now the condition is true", begin("c", 0) && mission_mods_add("act", "c", "", 0, 2) && has_mission("c", 0) && mission_mods_add("act", "c", "", 0, 5) && did_mission("c", 0));

    check("the bank of the base", begin("b", 0) && has_mission("b", 0) && !has_mission("b", 1) && count_items("soda") >= 2);
    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active != 0 && sr_items[i].time_to_live > 0 && sr_items[i].type == item_mods_find("act", "soda") && sr_items[i].parent_human == -1)
            mission_mods_bank(0, i);
    check("two items", did_mission("b", 0) && is_near(TEAM_STOCK(0)->price, 111.375f));
    messages = 0;
    check("a second time", begin("b", 0));
    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        sr_items[i].active = 0;
    mission_ticks(12);
    check("a lost item ends the mission", !has_mission("b", 0) && messages == 1 && strcmp(last_text, "Lost") == 0);

    mission_city("[soda]\ntype=item\n" THING "[deal]\n" MISSION "objective=trade\nitems=soda\nrole.seller.has_item=true\nrole.buyer.reward=1000\nrole.buyer.money=600\n"
                 "[swap]\n" MISSION "objective=trade\nitems=soda\nreward=100\nrole.x.has_item=true\nrole.y.has_item=true\n");
    check("a trade", mission_mods_start("act", "deal", 0) && TEAM_STOCK(1)->stake == 600 && mission_mods_spent(1) == 0);
    TEAM_STOCK(1)->stake = 100;
    check("the money that is spent", mission_mods_spent(1) == 500);
    item = first_item("soda");
    check("the seller cannot end it", !mission_mods_bank(0, item) && mission_mods_bank(1, item) && did_mission("deal", 1) && !has_mission("deal", 0));
    check("the buyer pays with the price", TEAM_STOCK(1)->stake == 0 && is_near(TEAM_STOCK(1)->price, 95.0f * 1.025f) && is_near(TEAM_STOCK(0)->price, 100.0f) &&
                                               sr_players[1].money == 2000);
    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        sr_items[i].active = 0;
    check("a swap", begin("swap", 0) && count_items("soda") == 2);
    item = first_item("soda");
    check("each team wants the item of the other", !mission_mods_bank(0, item) && mission_mods_bank(1, item) && has_mission("swap", 0) && !has_mission("swap", 1));

    mission_city("[t]\n" MISSION "scope=player\ntitle=T\ndescription=D\nobjective.x.description=X\nobjective.y.goal=2\nobjective.z.optional=true\nrepeat=2\ncooldown=1s\n"
                 "complete_action=next\n[next]\ntype=action\naction=start_mission\nmission=e\n"
                 "[e]\n" MISSION "scope=player\nobjective=enter\ntitle=E\ndescription=D\nlocation=here\ntime_limit=2s\nfail_action=pay\n[pay]\ntype=action\naction=money\namount=7\n" SPOTS);
    check("a mission of a player", begin("t", 0) && has_mission("t", 0) && !has_mission("t", 1) && begin("t", 1));
    check("one objective", mission_mods_complete_objective("act", "t", "x", 0) && !mission_mods_complete_objective("act", "t", "x", 0) && has_mission("t", 0) &&
                               !mission_mods_add("act", "t", "lost", 0, 1));
    check("the needed objectives are enough", mission_mods_add("act", "t", "y", 0, 1) && has_mission("t", 0) && mission_mods_add("act", "t", "y", 0, 1) && !has_mission("t", 0) &&
                                                  did_mission("t", 0) && has_mission("t", 1));
    check("a chain", has_mission("e", 0) && !has_mission("e", 1));
    check("a cooldown", !begin("t", 0));
    mission_ticks(60);
    check("after the cooldown", begin("t", 0));
    check("a cancel", mission_mods_end("act", "t", 0, MISSION_CANCEL) && !has_mission("t", 0));
    mission_ticks(100);
    check("the repeats are over", !begin("t", 0));
    check("the time is over", !has_mission("e", 0) && !did_mission("e", 0) && sr_players[0].money == 1007);
    check("a place", begin("e", 0));
    sr_humans[0].pos = (vec3){1600.0f, HIP, 1600.0f};
    mission_ticks(8);
    check("a player in the place", did_mission("e", 0));

    mission_city("[h]\n" MISSION "scope=player\ntitle=H\nobjective.plan.description=X\nobjective.cash.description=Y\nobjective.cash.goal=2\nobjective.cash.requires=plan\n"
                 "objective.trap.description=Z\nobjective.trap.goal=3\nobjective.trap.hidden=true\nobjective.trap.hidden_text=???\nobjective.foot.description=W\n"
                 "objective.foot.condition=on_foot\nobjective.foot.requires=cash\nobjective.foot.optional=true\n"
                 "[show]\ntype=action\naction=show_objective\nmission=h\nobjective=trap\n");
    check("a mission with hidden objectives", begin("h", 0));
    check("an objective that waits for another one", !mission_mods_add("act", "h", "cash", 0, 1) && !mission_mods_complete_objective("act", "h", "cash", 0));
    check("a hidden one counts", mission_mods_add("act", "h", "trap", 0, 1));
    mission_ticks(20);
    check("a client hears what is hidden", mission_shown[0].objective_count == 4 && mission_shown[0].objectives[0].flags == 0 &&
                                               mission_shown[0].objectives[1].flags == WIRE_OBJECTIVE_HIDDEN && mission_shown[0].objectives[2].flags == WIRE_OBJECTIVE_HIDDEN &&
                                               mission_shown[0].objectives[2].progress == 0 && mission_shown[0].objectives[3].flags == WIRE_OBJECTIVE_HIDDEN);
    check("an action shows it once", actions_run(actions_find("act", "show"), 0, 0) && !mission_mods_show_objective("act", "h", "trap", 0));
    check("the first one is complete", mission_mods_complete_objective("act", "h", "plan", 0) && mission_mods_add("act", "h", "cash", 0, 1));
    mission_ticks(20);
    check("the next one shows", mission_shown[0].objectives[0].flags == WIRE_OBJECTIVE_COMPLETE && mission_shown[0].objectives[1].flags == 0 &&
                                    mission_shown[0].objectives[1].progress == 1 && mission_shown[0].objectives[2].flags == 0 && mission_shown[0].objectives[2].progress == 1 &&
                                    mission_shown[0].objectives[3].flags == WIRE_OBJECTIVE_HIDDEN);
    check("all of them", mission_mods_add("act", "h", "trap", 0, 5) && has_mission("h", 0) && mission_mods_add("act", "h", "cash", 0, 1) && did_mission("h", 0));

    mission_city("[v]\n" MISSION "scope=player\nobjective=deliver\nitems=overrosa:black_disk\nvehicle=overrosa:van\ndestination=there\nguard_count=1\n"
                 "[bad]\n" MISSION "scope=player\nobjective=deliver\nitems=overrosa:briefcase\nvehicle=overrosa:van\ndestination=there\n" SPOTS);
    check("an item in a car", begin("v", 0) && has_mission("v", 0) && g_scenario.items[0] >= 0 && sr_items[g_scenario.items[0]].parent_item != -1);
    mission_ticks(20);
    check("it stays in the car", has_mission("v", 0));
    warnings = 0;
    check("an item that is too large for the driver", !begin("bad", 0) && !has_mission("bad", 0) && warnings == 1 && strstr(last_warning, "does not fit in the briefcase") != NULL);

    mission_city("[no]\ntype=patch\npatch=overrosa:acquisition\nweight=0\n[no2]\ntype=patch\npatch=overrosa:limo_acquisition\nweight=0\n"
                 "[w]\n" MISSION "title=W\ndescription=D\nweight=5\n[p]\n" MISSION "title=P\ndescription=D\ncondition=mission.w.active\n[start]\ntype=action\naction=start_mission\nmission=w, p\n");
    i = 0;
    check("a pool with a weight of zero", actions_run(actions_find("act", "start"), 0, 0) && has_mission("w", 0) && !has_mission("p", 0) && mission_mods_drawn(0) == 0);
    mission_mods_end("act", "w", 0, MISSION_CANCEL);
    check("a mission of a mod in the draw", mission_mods_change_draw() && mission_mods_draw(teams, 2, 0) >= 1 && mission_mods_run() && mission_mods_drawn(teams[0]) == 1);
    sr_game.round_number++;
    mission_ticks(1);
    check("a new round", !mission_mods_run());

    mission_city("[acq]\ntype=patch\npatch=overrosa:acquisition\nweight=9\n");
    team_missions(0)[2].active = 1;
    team_missions(0)[2].kind = 1;
    team_missions(0)[2].item = -1;
    team_missions(0)[2].scenario = 77;
    check("a mission that the game runs", has_mission("overrosa:limo_acquisition", 0) && !has_mission("overrosa:limo_acquisition", 1) && !has_mission("overrosa:acquisition", 0) &&
                                              mission_mods_end("act", "overrosa:limo_acquisition", 0, MISSION_COMPLETE) && did_mission("overrosa:limo_acquisition", 0) &&
                                              team_missions(0)[2].active == 0);
    start();
}

int main(void)
{
    static const ActionOutput output = {NULL, show_message, NULL, NULL, NULL, show_team, show_mission, NULL, has_records, take_warning};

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
    write_file("overrosa/mods/act/mod.ini", "id=act\nname=Places\nversion=1\nformat=2\nrequired=true\n");
    setupobjecttypes();
    setupbullettypes();
    setupitemtypes();
    actions_set_output(&output);
    test_names();
    test_position();
    test_new_buildings();
    test_changed_buildings();
    test_events();
    test_status();
    test_hospital();
    test_starts();
    test_files_of_places();
    test_placements();
    test_actions();
    test_shops();
    test_teams();
    test_team_texts();
    test_team_client();
    test_missions();
    test_map_files();
    printf("map_places: %d failures\n", failures);
    return failures != 0;
}
