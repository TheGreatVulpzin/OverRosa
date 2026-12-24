/* The reader of the item records (src/common/item_records.c). It checks the fields and the limits, the sections of one file,
 * the bad sections, and the two groups of fields (the client reads the shared group only). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static ItemRecord records[MAX_RECORDS];
static ItemIssue issues[MAX_ISSUES];

static int parse_as(const char *text, int client, ItemParse *parse)
{
    memset(parse, 0, sizeof *parse);
    memset(records, 0, sizeof records);
    parse->records = records;
    parse->max = MAX_RECORDS;
    parse->issues = issues;
    parse->max_issues = MAX_ISSUES;
    parse->client = client;
    return item_records_parse(parse, text, strlen(text));
}

static const char *two_items =
    "; two guns\n"
    "[ak_custom]\n"
    "title=Custom AK\n"
    "mass=3.5\n"
    "size=0.1, 0.2, 0.9\n"
    "gun=1\n"
    "fire_delay=8\n"
    "bullet_type=0\n"
    "ammo=30\n"
    "bullet_speed=10.67\n"
    "spread=0.0333\n"
    "point.muzzle=0,0,-0.625\n"
    "model=ak_custom\n"
    "price=500\n"
    "\n"
    "[pistol_x]\n"
    "mass=1.2\n"
    "size=0.1,0.15,0.3\n"
    "one_handed=1\n"
    "gun=1\n"
    "price=900\n";

static void test_two_sections(void)
{
    ItemParse parse;

    check("two sections give two records", parse_as(two_items, 0, &parse) == 2 && parse.issue_count == 0);
    check("the first record has its fields", strcmp(records[0].name, "ak_custom") == 0 && records[0].fire_delay == 8 &&
                                                 records[0].ammo == 30 && records[0].gun == 1 && records[0].price == 500);
    check("the size and the muzzle are read", records[0].size[2] > 0.89f && records[0].size[2] < 0.91f &&
                                                  entity_look_point(&records[0].look, "muzzle")[2] < -0.62f);
    check("the title is read, and a missing title is the name", strcmp(records[0].title, "Custom AK") == 0 &&
                                                                   strcmp(records[1].title, "pistol_x") == 0);
    check("the second record keeps its own fields", records[1].one_handed == 1 && records[1].price == 900 &&
                                                       records[1].ammo == 0);
    check("the order of the sections is the order of the records", strcmp(records[1].name, "pistol_x") == 0);
}

static void test_fits_in(void)
{
    ItemParse parse;

    check("fits_in is read", parse_as("[a]\nmass=1\nsize=1,1,1\nfits_in=AK-47, b\n", 0, &parse) == 1 &&
                                 strcmp(records[0].fits_in, "AK-47, b") == 0);
    check("fits_in with a control byte is refused", parse_as("[a]\nmass=1\nsize=1,1,1\nfits_in=a\tb\n", 0, &parse) == 0);
    check("fits_in that is empty is refused", parse_as("[a]\nmass=1\nsize=1,1,1\nfits_in=\n", 0, &parse) == 0);
}

static void test_events_and_points(void)
{
    ItemParse parse;
    char text[1024] = "[a]\nmass=1\nsize=1,1,1\n";
    const float *place;
    int i;

    check("the events and the points are read",
          parse_as("[a]\nmass=1\nsize=1,1,1\non_fire=bang\nON_load=none\non_hit_wall=other.mod:spark\npoint.muzzle=0.5,0,-1\npoint.my_lamp=1,2,3\n", 1, &parse) == 1 &&
              strcmp(entity_look_event(&records[0].look, "fire"), "bang") == 0 && strcmp(entity_look_event(&records[0].look, "load"), "none") == 0 &&
              strcmp(entity_look_event(&records[0].look, "hit_wall"), "other.mod:spark") == 0 && entity_look_event(&records[0].look, "unload") == NULL);
    place = entity_look_point(&records[0].look, "my_lamp");
    check("a point can have any name", place != NULL && place[0] == 1.0f && place[1] == 2.0f && place[2] == 3.0f &&
                                           entity_look_point(&records[0].look, "eject") == NULL);
    check("an event that comes twice is refused", parse_as("[a]\nmass=1\nsize=1,1,1\non_fire=x\non_fire=y\n", 0, &parse) == 0);
    check("a point that comes twice is refused", parse_as("[a]\nmass=1\nsize=1,1,1\npoint.a=0,0,0\npoint.A=0,0,0\n", 0, &parse) == 0);
    check("a point that is far away is refused", parse_as("[a]\nmass=1\nsize=1,1,1\npoint.a=0,0,33\n", 0, &parse) == 0);
    check("a point with two numbers is refused", parse_as("[a]\nmass=1\nsize=1,1,1\npoint.a=0,0\n", 0, &parse) == 0);
    check("a path is not an effect", parse_as("[a]\nmass=1\nsize=1,1,1\non_fire=../x\n", 0, &parse) == 0 &&
                                         parse_as("[a]\nmass=1\nsize=1,1,1\non_fire=a:b:c\n", 0, &parse) == 0);
    check("an event with no name is refused", parse_as("[a]\nmass=1\nsize=1,1,1\non_=x\n", 0, &parse) == 0);
    for (i = 0; i <= LOOK_EVENTS_MAX; i++)
        snprintf(text + strlen(text), sizeof text - strlen(text), "on_e%d=x\n", i);
    check("too many events are refused", parse_as(text, 0, &parse) == 0);
}

static void test_own_bullet(void)
{
    ItemParse parse;
    const char *head = "[a]\nmass=1\nsize=1,1,1\n";
    char text[400];

    snprintf(text, sizeof text, "%sbullet_mass=0.01\nbullet_drag=0.004\nbullet_caliber=0.008\nbullet_length=0.03\n", head);
    check("an own bullet is read", parse_as(text, 0, &parse) == 1 && records[0].own_bullet && records[0].bullet_caliber > 0.0079f);
    check("a client reads the own bullet", parse_as(text, 1, &parse) == 1 && records[0].own_bullet);
    snprintf(text, sizeof text, "%sbullet_mass=0.01\nbullet_drag=0.004\n", head);
    check("a part of the bullet group is refused", parse_as(text, 0, &parse) == 0 && parse.issue_count == 1);
    snprintf(text, sizeof text, "%sbullet_mass=0.01\nbullet_drag=0.004\nbullet_caliber=5\nbullet_length=0.03\n", head);
    check("a caliber over the limit is refused", parse_as(text, 0, &parse) == 0);
    check("a record with no bullet keys has no own bullet", parse_as(head, 0, &parse) == 1 && !records[0].own_bullet);
}

static void test_client_group(void)
{
    ItemParse parse;

    check("a client reads the records", parse_as(two_items, 1, &parse) == 2);
    check("a client gets no price", records[0].price == 0 && records[1].price == 0);
    check("a client gets the shared group", records[0].ammo == 30 && records[0].mass > 3.4f);
    check("a client still refuses a wrong price",
          parse_as("[a]\nmass=1\nsize=1,1,1\nprice=-3\n", 1, &parse) == 0 && parse.issue_count == 1);
    check("a client keeps an item with the label of a shop",
          parse_as("[a]\nmass=1\nsize=1,1,1\nshop=restaurant\n", 1, &parse) == 1 && records[0].shop == 0 && records[0].shop_label[0] == 0);
    check("a client still refuses a wrong label",
          parse_as("[a]\nmass=1\nsize=1,1,1\nshop=Big Label\n", 1, &parse) == 0 && parse.issue_count == 1);
}

static void test_shared_text(void)
{
    char out[1024];
    int length = item_records_shared_text(two_items, strlen(two_items), out, sizeof out);
    ItemParse parse;

    check("the shared text is made", length > 0);
    check("the shared text has no price", strstr(out, "price") == NULL);
    check("the shared text keeps the other keys", strstr(out, "fire_delay=8") != NULL && strstr(out, "[pistol_x]") != NULL);
    check("the shared text is a good file for the server too, except the price",
          parse_as(out, 0, &parse) == 2 && records[0].price == 0);
    check("a text that does not fit is refused", item_records_shared_text(two_items, strlen(two_items), out, 20) == -1);
}

static void test_bad_sections(void)
{
    ItemParse parse;

    check("a bad section leaves the others",
          parse_as("[good]\nmass=1\nsize=1,1,1\n[bad]\nmass=abc\nsize=1,1,1\n[also_good]\nmass=2\nsize=1,1,1\n", 0, &parse) == 2 &&
              parse.issue_count == 1 && strcmp(issues[0].section, "bad") == 0 && issues[0].line == 5);
    check("the reason is in the issue", strstr(issues[0].text, "mass") != NULL);
    check("a missing required key is refused", parse_as("[a]\nmass=1\n", 0, &parse) == 0 && parse.issue_count == 1);
    check("an unknown key is refused", parse_as("[a]\nmass=1\nsize=1,1,1\nspeed_hack=9\n", 0, &parse) == 0);
    check("a key twice is refused", parse_as("[a]\nmass=1\nmass=2\nsize=1,1,1\n", 0, &parse) == 0);
    check("a name twice in a file is refused",
          parse_as("[a]\nmass=1\nsize=1,1,1\n[A]\nmass=2\nsize=1,1,1\n", 0, &parse) == 1 && parse.issue_count == 1);
    check("a key before a section is refused", parse_as("mass=1\n[a]\nmass=1\nsize=1,1,1\n", 0, &parse) == 1 &&
                                                   parse.issue_count == 1);
    check("a name with a path is refused", parse_as("[../a]\nmass=1\nsize=1,1,1\n", 0, &parse) == 0);
    check("a name with a colon is refused", parse_as("[mod:a]\nmass=1\nsize=1,1,1\n", 0, &parse) == 0);
    check("a header with no end is refused", parse_as("[a\nmass=1\nsize=1,1,1\n", 0, &parse) == 0);
    check("a line with no equals is refused", parse_as("[a]\nmass 1\nsize=1,1,1\n", 0, &parse) == 0);
}

static void test_limits(void)
{
    ItemParse parse;

    check("a mass of 0 is refused", parse_as("[a]\nmass=0\nsize=1,1,1\n", 0, &parse) == 0);
    check("a mass over the limit is refused", parse_as("[a]\nmass=1001\nsize=1,1,1\n", 0, &parse) == 0);
    check("a size of 33 is refused", parse_as("[a]\nmass=1\nsize=1,33,1\n", 0, &parse) == 0);
    check("a size with 2 parts is refused", parse_as("[a]\nmass=1\nsize=1,1\n", 0, &parse) == 0);
    check("a size with 4 parts is refused", parse_as("[a]\nmass=1\nsize=1,1,1,1\n", 0, &parse) == 0);
    check("nan is refused", parse_as("[a]\nmass=nan\nsize=1,1,1\n", 0, &parse) == 0);
    check("inf is refused", parse_as("[a]\nmass=inf\nsize=1,1,1\n", 0, &parse) == 0);
    check("a number with letters is refused", parse_as("[a]\nmass=1kg\nsize=1,1,1\n", 0, &parse) == 0);
    check("a bullet type over the base is refused", parse_as("[a]\nmass=1\nsize=1,1,1\nbullet_type=4\n", 0, &parse) == 0);
    check("a fraction in an integer is refused", parse_as("[a]\nmass=1\nsize=1,1,1\nammo=1.5\n", 0, &parse) == 0);
    check("a negative price is refused", parse_as("[a]\nmass=1\nsize=1,1,1\nprice=-1\n", 0, &parse) == 0);
    check("a model name with a path is refused", parse_as("[a]\nmass=1\nsize=1,1,1\nmodel=../x\n", 0, &parse) == 0);
    check("a title with a control byte is refused", parse_as("[a]\nmass=1\nsize=1,1,1\ntitle=a\tb\n", 0, &parse) == 0);
    check("a long title is refused",
          parse_as("[a]\nmass=1\nsize=1,1,1\ntitle=0123456789012345678901234567890123\n", 0, &parse) == 0);
}

static void test_hostile(void)
{
    ItemParse parse;
    char line[400];
    static char big[ITEM_FILE_MAX_BYTES + 16];
    static char many[200000];
    size_t used = 0;
    int i;

    memset(line, 'a', sizeof line - 1);
    line[sizeof line - 1] = 0;
    check("a long line is refused", parse_as(line, 0, &parse) == 0 && parse.issue_count == 1);
    memset(big, ' ', sizeof big - 1);
    big[sizeof big - 1] = 0;
    check("a file over the limit is refused", parse_as(big, 0, &parse) == -1);
    check("an empty file gives nothing", parse_as("", 0, &parse) == 0 && parse.issue_count == 0);
    check("a file with a zero byte in a line is refused",
          item_records_parse(&parse, "[a]\nmass=1\0\nsize=1,1,1\n", 24) >= 0 && parse.issue_count >= 1);
    for (i = 0; i < ITEM_FILE_MAX_SECTIONS + 20; i++)
        used += (size_t)snprintf(many + used, sizeof many - used, "[s%d]\nmass=1\nsize=1,1,1\n", i);
    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = MAX_RECORDS;
    parse.issues = issues;
    parse.max_issues = MAX_ISSUES;
    check("a file with too many sections stops", item_records_parse(&parse, many, used) <= MAX_RECORDS &&
                                                     parse.issue_count >= 1);
    check("the issue list does not overflow", parse.issue_count <= MAX_ISSUES);
}

static void test_check(void)
{
    char why[128];

    check("a good file passes the check", item_records_check(two_items, strlen(two_items), why, sizeof why) == NULL);
    check("a file with a bad section fails the check",
          item_records_check("[a]\nmass=0\nsize=1,1,1\n", 22, why, sizeof why) != NULL && strncmp(why, ":2: ", 4) == 0);
    check("a file with no section fails the check", item_records_check("; nothing\n", 10, why, sizeof why) != NULL);
}

int main(void)
{
    test_two_sections();
    test_fits_in();
    test_events_and_points();
    test_own_bullet();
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
