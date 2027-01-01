/* The records file of a server (src/common/mod_build.c) and its reader (mod_table_read in mod_records.c). It checks the numbers, that the text of the
 * clients has the same records with no key of the server, and that a wrong or newer text gives a stand-in and never stops the rest. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "body_catalog.h"
#include "bullet_catalog.h"
#include "content_limits.h"
#include "effect_records.h"
#include "item_catalog.h"
#include "records_help.h"
#include "prop_catalog.h"
#include "shop_catalog.h"
#include "status_catalog.h"
#include "vehicle_catalog.h"

static int failures, checks;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

/* ---- the build ---- */

static const char *texts[4];

static int read_text(void *context, const char *file, char *buffer, size_t size)
{
    const char *text = texts[file[0] - '0'];

    (void)context;
    if (text == NULL || strlen(text) > size)
        return -1;
    memcpy(buffer, text, strlen(text));
    return (int)strlen(text);
}

static const ModSource two[] = {{"a", "0"}, {"b", "1"}};

static int has(const ModTexts *list, const char *part)
{
    int i;

    for (i = 0; i < list->count; i++)
        if (strstr(list->items[i], part) != NULL)
            return 1;
    return 0;
}

static ItemCatalog items, client_items;
static VehicleCatalog cars;
static BodyCatalog bodies;

#define THING "type=item\nmass=1\nsize=1,1,1\n"

static void test_two_texts(void)
{
    const ModBuild *build;

    texts[0] = "[gun]\n" THING "price=500\nshop=overrosa:guns\n[car]\ntype=vehicle\nparent=overrosa:town\ntraffic=5\n[shot]\ntype=bullet\nmass=9g\ndrag=0.004\n"
               "caliber=0.8cm\nlength=3cm\n";
    texts[1] = "[knife]\n" THING "title=price\n[ds]\ntype=body\nmodel=ds\n";
    build = records_build(two, 2, read_text, NULL);
    check("all the records", build->count == 5 && build->issues.count == 0 && build->warnings.count == 0);
    check("the format is at the top", strstr(build->client.bytes, "\nformat=1\n") != NULL && strstr(build->server.bytes, "\nformat=1\n") != NULL);
    check("each section has its mod and its number", strstr(build->client.bytes, "[a:gun]\ntype=item\nnumber=27\n") != NULL &&
                                                         strstr(build->client.bytes, "[b:knife]\ntype=item\nnumber=28\n") != NULL &&
                                                         strstr(build->client.bytes, "[a:car]\ntype=vehicle\nnumber=128\n") != NULL &&
                                                         strstr(build->client.bytes, "[a:shot]\ntype=bullet\nnumber=4\n") != NULL &&
                                                         strstr(build->client.bytes, "[b:ds]\ntype=body\nnumber=1\n") != NULL);
    check("the server has its keys", strstr(build->server.bytes, "price=500\n") != NULL && strstr(build->server.bytes, "shop=overrosa:guns\n") != NULL &&
                                         strstr(build->server.bytes, "traffic=5\n") != NULL);
    check("a client gets no key of the server", strstr(build->client.bytes, "traffic=") == NULL);
    check("a client gets the price and the shop", strstr(build->client.bytes, "price=500\n") != NULL && strstr(build->client.bytes, "shop=overrosa:guns\n") != NULL);
    check("a value with the name of such a key stays", strstr(build->client.bytes, "title=price\n") != NULL);
    item_catalog_build(&items, build->server.bytes, build->server.length);
    item_catalog_build(&client_items, build->client.bytes, build->client.length);
    check("both sides have the same numbers", items.count == 2 && client_items.count == 2 && item_catalog_find(&items, "b", "knife") == 28 &&
                                                  item_catalog_find(&client_items, "b", "knife") == 28 && items.issue_count == 0 && client_items.issue_count == 0);
    check("both sides have the price", items.entries[0].record.sale.price == 500 && client_items.entries[0].record.sale.price == 500);
}

/* The game reads one file with a name, and only the text of this one counts. */
static void test_map_files(void)
{
    static const char old_bar[] = "[lamp]\ntype=light\nposition=1, 2, 3\n[beer]\ntype=placement\nentity=overrosa:ak47\n", new_bar[] = "[sun]\ntype=light\nposition=1, 2, 3\n";
    ModSource files[] = {{"a", "m/a/data/building/bar.sbb", old_bar, sizeof old_bar - 1}, {"a", "m/a/data/building/hut.sbb", new_bar, sizeof new_bar - 1},
                         {"b", "m/b/data/building/Bar.sbb", new_bar, sizeof new_bar - 1}};
    const ModBuild *build = records_build(files, 3, read_text, NULL);

    check("the building of the last mod counts", build->count == 2 && build->issues.count == 0 && strstr(build->client.bytes, "[b:Bar.sun]\ntype=light\n") != NULL &&
                                                     strstr(build->client.bytes, "[a:hut.sun]\n") != NULL && strstr(build->server.bytes, "lamp") == NULL);
    check("a client gets the place of a light", strstr(build->client.bytes, "location=building/Bar\n") != NULL);
    files[2].length = 0;
    build = records_build(files, 3, read_text, NULL);
    check("also when it has no records", build->count == 1 && strstr(build->client.bytes, "lamp") == NULL);
    build = records_build(files, 2, read_text, NULL);
    check("a client gets no thing of a building", build->count == 3 && strstr(build->server.bytes, "[a:bar.beer]") != NULL && strstr(build->client.bytes, "beer") == NULL);
}

static void test_actions_stay(void)
{
    const ModBuild *build;

    texts[0] = "[kit]\n" THING "use_action=heal_me\nuse_effect=overrosa:smoke\n[heal_me]\ntype=action\naction=heal\namount=5\n";
    texts[1] = "";
    build = records_build(two, 2, read_text, NULL);
    check("the server has the action", build->count == 2 && build->issues.count == 0 && strstr(build->server.bytes, "[a:heal_me]\ntype=action\n") != NULL &&
                                           strstr(build->server.bytes, "use_action=") != NULL);
    check("a client gets no action and no key that names one", strstr(build->client.bytes, "action") == NULL && strstr(build->client.bytes, "heal_me") == NULL &&
                                                                  strstr(build->client.bytes, "use_effect=overrosa:smoke\n") != NULL);
}

/* A rule between two keys must hold in the file of the client too, which has no key of the server. */
static void test_parts_on_client(void)
{
    const ModBuild *build;

    texts[0] = "[coin]\n" THING "money.value=5\nmoney.max_stack_size=9\n[phone]\n" THING "phone.number=4821\n[pass]\n" THING "key.unlocks=owned, safe\n"
               "[safe]\n" THING "slot_size=2\ncontainer.slots=4\ncontainer.accepts=coin\ncontainer.requires_open=true\ncontainer.open_model=lid\ncontainer.locked=true\n"
               "[pills]\n" THING "ammo=3\nkeep_when_empty=true\n[gun]\n" THING "gun.bullet=overrosa:ak47_bullet\ngun.bullet_speed=2\nmount.top=0,1,0\n"
               "mount.top.accepts=sight\n[sight]\n" THING "fits_in=gun\nfits_mount=top\nattachment.gun.zoom=4\n";
    texts[1] = "";
    build = records_build(two, 2, read_text, NULL);
    check("the parts are good", build->count == 7 && build->issues.count == 0);
    item_catalog_build(&client_items, build->client.bytes, build->client.length);
    check("a client reads each part", client_items.count == 7 && client_items.issue_count == 0);
    if (client_items.issue_count > 0)
        printf("  %s\n", client_items.issues[0]);
}

/* A client has no key of the server, and it reads each prop all the same. */
static void test_props_on_client(void)
{
    static PropCatalog props;
    const ModBuild *build;

    texts[0] = "[crate]\ntype=prop\nmass=9\nsize=1,1,1\nhealth=9\nlifetime=9s\nprice=5\nshop=overrosa:cars\n[rock]\ntype=prop\nstatic=true\nsize=1,1,1\n"
               "[door]\ntype=prop\nmass=9\nsize=1,2,0.1\ndoor.hinge=-0.5,0,0\ndoor.hinge_axis=0,1,0\ndoor.max_angle=80\ndoor.spring=1\ndoor.speed=90\n"
               "door.close_delay=2s\ndoor.direction=back\ndoor.locked=true\nopen_action=boom\n"
               "[chest]\ntype=prop\nmass=9\nsize=1,1,1\ncontainer.slots=4\ncontainer.requires_open=true\ncontainer.locked=true\ncontainer.accepts=gem\n"
               "[gem]\n" THING "[pass]\n" THING "key.unlocks=door, chest\n[boom]\ntype=action\naction=remove\ntarget=self\n";
    texts[1] = "";
    build = records_build(two, 2, read_text, NULL);
    check("the props are good", build->count == 7 && build->issues.count == 0);
    prop_catalog_build(&props, build->client.bytes, build->client.length);
    check("a client reads each prop", props.count == 4 && props.issue_count == 0);
    if (props.issue_count > 0)
        printf("  %s\n", props.issues[0]);
}

/* The reader says what is wrong with a prop. */
static void test_wrong_props(void)
{
    static const char *const wrong[][2] = {
        {"size=1,1,1\n", "missing key \"mass\""},
        {"mass=1\nsize=1,1,1\ndoor.speed=9\n", "door.speed: requires door.hinge"},
        {"mass=1\nsize=1,1,1\ndoor.hinge=0,0,0\ndoor.hinge_axis=0,0,0\n", "door.hinge_axis: invalid value"},
        {"mass=1\nsize=1,1,1\ndoor.hinge=0,0,0\nstatic=true\n", "static: cannot be used with door.hinge"},
        {"mass=1\nsize=1,1,1\ndoor.hinge=0,0,0\ncontainer.slots=2\n", "container.slots: cannot be used with door.hinge"},
        {"mass=1\nsize=1,1,1\nopen_prompt=Open\n", "open_prompt: requires door.hinge or container.requires_open"},
        {"mass=1\nsize=1,1,1\ncontainer.slots=2\nclose_prompt=Close\n", "close_prompt: requires door.hinge or container.requires_open"},
        {"mass=1\nsize=1,1,1\nlocked_prompt=No\n", "locked_prompt: requires door.hinge or container.slots"},
        {"mass=1\nsize=1,1,1\nfire_effect=none\n", "fire"},
    };
    static char text[512];
    size_t i;

    texts[1] = "";
    for (i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        const ModBuild *build;

        snprintf(text, sizeof text, "[thing]\ntype=prop\n%s", wrong[i][0]);
        texts[0] = text;
        build = records_build(two, 2, read_text, NULL);
        check(wrong[i][1], build->issues.count == 1 && has(&build->issues, wrong[i][1]));
    }
}

/* A client reads what a status shows, and the reader says what is wrong with one. */
static void test_statuses(void)
{
    static const char *const wrong[][2] = {
        {"max_duration=9s\n", "max_duration: requires stacking=extend"},
        {"duration=9s\nstacking=extend\nmax_duration=5s\n", "max_duration: must not be below duration"},
        {"screen_color=1,0,0\n", "screen_color: invalid value \"1,0,0\", expected a color"},
        {"screen_color=1,0,0,2\n", "screen_color: invalid value"},
        {"fire_action=boom\n", "fire"},
        {"point.top=0,0,0\n", "unknown key \"point.top\""},
        {"stacking=add\n", "expected refresh, extend or ignore"},
    };
    static StatusCatalog statuses;
    static char text[512];
    const ModBuild *build;
    size_t i;

    texts[0] = "[poison]\ntype=status\ntitle=Poisoned\nicon=drop\nduration=20s\nwalk_scale=0.7\nstacking=extend\nmax_duration=1min\nscreen_color=0,1,0,0.2\n"
               "tick_delay=2s\ntick_action=hurt\ndamage_scale=2\n[hurt]\ntype=action\naction=damage\ndamage=2\ncondition=status.poison\n"
               "[cure]\ntype=action\naction=remove_status\nstatus=poison\n";
    texts[1] = "";
    build = records_build(two, 2, read_text, NULL);
    check("a status is good", build->count == 3 && build->issues.count == 0);
    if (build->issues.count > 0)
        printf("  %s\n", build->issues.items[0]);
    status_catalog_build(&statuses, build->server.bytes, build->server.length);
    check("the server has every key", statuses.count == 1 && statuses.entries[0].record.duration == 1200 && statuses.entries[0].record.run_scale == 0.7f &&
                                          statuses.entries[0].record.damage_part[1] == 2.0f && statuses.entries[0].record.jump_scale == 1.0f);
    status_catalog_build(&statuses, build->client.bytes, build->client.length);
    check("a client has the look of a status and no rule", statuses.count == 1 && statuses.issue_count == 0 && statuses.entries[0].record.duration == 0 &&
                                                               strcmp(statuses.entries[0].record.title, "Poisoned") == 0 &&
                                                               strcmp(statuses.entries[0].record.icon, "drop") == 0 && statuses.entries[0].record.screen_color[1] == 1.0f);
    for (i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        snprintf(text, sizeof text, "[thing]\ntype=status\n%s", wrong[i][0]);
        texts[0] = text;
        build = records_build(two, 2, read_text, NULL);
        check(wrong[i][1], build->issues.count == 1 && has(&build->issues, wrong[i][1]));
    }
}

static ItemCatalog shop_items;
static PropCatalog shop_props;

static int shop_find(ModTarget kind, const char *mod, const char *name)
{
    return kind == MOD_TARGET_ITEM ? item_catalog_find(&shop_items, mod, name) : kind == MOD_TARGET_PROP ? prop_catalog_find(&shop_props, mod, name) : -1;
}

static int shop_price(ModTarget kind, int number)
{
    if (kind == MOD_TARGET_PROP)
        return prop_catalog_entry(&shop_props, number)->record.sale.price;
    return item_catalog_entry(&shop_items, number) != NULL ? item_catalog_entry(&shop_items, number)->record.sale.price : 7;
}

static int shop_next(int *at, ShopThing *thing)
{
    while (*at < shop_items.count) {
        const ItemCatalogEntry *entry = &shop_items.entries[(*at)++];

        if (entry->mod[0] == 0)
            continue;
        thing->kind = MOD_TARGET_ITEM;
        thing->number = mod_type_number(&mod_type_item, *at - 1);
        thing->mod = entry->mod;
        thing->name = entry->record.name;
        thing->sale = &entry->record.sale;
        return 1;
    }
    return 0;
}

static const ShopSource shop_source = {shop_find, shop_price, shop_next};

static int same_rows(const Shop *a, const Shop *b)
{
    int i;

    if (a == NULL || b == NULL || a->row_count != b->row_count || a->sell_first != b->sell_first || a->tab_count != b->tab_count)
        return 0;
    for (i = 0; i < a->row_count; i++)
        if (memcmp(&a->rows[i], &b->rows[i], sizeof a->rows[i]) != 0)
            return 0;
    return 1;
}

static int is_row(const Shop *shop, int row, ModTarget kind, int number, int price, int stock, int same)
{
    const ShopRow *r = &shop->rows[row];

    return r->kind == kind && r->number == number && r->price == price && r->stock == stock && r->same == same;
}

/* The things of a map stay on the server, and a thing of the game can be patched. */
static void test_map_things(void)
{
    static const char *const wrong[][3] = {
        {"location", "size=1,1,1\n", "missing key, requires location or position"},
        {"location", "position=1, 2\n", "position: requires size, radius or building"},
        {"location", "location=bar\nradius=2\nsize=1, 1, 1\n", "size: cannot be used with radius"},
        {"location", "location=bar\nsize=0, 1, 1\n", "size: the width and the depth must be above 0"},
        {"location", "location=bar\nposition=1, 2\nbuilding=none\n", "building: none cannot be used with position"},
        {"location", "position=1, 2, 3\nbuilding=hut\n", "position: with building, requires x, z only"},
        {"location", "position=1, 2\nheading=45\nbuilding=hut\n", "heading: with building, requires a multiple of 90"},
        {"location", "location=office1.area2\nbuilding=hut\n", "location: \"area2\" is a part of a building, building requires a whole building"},
        {"location", "location=bar\nbuilding=overrosa:hut\n", "building: invalid value \"overrosa:hut\", expected"},
        {"location", "position=1\nradius=2\n", "position: invalid value \"1\", expected x, z on the ground, or x, y, z"},
        {"spawn_point", "position=1, 2, 3, 4\n", "position: invalid value \"1, 2, 3, 4\", expected x, z on the ground, or x, y, z"},
        {"spawn_point", "heading=1\n", "missing key, requires location or position"},
        {"placement", "location=bar\n", "missing key \"entity\""},
        {"team", "title=Police\n", "missing key \"base\""},
        {"mission", "title=A\n", "missing key, objective=none requires description or objective.<name>.description"},
        {"mission", "title=A\nobjective.a.description=X\nobjective.a.requires=b\n", "objective.a.requires: objective \"b\" not found"},
        {"mission", "title=A\nobjective.a.description=X\nobjective.a.requires=b\nobjective.b.requires=a\n", "objective.a.requires: the objective requires itself"},
        {"mission", "title=A\nobjective.a.description=X\nobjective.a.hidden_text=???\n", "objective.a.hidden_text: requires hidden=true or requires"},
        {"action", "action=show_objective\nmission=a\n", "missing key, action=show_objective requires objective"},
        {"mission", "objective=deliver\nitems=nail\n", "missing key, objective=deliver requires location or vehicle"},
        {"mission", "objective=deliver\nitems=nail\nlocation=overrosa:bar\nscope=player\n", "missing key, scope=player requires destination"},
        {"mission", "objective=trade\nitems=nail\nrole.a.reward=5\n", "objective: requires two roles, and one with role.<name>.has_item=true with objective=trade"},
        {"mission", "title=A\ndescription=B\nreward=9..5\n", "reward: invalid value"},
        {"placement", "entity=nail\nlocation=bar\nmax_count=2\n", "max_count: requires respawn_time"},
        {"action", "action=teleport\n", "missing key, action=teleport requires destination"},
    };
    static char text[512];
    const ModBuild *build;
    size_t i;

    texts[0] = "[nail]\n" THING "[plaza]\ntype=location\nlocation=bar\n[gate]\ntype=spawn_point\nposition=1, 2\n[box]\ntype=placement\nentity=nail\nlocation=plaza\n";
    texts[1] = "[no_guns]\ntype=patch\npatch=overrosa:bar\nallow_weapons=false\n[more]\ntype=patch\npatch=a:box\nlocation=a:gate\n";
    build = records_build(two, 2, read_text, NULL);
    check("the things of a map are good", build->issues.count == 0 && build->warnings.count == 0);
    for (i = 0; i < (size_t)build->issues.count; i++)
        printf("  %s\n", build->issues.items[i]);
    check("the server has them", strstr(build->server.bytes, "[a:plaza]") != NULL && strstr(build->server.bytes, "[a:gate]") != NULL &&
                                     strstr(build->server.bytes, "location=a:gate") != NULL);
    check("a location of the game with a patch", strstr(build->server.bytes, "[overrosa:bar]") != NULL && strstr(build->server.bytes, "allow_weapons=false") != NULL);
    check("a client has none of them", strstr(build->client.bytes, "location") == NULL && strstr(build->client.bytes, "spawn_point") == NULL &&
                                           strstr(build->client.bytes, "placement") == NULL);
    texts[0] = "[nail]\n" THING "[corner]\ntype=location\nposition=724, 366\nheading=90\nbuilding=hut\nallow_weapons=false\nradius=5\n[lot]\ntype=location\nlocation=office1\nbuilding=None\n"
               "[plaza]\ntype=location\nlocation=bar\n";
    texts[1] = "[clinic]\ntype=patch\npatch=overrosa:bar\nbuilding=overrosa:office2\n[big]\ntype=patch\npatch=a:corner\nbuilding=tower\n";
    build = records_build(two, 2, read_text, NULL);
    check("a location with a building is good", build->issues.count == 0);
    for (i = 0; i < (size_t)build->issues.count; i++)
        printf("  %s\n", build->issues.items[i]);
    check("a client gets the place and the building", strstr(build->client.bytes, "position=724, 366\nheading=90\nbuilding=b:tower\n") != NULL &&
                                                          strstr(build->client.bytes, "[a:lot]") != NULL && strstr(build->client.bytes, "building=None\n") != NULL &&
                                                          strstr(build->client.bytes, "[overrosa:bar]\ntype=location\nnumber=6\n") != NULL);
    check("a client gets the shape, no rule and no other location", strstr(build->client.bytes, "allow_weapons") == NULL && strstr(build->client.bytes, "radius=5") != NULL &&
                                                             strstr(build->client.bytes, "plaza") == NULL && strstr(build->server.bytes, "radius=5") != NULL);
    texts[0] = "[hum]\ntype=sound\nfile=hum\nfade_in=1s\n[pit]\ntype=location\nposition=724, 366\nradius=5\nloop.inside=hum\nallow_weapons=false\n[plaza]\ntype=location\nlocation=bar\n";
    texts[1] = "[noise]\ntype=patch\npatch=overrosa:bar\nloop.always=a:hum\n[quiet]\ntype=patch\npatch=overrosa:town\nloop.engine=none\n";
    build = records_build(two, 2, read_text, NULL);
    check("a location with a sound is good", build->issues.count == 0);
    for (i = 0; i < (size_t)build->issues.count; i++)
        printf("  %s\n", build->issues.items[i]);
    check("a client gets the place, the shape and the sound", strstr(build->client.bytes, "[a:pit]") != NULL && strstr(build->client.bytes, "radius=5\n") != NULL &&
                                                                  strstr(build->client.bytes, "loop.inside=hum\n") != NULL &&
                                                                  strstr(build->client.bytes, "[overrosa:bar]\ntype=location\nnumber=6\n") != NULL &&
                                                                  strstr(build->client.bytes, "loop.always=a:hum\n") != NULL);
    check("and still no rule and no other location", strstr(build->client.bytes, "allow_weapons") == NULL && strstr(build->client.bytes, "plaza") == NULL);
    check("a car of the game with no engine sound", strstr(build->client.bytes, "[overrosa:town]") != NULL && strstr(build->client.bytes, "loop.engine=none\n") != NULL);
    texts[0] = "[police]\ntype=team\nbase=station\njoin_rule=open\nphone_number=1912\n[station]\ntype=location\nposition=724, 366\nradius=5\n";
    texts[1] = "[gold]\ntype=patch\npatch=overrosa:goldmen\nbase=none\n";
    build = records_build(two, 2, read_text, NULL);
    check("a team is good", build->issues.count == 0);
    for (i = 0; i < (size_t)build->issues.count; i++)
        printf("  %s\n", build->issues.items[i]);
    check("a client gets the team with no rule", strstr(build->client.bytes, "[a:police]\ntype=team\nnumber=8\n") != NULL && strstr(build->client.bytes, "phone_number=1912") != NULL &&
                                                     strstr(build->client.bytes, "join_rule") == NULL && strstr(build->server.bytes, "join_rule=open") != NULL);
    check("a company with a patch", strstr(build->client.bytes, "[overrosa:goldmen]\ntype=team\nnumber=0\n") != NULL);
    texts[1] = "";
    for (i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        snprintf(text, sizeof text, "[nail]\n" THING "[thing]\ntype=%s\n%s", wrong[i][0], wrong[i][1]);
        texts[0] = text;
        build = records_build(two, 2, read_text, NULL);
        check(wrong[i][2], build->issues.count == 1 && has(&build->issues, wrong[i][2]));
        if (build->issues.count > 0 && !has(&build->issues, wrong[i][2]))
            printf("  %s\n", build->issues.items[0]);
    }
}

static void test_shops(void)
{
    static const char *const wrong[][2] = {
        {"", "missing key \"location\""},
        {"location=bar@1\n", "location: invalid value \"bar@1\", expected places such as"},
        {"location=bar@1,x\n", "location: invalid value"},
        {"location=a b\n", "location: invalid value"},
        {"location=bar\nopen_hours=8\n", "open_hours: invalid value \"8\", expected two different hours from 0 to 24"},
        {"location=bar\nopen_hours=8..8\n", "open_hours: invalid value"},
        {"location=bar\nprice.gun=1.5\n", "price.gun: invalid value \"1.5\", expected a whole number from 0 to 1000000"},
        {"location=bar\nstock.gun=0\n", "stock.gun: invalid value \"0\", expected a whole number from 1 to 9999"},
        {"location=bar\nrestock_time=1h\n", "restock_time: requires stock.<name>"},
        {"location=bar\nbuy_limit_time=1h\n", "buy_limit_time: requires buy_limit"},
    };
    static ShopCatalog server, client;
    static char text[512];
    const ModBuild *build;
    const Shop *shop;
    MapPlaceName place;
    const char *at = "overrosa:bar1@169,-82, restaurant.counter,kiosk";
    size_t i;

    texts[0] = "[gun]\n" THING "price=500\nshop=corner, clinic\n[soap]\n" THING "price=3\n[crate]\ntype=prop\nmass=1\nsize=1,1,1\nprice=40\n"
               "[corner]\ntype=shop\nlocation=bar\nbuy_list=soap, overrosa:ak47, crate\nsell_list=soap, gun\nprice.soap=5\nprice_scale=2\nsell_price.gun=9\n"
               "stock.crate=4\nrestock_time=1h\nbuy_limit=2\nopen_hours=22..6\nbuy_action=heal_me\n"
               "[clinic]\ntype=shop\ntitle=The Clinic\nlocation=overrosa:hospital0\ntab.first_aid=heal_me, secret, nothing\ntab.more=soap, gun\nstock.gun=3\n"
               "[heal_me]\ntype=action\ntitle=Heal\nprice=200\naction=heal\namount=100\n[secret]\ntype=action\naction=heal\namount=1\n";
    texts[1] = "[nail]\n" THING "price=1\n[more]\ntype=patch\npatch=a:corner\nbuy_list+=nail\nprice.nail=8\n";
    build = records_build(two, 2, read_text, NULL);
    check("the shops are good", build->issues.count == 0 && build->warnings.count == 0);
    for (i = 0; i < (size_t)build->issues.count; i++)
        printf("  %s\n", build->issues.items[i]);
    item_catalog_build(&shop_items, build->server.bytes, build->server.length);
    prop_catalog_build(&shop_props, build->server.bytes, build->server.length);
    check("the server has two shops", shop_catalog_build(&server, build->server.bytes, build->server.length, &shop_source) == 2 && server.issue_count == 0);
    shop = shop_catalog_entry(&server, shop_catalog_find(&server, "a", "corner"));
    check("a shop has the title of its name", shop != NULL && strcmp(shop->title, "Corner") == 0 && shop->tab_count == 1 && strcmp(shop->tabs[0].title, "Buy") == 0);
    check("the rows: the list, a patch, the short form and the sale", shop != NULL && shop->row_count == 7 && shop->sell_first == 5 &&
              is_row(shop, 0, MOD_TARGET_ITEM, 28, 10, 0, 0) && is_row(shop, 1, MOD_TARGET_ITEM, 0, 14, 0, 1) &&
              is_row(shop, 2, MOD_TARGET_PROP, CONTENT_PROP_TYPES_BASE, 80, 4, 2) && is_row(shop, 3, MOD_TARGET_ITEM, 29, 16, 0, 3) &&
              is_row(shop, 4, MOD_TARGET_ITEM, 27, 1000, 0, 4) && is_row(shop, 5, MOD_TARGET_ITEM, 28, 5, 0, 5) && is_row(shop, 6, MOD_TARGET_ITEM, 27, 9, 0, 6));
    check("the server has the rules", shop != NULL && shop->restock_time == 216000 && shop->buy_limit == 2 && strcmp(shop->buy_action, "heal_me") == 0);
    check("the shop is open over midnight", shop != NULL && shop_is_open(shop, 23.5) && shop_is_open(shop, 0.0) && !shop_is_open(shop, 6.0) && !shop_is_open(shop, 12.0));
    shop = shop_catalog_entry(&server, shop_catalog_find(&server, "a", "clinic"));
    check("the tabs", shop != NULL && shop->tab_count == 3 && strcmp(shop->title, "The Clinic") == 0 && strcmp(shop->tabs[1].title, "First Aid") == 0 &&
                          shop->tabs[1].count == 3 && shop->rows[1].price == 200 && shop->rows[2].number == SHOP_NOTHING && shop->rows[3].number == SHOP_NOTHING);
    check("a thing in two tabs has one stock", shop != NULL && shop->rows[0].number == 27 && shop->rows[5].number == 27 && shop->rows[5].same == 0);
    check("a client gets no action with no title", strstr(build->client.bytes, "[a:heal_me]\ntype=action\nnumber=0\ntitle=Heal\nprice=200\n\n") != NULL &&
                                                       strstr(build->client.bytes, "secret]") == NULL);
    check("a client has the shops", shop_catalog_build(&client, build->client.bytes, build->client.length, &shop_source) == 2 && client.issue_count == 0);
    check("a client has the same rows", same_rows(shop_catalog_entry(&server, 1), shop_catalog_entry(&client, 1)) &&
                                            same_rows(shop_catalog_entry(&server, 2), shop_catalog_entry(&client, 2)));
    check("a client has no rule", shop_catalog_entry(&client, 1)->location[0] == 0 && shop_catalog_entry(&client, 1)->restock_time == 0);
    check("no source gives no row", shop_catalog_build(&client, build->server.bytes, build->server.length, NULL) == 2 && shop_catalog_entry(&client, 1)->row_count == 0);
    shop_catalog_free(&client);
    shop_catalog_free(&server);
    check("a building with its place", map_place_next(&at, &place) == 1 && strcmp(place.mod, "overrosa") == 0 && strcmp(place.name, "bar1") == 0 && place.has_at &&
                                           place.x == 169 && place.z == -82 && place.point[0] == 0);
    check("a point of a building", map_place_next(&at, &place) == 1 && place.mod[0] == 0 && strcmp(place.name, "restaurant") == 0 && !place.has_at &&
                                       strcmp(place.point, "counter") == 0);
    check("the last place", map_place_next(&at, &place) == 1 && strcmp(place.name, "kiosk") == 0 && map_place_next(&at, &place) == 0);
    texts[1] = "";
    for (i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        snprintf(text, sizeof text, "[thing]\ntype=shop\n%s", wrong[i][0]);
        texts[0] = text;
        build = records_build(two, 2, read_text, NULL);
        check(wrong[i][1], build->issues.count == 1 && has(&build->issues, wrong[i][1]));
        if (build->issues.count > 0 && !has(&build->issues, wrong[i][1]))
            printf("  %s\n", build->issues.items[0]);
    }
}

/* Two mods with their own mod.ini in the first two texts, and one file each in the others. */
static ModBuild *build_two(void)
{
    static const ModSource sources[] = {{"a", "2"}, {"b", "3"}};
    ModBuildInput input = {0};
    ModBuild *build;
    int i;

    input.mods = two;
    input.mod_count = 2;
    input.sources = sources;
    input.source_count = texts[3] != NULL ? 2 : 1;
    input.read = read_text;
    build = mod_build(&input);
    for (i = 0; getenv("RECORDS_LOG") != NULL && i < build->issues.count + build->warnings.count; i++)
        printf("  %s\n", i < build->issues.count ? build->issues.items[i] : build->warnings.items[i - build->issues.count]);
    return build;
}

/* unsafe_limits=true opens the limits of the physics and of nothing else, and the mark goes with the record to every reader. */
static void test_unsafe(void)
{
    static BulletCatalog bullets;
    static const char head[] = "id=a\nversion=1\nunsafe_limits=true\n";
    ModBuild *build;

    texts[0] = head;
    texts[1] = "id=b\nversion=1\n";
    texts[2] = "[ball]\ntype=bullet\nparent=overrosa:magnum_bullet\nmass=200000kg\npush=2\n";
    texts[3] = "[child]\ntype=bullet\nparent=a:ball\n[own]\ntype=bullet\nparent=overrosa:magnum_bullet\nmass=200000kg\n"
               "[plain]\ntype=bullet\nparent=overrosa:magnum_bullet\n[more]\ntype=patch\npatch=a:ball\npush*=2\n";
    build = build_two();
    check("unsafe: a bullet of 200 tons", bullet_catalog_build(&bullets, build->client.bytes, build->client.length) == 3 && bullets.issue_count == 0 &&
                                              bullets.entries[0].unsafe == 1 && bullets.entries[0].record.mass == 200000.0f && bullets.entries[0].record.push == 4.0f);
    check("unsafe: the log has each value past its limit", build->warnings.count == 1 && has(&build->warnings, ":4: [ball] mass: \"200000kg\" for a:ball exceeds the limit (a mass from "));
    check("unsafe: another mod keeps its limits", build->issues.count == 1 && has(&build->issues, "[own] mass: invalid value \"200000kg\""));
    check("unsafe: a child has the mark of its parent", bullets.entries[1].unsafe == 1 && bullets.entries[1].record.mass == 200000.0f);
    check("unsafe: the other records have no mark", bullets.entries[2].unsafe == 0);
    mod_build_free(build);

    texts[2] = "[ball]\ntype=patch\npatch=overrosa:magnum_bullet\nmass*=100000000\n";
    texts[3] = "[x]\ntype=bullet\nparent=overrosa:magnum_bullet\ncaliber=8cm\n[y]\ntype=bullet\nparent=overrosa:magnum_bullet\nunsafe_limits=true\n";
    build = build_two();
    check("unsafe: a patch of the game", bullet_catalog_build(&bullets, build->server.bytes, build->server.length) == 0 && bullets.issue_count == 0 &&
                                             bullet_catalog_entry(&bullets, 3) != NULL && bullet_catalog_entry(&bullets, 3)->unsafe == 1 &&
                                             bullet_catalog_entry(&bullets, 3)->record.mass > 1500000.0f);
    check("unsafe: it is no key of a section", has(&build->issues, "[y] unknown key \"unsafe_limits\""));
    mod_build_free(build);

    /* The room of a table, a text and an effect, a number that is not finite, and a mass of 0. */
    texts[3] = NULL;
    texts[2] = "[a]\ntype=item\nmass=1\nsize=1,1,1\ngun.bullet=overrosa:magnum_bullet\ngun.pellets=17\n[b]\ntype=bullet\nparent=overrosa:magnum_bullet\nmass=1e30\n"
               "[c]\ntype=bullet\nparent=overrosa:magnum_bullet\nmass=0\n[d]\ntype=bullet\nparent=overrosa:magnum_bullet\npush=inf\n"
               "[e]\ntype=effect\ntexture=x\ncount=1000\n";
    build = build_two();
    check("unsafe: the other limits stay", build->count == 0 && has(&build->issues, "[a] gun.pellets") && has(&build->issues, "[b] mass") && has(&build->issues, "[c] mass") &&
                                               has(&build->issues, "[d] push") && has(&build->issues, "[e] count"));
    mod_build_free(build);
}

static void test_wrong_parts(void)
{
    static const ModSource missing[] = {{"a", "0"}, {"b", "3"}};
    static ModBuildInput input;
    const ModBuild *build;
    ModBuild *none;

    texts[0] = "[bad]\ntype=item\nmass=0\nsize=1,1,1\n[good]\n" THING;
    texts[1] = "; nothing\n";
    texts[3] = NULL;
    build = records_build(two, 2, read_text, NULL);
    check("a bad section is left out alone", build->count == 1 && strstr(build->client.bytes, "[a:good]\ntype=item\nnumber=27\n") != NULL);
    check("its issue has the file, the line and the section", build->issues.count >= 1 && strstr(build->issues.items[0], ":3: [bad] mass: invalid value \"0\"") != NULL);
    build = records_build(missing, 2, read_text, NULL);
    check("a file that cannot be read is an issue", build->count == 1 && has(&build->issues, "b: 3: "));
    {
        static const ModSource space[] = {{"my mod", "0"}, {"b", "1"}};

        texts[1] = "[c]\n" THING;
        build = records_build(space, 2, read_text, NULL);
        check("a mod with a space in its id has no records, and the others stay", build->count == 1 && strstr(build->client.bytes, "[b:c]") != NULL &&
                                                                                       has(&build->issues, "my mod: mod.ini: id: invalid value \"my mod\""));
    }
    {
        static const ModSource same[] = {{"a", "0"}, {"A", "1"}, {"b", "1"}};

        texts[0] = "[rock]\n" THING;
        build = records_build(same, 3, read_text, NULL);
        check("a second mod with the same id is left out", build->count == 2 && build->issues.count == 1 && has(&build->issues, "A: mod.ini: id: another mod already has it"));
    }
    texts[0] = "; nothing\n";
    build = records_build(two, 1, read_text, NULL);
    check("with no record the texts are empty", build->count == 0 && build->client.length == 0 && build->server.length == 0);
    input.read = read_text;
    none = mod_build(&input);
    check("no mod gives an empty build", none != NULL && none->count == 0 && none->issues.count == 0);
    mod_build_free(none);
    mod_build_free(NULL);
}

static void test_rooms(void)
{
    static char many[64 * 1024];
    const ModBuild *build;
    size_t used = 0;
    int i;

    for (i = 0; i < CONTENT_NEW_VEHICLE_TYPES + 2; i++)
        used += (size_t)snprintf(many + used, sizeof many - used, "[c%d]\ntype=vehicle\nparent=overrosa:town\n", i);
    snprintf(many + used, sizeof many - used, "[gun]\n" THING);
    texts[0] = many;
    build = records_build(two, 1, read_text, NULL);
    check("only the cars with no room are left out", build->issues.count == 2 && has(&build->issues, "too many records with type=vehicle (max 64)") &&
                                                         vehicle_catalog_build(&cars, build->client.bytes, build->client.length) == CONTENT_NEW_VEHICLE_TYPES);
    check("the other types have their numbers", item_catalog_build(&items, build->client.bytes, build->client.length) == 1);

    /* A body has a room for its kind of thing. The numbers of the wire are 1 to 8 for each kind. */
    texts[0] = "[i]\ntype=body\nmodel=a\napplies_to=item\n[h]\ntype=body\nmodel=b\ndefault=true\n[h2]\ntype=body\nmodel=c\ndefault=true\n";
    build = records_build(two, 1, read_text, NULL);
    body_catalog_build(&bodies, build->client.bytes, build->client.length);
    check("each kind of body starts at 1", body_catalog_number(&bodies, BODY_FOR_ITEM, "a:i") == 1 && body_catalog_number(&bodies, BODY_FOR_HUMAN, "a:h") == 1 &&
                                               body_catalog_number(&bodies, BODY_FOR_HUMAN, "a:h2") == 2);
    check("a second default body is a warning", build->warnings.count == 1 && has(&build->warnings, "already has default=true") &&
                                                    body_catalog_default(&bodies, BODY_FOR_HUMAN) == 1);
}

/* The rules of a fight are for all the mods, so the log says whose rules count. */
static void test_last_wins(void)
{
    const ModBuild *build;

    texts[0] = "[calm]\ntype=combat\nduration=2s\n";
    texts[1] = "[hard]\ntype=combat\nduration=20s\n";
    build = records_build(two, 1, read_text, NULL);
    check("one mod with the rules of a fight has no warning", build->count == 1 && build->issues.count == 0 && build->warnings.count == 0);
    build = records_build(two, 2, read_text, NULL);
    check("two mods with them give one warning", build->count == 2 && build->issues.count == 0 && build->warnings.count == 1 &&
                                                     has(&build->warnings, "[hard] mod \"a\" also has type=combat in [calm], this record wins for all mods"));
}

/* A custom body has lists with a number in each key (p0, p1). A child of it can change one place, and the lists have no gap. */
static void test_lists(void)
{
#define BODY "type=vehicle\nparent=overrosa:custom\nmass=20\np0=0,0,0,1\np1=1,0,0,1\np2=0,1,0,1\np3=0,0,1,1\nb0=0,1\nb1=0,2\nb2=0,3\nt0=0,1,2,1,0\n"
    const ModBuild *build;

    texts[0] = "[rock]\n" BODY;
    texts[1] = "[big]\ntype=patch\npatch=a:rock\np3=0,0,2,1\nt1=0,1,3,1,0\n";
    build = records_build(two, 2, read_text, NULL);
    vehicle_catalog_build(&cars, build->client.bytes, build->client.length);
    check("a patch changes one place of a list and adds one", build->issues.count == 0 && cars.count == 1 && cars.entries[0].record.shape.particle_count == 4 &&
                                                                  cars.entries[0].record.shape.particle[3][2] == 2.0f && cars.entries[0].record.shape.face_count == 2);
    texts[0] = "[rock]\n" BODY "b4=1,2\n";
    build = records_build(two, 1, read_text, NULL);
    check("a gap in a list has the line of the key", build->count == 0 && build->issues.count == 1 && has(&build->issues, ":13: [rock] b4: out of order, expected b3"));
    texts[0] = "[rock]\n" BODY "b3=1,99999\n";
    build = records_build(two, 1, read_text, NULL);
    check("a wrong value in a list has the line of the key", build->count == 0 && build->issues.count == 1 && has(&build->issues, ":13: [rock] b3: invalid value"));
}

/* ---- the reader ---- */

#define HEAD "format=1\n"

static int read_items(const char *text)
{
    return item_catalog_build(&items, text, strlen(text));
}

static void test_reader(void)
{
    check("a number leaves empty places before it", read_items(HEAD "[a:x]\ntype=item\nnumber=30\nmass=1\nsize=1,1,1\n") == 4 && items.issue_count == 0 &&
                                                        items.entries[0].mod[0] == 0 && item_catalog_find(&items, "a", "x") == 30);
    check("an empty place has no name", item_catalog_find(&items, "", "") == -1);
    check("no text is an empty table", item_catalog_build(&items, "", 0) == 0 && items.issue_count == 0 && item_catalog_build(&items, NULL, 0) == 0);
    check("a text with no format", read_items("[a:x]\ntype=item\nnumber=27\nmass=1\nsize=1,1,1\n") == 0 && items.issue_count >= 1);
    check("a format of a later version", read_items("format=2\n[a:x]\ntype=item\nnumber=27\nmass=1\nsize=1,1,1\n") == 0 && items.issue_count >= 1);
    check("a type of a later version is skipped",
          read_items(HEAD "[a:lake]\ntype=fluid\nnumber=1\ndepth=3\n[a:x]\ntype=item\nnumber=27\nmass=1\nsize=1,1,1\n") == 1 && items.issue_count == 0);
    check("a key of a later version is skipped",
          read_items(HEAD "[a:x]\ntype=item\nnumber=27\nmass=2\nsize=1,1,1\nsmell=nice\n") == 1 && items.entries[0].record.mass == 2.0f);
    check("a record that cannot be read has a stand-in", read_items(HEAD "[a:x]\ntype=item\nnumber=28\nmass=heavy\nsize=1,1,1\n") == 2 && items.issue_count == 1 &&
                                                             item_catalog_find(&items, "a", "x") == 28 && items.entries[1].record.mass > 0.0f);
}

static void test_bad_numbers(void)
{
    static const char *const bad[] = {"", "number=\n", "number=x\n", "number=-1\n", "number=26\n", "number=99999999999999999999\n", "number=27.5\n"};
    char text[200];
    size_t i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        snprintf(text, sizeof text, HEAD "[a:x]\ntype=item\n%smass=1\nsize=1,1,1\n", bad[i]);
        check("a wrong number has no place", read_items(text) == 0 && items.issue_count == 1);
    }
    snprintf(text, sizeof text, HEAD "[a:x]\ntype=item\nnumber=%d\nmass=1\nsize=1,1,1\n", CONTENT_ITEM_TYPES_WIRE);
    check("a number past the last one has no place", read_items(text) == 0 && items.issue_count == 1);
    check("a number that comes twice keeps the first",
          read_items(HEAD "[a:x]\ntype=item\nnumber=27\nmass=1\nsize=1,1,1\n[a:y]\ntype=item\nnumber=27\nmass=1\nsize=1,1,1\n") == 1 && items.issue_count == 1 &&
              item_catalog_find(&items, "a", "x") == 27 && item_catalog_find(&items, "a", "y") == -1);
    check("a header with no mod", read_items(HEAD "[x]\ntype=item\nnumber=27\nmass=1\nsize=1,1,1\n") == 0 && items.issue_count == 1);
    check("a body in the room of another kind", body_catalog_build(&bodies, HEAD "[a:h]\ntype=body\nnumber=9\nmodel=a\n", strlen(HEAD "[a:h]\ntype=body\nnumber=9\nmodel=a\n")) == 0 &&
                                                    bodies.issue_count == 1);
}

/* Changes in a good text: the reader must not read or write past its memory, and every record that it gives has a mod and a name. */
static void test_mutations(void)
{
    const ModBuild *build;
    unsigned seed = 77u;
    int i, k, whole = 1;

    texts[0] = "[gun]\n" THING "gun.bullet=shot\nfire_effect=pop\n[shot]\ntype=bullet\nmass=9g\ndrag=0.004\ncaliber=0.8cm\nlength=3cm\n[pop]\ntype=effect\nsound=x\n";
    texts[1] = "[car]\ntype=vehicle\nparent=overrosa:town\n[ds]\ntype=body\nmodel=ds\ngroup.hat=none,on:5\n";
    build = records_build(two, 2, read_text, NULL);
    for (i = 0; i < 20000; i++) {
        size_t length = build->client.length;
        /* A block of the exact size, so a tool that checks the memory sees a read past the end. */
        char *text = malloc(length);

        if (text == NULL)
            break;
        memcpy(text, build->client.bytes, length);
        for (k = 0; k < 3; k++) {
            seed = seed * 1664525u + 1013904223u;
            text[(seed >> 8) % length] = (char)(seed >> 24);
        }
        if (seed % 5u == 0)
            length = (seed >> 9) % length;
        item_catalog_build(&items, text, length);
        vehicle_catalog_build(&cars, text, length);
        body_catalog_build(&bodies, text, length);
        for (k = 0; k < items.count; k++)
            whole &= items.entries[k].mod[0] == 0 || items.entries[k].record.name[0] != 0;
        whole &= items.count <= CONTENT_NEW_ITEM_TYPES && cars.count <= CONTENT_NEW_VEHICLE_TYPES;
        free(text);
    }
    check("20000 changed texts", whole);
}

/* ---- a table that grows ---- */

static void test_many_statuses(void)
{
    static StatusCatalog statuses;
    size_t room = (size_t)(STATUS_MAX + 1) * 48, used = (size_t)0;
    char *text = malloc(room);
    int i;

    if (text == NULL)
        return;
    used = (size_t)snprintf(text, room, HEAD);
    for (i = 1; i <= 1000; i++)
        used += (size_t)snprintf(text + used, room - used, "[a:s%d]\ntype=status\nnumber=%d\n", i, i);
    status_catalog_build(&statuses, text, used);
    check("the table of the statuses grows", statuses.count == 1000 && statuses.room >= 1000 && statuses.room < 2000 && statuses.issue_count == 0 &&
                                                 status_catalog_resolve(&statuses, "a", "s1000") == 1000 && status_catalog_entry(&statuses, 1001) == NULL);
    used = (size_t)snprintf(text, room, HEAD "[a:x]\ntype=status\nnumber=%d\n[a:y]\ntype=status\nnumber=%d\n", STATUS_MAX, STATUS_MAX + 1);
    status_catalog_build(&statuses, text, used);
    check("the largest number, and one more", statuses.count == STATUS_MAX && statuses.room == STATUS_MAX && statuses.issue_count == 1 &&
                                                  status_catalog_entry(&statuses, STATUS_MAX) != NULL && status_catalog_entry(&statuses, 1) == NULL);
    status_catalog_build(&statuses, "", 0);
    check("no text, no statuses", statuses.count == 0 && status_catalog_entry(&statuses, 1) == NULL);
    status_catalog_free(&statuses);
    check("a table that is free", statuses.entries == NULL && statuses.room == 0 && status_catalog_entry(&statuses, 1) == NULL);
    free(text);
}

/* ---- the values of the owner ---- */

#define PRICE_MOD "id=a\nversion=1\n[option.rifle_price]\ntitle=Price\nkind=int\ndefault=700\nmin=100\nmax=5000\n[option.sold]\ntitle=Sold\nkind=bool\n" \
                  "default=true\n[option.glow]\ntitle=Glow\nkind=bool\ndefault=true\nside=player\n"

static ModBuild *owner_build(const char *owner, ModOptionFile *file)
{
    static const ModSource mod = {"a", "0"}, source = {"a", "1"};
    ModBuildInput input = {0};
    ModBuild *build;

    texts[0] = PRICE_MOD;
    texts[1] = "[gun]\n" THING "price=$rifle_price\n[extra]\n" THING "if=option.sold\n";
    if (!mod_options_read(owner, strlen(owner), file))
        return NULL;
    input.mods = &mod;
    input.mod_count = 1;
    input.sources = &source;
    input.source_count = 1;
    input.options = file->values;
    input.option_count = file->count;
    input.read = read_text;
    build = mod_build(&input);
    return build;
}

static void test_owner_values(void)
{
    static const struct {
        const char *name, *owner, *price, *warning;
        int records;
    } cases[] = {
        {"no value of the owner", "", "price=700\n", NULL, 2},
        {"a value of the owner", "; my server\r\n[a]\r\nrifle_price = 500\r\n", "price=500\n", NULL, 2},
        {"the id has no case", "[A]\nrifle_price=500", "price=500\n", NULL, 2},
        {"an option can turn a section off", "[a]\nsold=false\n", "price=700\n", NULL, 1},
        {"a value past the limit", "[a]\nrifle_price=9999\n", "price=700\n",
         "a: option rifle_price: invalid value \"9999\", expected a whole number from 100 to 5000, using \"700\"", 2},
        {"a value of another kind", "[a]\nrifle_price=5e2\n", "price=700\n", "a: option rifle_price: invalid value \"5e2\"", 2},
        {"an option that is not there", "[a]\nrifle_prise=500\n", "price=700\n", "a: unknown option \"rifle_prise\", did you mean \"rifle_price\"?", 2},
        {"a mod that is not there", "[b]\nx=1\ny=2\n[a]\nrifle_price=500\n", "price=500\n", "mod options: mod \"b\" not found", 2},
        {"the last value counts", "[a]\nrifle_price=500\nrifle_price=600\n", "price=600\n", "a: option rifle_price: more than one value, using the last one", 2},
        {"an option of the player", "[a]\nglow=false\n", "price=700\n", "a: option glow: each player sets it (side=player), ignored", 2},
    };
    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        ModOptionFile file;
        ModBuild *build = owner_build(cases[i].owner, &file);

        check(cases[i].name, build != NULL && file.problems.count == 0 && build->count == cases[i].records && build->issues.count == 0 &&
                                 strstr(build->server.bytes, cases[i].price) != NULL && build->warnings.count == (cases[i].warning != NULL) &&
                                 (cases[i].warning == NULL || has(&build->warnings, cases[i].warning)));
        if (build != NULL && build->warnings.count > 0 && getenv("RECORDS_LOG") != NULL)
            printf("  warning: %s\n", build->warnings.items[0]);
        mod_build_free(build);
        mod_options_free(&file);
    }
}

static void test_owner_file(void)
{
    static const char bad[] = "lost=1\n[a\n x=1\n[]\n[a]\nno value\n=5\nname=\ntext= a b \nlast=1";
    static char big[MOD_OPTION_VALUES_MAX * 4 + 64];
    ModOptionFile file;
    size_t i;
    int good;

    good = mod_options_read(bad, sizeof bad - 1, &file);
    check("the good lines of a bad file stay", good && file.count == 3 && strcmp(file.values[0].option, "name") == 0 && file.values[0].value[0] == 0 &&
                                                   strcmp(file.values[1].value, "a b") == 0 && strcmp(file.values[2].option, "last") == 0 &&
                                                   strcmp(file.values[2].value, "1") == 0 && strcmp(file.values[2].mod, "a") == 0);
    check("each bad line has its number", has(&file.problems, "mod_options.ini:1: option with no section") && has(&file.problems, "mod_options.ini:2: invalid section header \"[a\"") &&
                                              has(&file.problems, "mod_options.ini:4: invalid section header") && has(&file.problems, "mod_options.ini:6: [a] invalid line \"no value\"") &&
                                              has(&file.problems, "mod_options.ini:7: [a] invalid line"));
    mod_options_free(&file);
    strcpy(big, "[a]\n");
    for (i = 4; i + 4 < sizeof big; i += 4)
        memcpy(big + i, "x=1\n", 5);
    good = mod_options_read(big, strlen(big), &file);
    check("the number of values has a limit", good && file.count == MOD_OPTION_VALUES_MAX && file.problems.count == 1);
    mod_options_free(&file);
    check("an empty file", mod_options_read(NULL, 0, &file) && file.count == 0 && file.problems.count == 0);
    mod_options_free(&file);
}

int main(void)
{
    test_owner_values();
    test_owner_file();
    test_two_texts();
    test_map_files();
    test_actions_stay();
    test_parts_on_client();
    test_props_on_client();
    test_wrong_props();
    test_statuses();
    test_shops();
    test_map_things();
    test_many_statuses();
    test_unsafe();
    test_wrong_parts();
    test_rooms();
    test_last_wins();
    test_lists();
    test_reader();
    test_bad_numbers();
    test_mutations();
    printf("mod build: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
