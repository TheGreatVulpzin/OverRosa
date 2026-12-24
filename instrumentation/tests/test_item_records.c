/* The reader of the records with type=item (src/common/item_records.c, mod_records.c). It checks the fields and the limits, the sections
 * of one file, the bad sections, and the keys of the server (a client drops them). It also checks the bullet that a gun can name. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bullet_records.h"
#include "item_records.h"

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

enum { MAX_RECORDS = 64, MAX_ISSUES = 16 };

/* The start of a section with the name "a". */
#define A "[a]\ntype=item\n"
/* A section "a" with the keys that it needs. */
#define GOOD A "mass=1\nsize=1,1,1\n"

static ItemRecord records[MAX_RECORDS];
/* The last place is a guard: the reader must not write past the room that it gets. */
static ModIssue issues[MAX_ISSUES + 1];

static void start_parse(ModParse *parse, int client)
{
    memset(parse, 0, sizeof *parse);
    memset(records, 0, sizeof records);
    parse->records = records;
    parse->max = MAX_RECORDS;
    parse->issues = issues;
    parse->max_issues = MAX_ISSUES;
    parse->client = client;
}

static int parse_as(const char *text, int client, ModParse *parse)
{
    start_parse(parse, client);
    return mod_records_parse(&mod_type_item, parse, text, strlen(text));
}

static const char *two_items =
    "; two guns\n"
    "[ak_custom]\n"
    "type=item\n"
    "title=Custom AK\n"
    "mass=3.5\n"
    "size=0.1, 0.2, 0.9\n"
    "gun.bullet=overrosa:ak47_bullet\n"
    "gun.fire_delay=8\n"
    "ammo=30\n"
    "gun.bullet_speed=10.67\n"
    "gun.spread=0.0333\n"
    "point.muzzle=0,0,-0.625\n"
    "model=ak_custom\n"
    "price=500\n"
    "shop=overrosa:guns\n"
    "\n"
    "[pistol_x]\n"
    "type=item\n"
    "mass=1.2\n"
    "size=0.1,0.15,0.3\n"
    "hold_type=pistol\n"
    "gun.bullet=overrosa:9mm_bullet\n"
    "price=900\n";

static void test_two_sections(void)
{
    ModParse parse;

    check("two sections give two records", parse_as(two_items, 0, &parse) == 2 && parse.issue_count == 0);
    check("the first record has its fields", strcmp(records[0].name, "ak_custom") == 0 && records[0].gun.fire_delay == 8 &&
                                                 records[0].ammo == 30 && strcmp(records[0].gun.bullet, "overrosa:ak47_bullet") == 0 &&
                                                 records[0].hold_type == ITEM_HOLD_RIFLE && records[0].sale.price == 500 &&
                                                 strcmp(records[0].sale.shop, "overrosa:guns") == 0);
    check("the size and the muzzle are read", records[0].size[2] > 0.89f && records[0].size[2] < 0.91f &&
                                                  entity_look_point(&records[0].look, "muzzle")[2] < -0.62f);
    check("the title is read, and a missing title is the name", strcmp(records[0].title, "Custom AK") == 0 &&
                                                                   strcmp(records[1].title, "pistol_x") == 0);
    check("the second record keeps its own fields", records[1].hold_type == ITEM_HOLD_PISTOL && records[1].sale.price == 900 &&
                                                       records[1].ammo == 0);
    check("the order of the sections is the order of the records", strcmp(records[1].name, "pistol_x") == 0);
}

static void test_fits_in(void)
{
    ModParse parse;

    check("fits_in is read with no spaces", parse_as(GOOD "fits_in=AK-47, b\n", 0, &parse) == 1 && strcmp(records[0].fits_in, "AK-47,b") == 0);
    check("fits_in with a control byte is refused", parse_as(GOOD "fits_in=a\tb\n", 0, &parse) == 0 && parse.issue_count == 1);
    check("fits_in that is empty is refused", parse_as(GOOD "fits_in=\n", 0, &parse) == 0 && parse.issue_count == 1);
}

static void test_events_and_points(void)
{
    ModParse parse;
    char text[1024] = GOOD;
    const float *place;
    int i;

    check("the events and the points are read",
          parse_as(GOOD "fire_effect=bang\nload_EFFECT=none\nhit_wall_effect=other.mod:spark\npoint.muzzle=0.5,0,-1\npoint.my_lamp=1,2,3\n", 1,
                   &parse) == 1 &&
              strcmp(entity_look_event(&records[0].look, "fire"), "bang") == 0 && strcmp(entity_look_event(&records[0].look, "load"), "none") == 0 &&
              strcmp(entity_look_event(&records[0].look, "hit_wall"), "other.mod:spark") == 0 && entity_look_event(&records[0].look, "unload") == NULL);
    place = entity_look_point(&records[0].look, "my_lamp");
    check("a point can have any name", place != NULL && place[0] == 1.0f && place[1] == 2.0f && place[2] == 3.0f &&
                                           entity_look_point(&records[0].look, "eject") == NULL);
    check("an event that comes twice is refused", parse_as(GOOD "fire_effect=x\nfire_effect=y\n", 0, &parse) == 0);
    check("a point that comes twice is refused", parse_as(GOOD "point.a=0,0,0\npoint.A=0,0,0\n", 0, &parse) == 0);
    check("a point that is far away is refused", parse_as(GOOD "point.a=0,0,33\n", 0, &parse) == 0);
    check("a point with two numbers is refused", parse_as(GOOD "point.a=0,0\n", 0, &parse) == 0);
    check("a path is not an effect", parse_as(GOOD "fire_effect=../x\n", 0, &parse) == 0 && parse_as(GOOD "fire_effect=a:b:c\n", 0, &parse) == 0);
    check("an event with no name is refused", parse_as(GOOD "_effect=x\n", 0, &parse) == 0);
    for (i = 0; i <= LOOK_EVENTS_MAX; i++)
        snprintf(text + strlen(text), sizeof text - strlen(text), "e%d_effect=x\n", i);
    check("too many events are refused", parse_as(text, 0, &parse) == 0);
}

static void test_bullets(void)
{
    static const char good[] = "[round]\ntype=bullet\nmass=0.01\ndrag=0.004\ncaliber=0.008\nlength=0.03\n[a]\ntype=item\nmass=1\nsize=1,1,1\n"
                               "gun.bullet=round\n";
    static BulletRecord bullets[2];
    ModParse parse, rounds = {0};
    int client;

    for (client = 0; client < 2; client++) {
        memset(&rounds, 0, sizeof rounds);
        rounds.records = bullets;
        rounds.max = 2;
        rounds.client = client;
        check("both sides read the bullet", mod_records_parse(&mod_type_bullet, &rounds, good, strlen(good)) == 1 &&
                                                strcmp(bullets[0].name, "round") == 0 && bullets[0].caliber > 0.0079f);
        check("both sides read the gun that names it",
              parse_as(good, client, &parse) == 1 && strcmp(records[0].gun.bullet, "round") == 0 && parse.issue_count == 0);
    }
    memset(&rounds, 0, sizeof rounds);
    rounds.records = bullets;
    rounds.max = 2;
    check("a bullet with a part of its keys is refused",
          mod_records_parse(&mod_type_bullet, &rounds, "[r]\ntype=bullet\nmass=0.01\ndrag=0.004\n", 37) == 0 && rounds.issue_count == 1);
    rounds.issue_count = 0;
    check("a caliber over the limit is refused",
          mod_records_parse(&mod_type_bullet, &rounds, "[r]\ntype=bullet\nmass=0.01\ndrag=0.004\ncaliber=5\nlength=0.03\n",
                            strlen("[r]\ntype=bullet\nmass=0.01\ndrag=0.004\ncaliber=5\nlength=0.03\n")) == 0 &&
              rounds.issue_count == 1);
    check("a record with no gun keys is not a gun", parse_as(GOOD, 0, &parse) == 1 && records[0].gun.bullet[0] == 0);
    check("a gun key with no bullet is refused", parse_as(GOOD "gun.spread=0.1\n", 0, &parse) == 0 && parse.issue_count == 1);
    check("a hold type with no bullet is refused", parse_as(GOOD "hold_type=pistol\n", 0, &parse) == 0 && parse.issue_count == 1);
    check("an item has no keys of a bullet", parse_as(GOOD "caliber=0.008\n", 0, &parse) == 0 && parse.issue_count == 1);
}

static void test_client_group(void)
{
    ModParse parse;

    check("a client reads the records", parse_as(two_items, 1, &parse) == 2);
    check("a client gets no price and no shop", records[0].sale.price == 0 && records[1].sale.price == 0 && records[0].sale.shop[0] == 0);
    check("a client gets the shared keys", records[0].ammo == 30 && records[0].mass > 3.4f);
    check("a client still refuses a wrong price", parse_as(GOOD "price=-3\n", 1, &parse) == 0 && parse.issue_count == 1);
    check("a client keeps an item with the label of a shop",
          parse_as(GOOD "shop=restaurant\n", 1, &parse) == 1 && records[0].sale.shop[0] == 0);
    check("a client still refuses a wrong label", parse_as(GOOD "shop=Big Label\n", 1, &parse) == 0 && parse.issue_count == 1);
}

static void test_shared_text(void)
{
    char out[1024];
    int length = mod_records_shared(two_items, strlen(two_items), out, sizeof out);
    ModParse parse;

    check("the shared text is made", length > 0 && length == (int)strlen(out));
    check("the shared text has no price and no shop", strstr(out, "price") == NULL && strstr(out, "shop=") == NULL);
    check("the shared text keeps the other keys", strstr(out, "gun.fire_delay=8") != NULL && strstr(out, "[pistol_x]") != NULL);
    check("the shared text is a good file for the server too, except the price",
          parse_as(out, 0, &parse) == 2 && records[0].sale.price == 0);
    check("a text that does not fit is refused", mod_records_shared(two_items, strlen(two_items), out, 20) == -1);
}

static void test_bad_sections(void)
{
    ModParse parse;

    check("a bad section leaves the others",
          parse_as("[good]\ntype=item\nmass=1\nsize=1,1,1\n[bad]\ntype=item\nmass=abc\nsize=1,1,1\n[also_good]\ntype=item\nmass=2\nsize=1,1,1\n",
                   0, &parse) == 2 &&
              parse.issue_count == 1 && strcmp(issues[0].section, "bad") == 0 && issues[0].line == 7);
    check("the reason is in the issue", strstr(issues[0].text, "mass") != NULL);
    check("a missing required key is refused", parse_as(A "mass=1\n", 0, &parse) == 0 && parse.issue_count == 1);
    check("an unknown key is refused", parse_as(GOOD "speed_hack=9\n", 0, &parse) == 0);
    check("a key twice is refused", parse_as(A "mass=1\nmass=2\nsize=1,1,1\n", 0, &parse) == 0);
    check("a name twice in a file is refused",
          parse_as(GOOD "[A]\ntype=item\nmass=2\nsize=1,1,1\n", 0, &parse) == 1 && parse.issue_count == 1);
    check("a key before a section is refused", parse_as("mass=1\n" GOOD, 0, &parse) == 1 && parse.issue_count == 1);
    check("a name with a path is refused", parse_as("[../a]\ntype=item\nmass=1\nsize=1,1,1\n", 0, &parse) == 0 && parse.issue_count == 1);
    check("a name with a colon is refused", parse_as("[mod:a]\ntype=item\nmass=1\nsize=1,1,1\n", 0, &parse) == 0 && parse.issue_count == 1);
    check("a header with no end is refused", parse_as("[a\ntype=item\nmass=1\nsize=1,1,1\n", 0, &parse) == 0 && parse.issue_count == 1);
    check("a line with no equals is refused", parse_as(A "mass 1\nsize=1,1,1\n", 0, &parse) == 0);
}

static void test_limits(void)
{
    ModParse parse;

    check("a mass of 0 is refused", parse_as(A "mass=0\nsize=1,1,1\n", 0, &parse) == 0);
    check("a mass over the limit is refused", parse_as(A "mass=1001\nsize=1,1,1\n", 0, &parse) == 0);
    check("a size of 33 is refused", parse_as(A "mass=1\nsize=1,33,1\n", 0, &parse) == 0);
    check("a size with 2 parts is refused", parse_as(A "mass=1\nsize=1,1\n", 0, &parse) == 0);
    check("a size with 4 parts is refused", parse_as(A "mass=1\nsize=1,1,1,1\n", 0, &parse) == 0);
    check("nan is refused", parse_as(A "mass=nan\nsize=1,1,1\n", 0, &parse) == 0);
    check("inf is refused", parse_as(A "mass=inf\nsize=1,1,1\n", 0, &parse) == 0);
    check("a mass with its unit is read", parse_as(A "mass=1kg\nsize=1,1,1\n", 0, &parse) == 1 && records[0].mass == 1.0f);
    check("a number with letters is refused", parse_as(A "mass=1kgx\nsize=1,1,1\n", 0, &parse) == 0);
    check("a unit of another kind is refused", parse_as(A "mass=1m\nsize=1,1,1\n", 0, &parse) == 0);
    check("a wrong bullet name is refused", parse_as(GOOD "gun.bullet=a b\n", 0, &parse) == 0);
    check("a fraction in an integer is refused", parse_as(GOOD "ammo=1.5\n", 0, &parse) == 0);
    check("a negative price is refused", parse_as(GOOD "price=-1\n", 0, &parse) == 0);
    check("a model name with a path is refused", parse_as(GOOD "model=../x\n", 0, &parse) == 0);
    check("a title with a control byte is refused", parse_as(GOOD "title=a\tb\n", 0, &parse) == 0);
    check("a long title is refused", parse_as(GOOD "title=0123456789012345678901234567890123\n", 0, &parse) == 0);
}

static void test_hostile(void)
{
    static const char zero[] = A "mass=1\0\nsize=1,1,1\n";
    ModParse parse;
    ModIssue guard;
    ItemRecord *all;
    char line[400];
    static char big[MOD_FILE_MAX_BYTES + 16];
    static char many[200000];
    size_t used = 0;
    int i, sections = mod_type_item.max_sections;

    memset(line, 'a', sizeof line - 1);
    line[sizeof line - 1] = 0;
    check("a long line is refused", parse_as(line, 0, &parse) == 0 && parse.issue_count == 1);
    memset(big, ' ', sizeof big - 1);
    big[sizeof big - 1] = 0;
    check("a file over the limit is refused", parse_as(big, 0, &parse) == -1);
    check("an empty file gives nothing", parse_as("", 0, &parse) == 0 && parse.issue_count == 0);
    start_parse(&parse, 0);
    check("a file with a zero byte in a line is refused",
          mod_records_parse(&mod_type_item, &parse, zero, sizeof zero - 1) == 0 && parse.issue_count >= 1);
    for (i = 0; i < sections + 20; i++)
        used += (size_t)snprintf(many + used, sizeof many - used, "[s%d]\ntype=item\nmass=1\nsize=1,1,1\n", i);
    start_parse(&parse, 0);
    memset(&issues[MAX_ISSUES], 0x5a, sizeof issues[0]);
    memset(&guard, 0x5a, sizeof guard);
    check("a file with more sections than the room stops",
          mod_records_parse(&mod_type_item, &parse, many, used) == MAX_RECORDS && parse.issue_count > MAX_ISSUES);
    check("the issue list does not overflow", memcmp(&issues[MAX_ISSUES], &guard, sizeof guard) == 0);
    all = (ItemRecord *)calloc((size_t)sections + 20, sizeof *all);
    start_parse(&parse, 0);
    parse.records = all;
    parse.max = sections + 20;
    check("a file with too many sections stops",
          all != NULL && mod_records_parse(&mod_type_item, &parse, many, used) == sections && parse.issue_count == 1);
    free(all);
}

static void test_check(void)
{
    static const char bad[] = A "mass=0\nsize=1,1,1\n";
    char why[MOD_ISSUE_TEXT_SIZE];

    check("a good file passes the check", mod_records_check(two_items, strlen(two_items), why, sizeof why) == NULL);
    check("a file with a bad section fails the check",
          mod_records_check(bad, strlen(bad), why, sizeof why) != NULL && strncmp(why, ":3: ", 4) == 0);
    check("a file with no section fails the check", mod_records_check("; nothing\n", 10, why, sizeof why) != NULL);
}

int main(void)
{
    test_two_sections();
    test_fits_in();
    test_events_and_points();
    test_bullets();
    test_client_group();
    test_shared_text();
    test_bad_sections();
    test_limits();
    test_hostile();
    test_check();
    if (failures == 0)
        puts("item record tests passed");
    return failures == 0 ? 0 : 1;
}
