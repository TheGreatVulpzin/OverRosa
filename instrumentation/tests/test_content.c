/* The files of content/ (src/common/mod_records.c), the vehicle records and the vehicle catalog. A section has a type, each reader takes
 * its own sections, and a server and a client read the same records. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_message.h"
#include "body_records.h"
#include "item_catalog.h"
#include "records_help.h"
#include "vehicle_catalog.h"

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

static const char mixed[] =
    "; a file with two types\n"
    "[ak]\n"
    "type=item\n"
    "mass=3\n"
    "size=1,1,1\n"
    "price=500\n"
    "\n"
    "[racer]\n"
    "type=VEHICLE\n"
    "parent=overrosa:turbo\n"
    "mass=700\n"
    "scale=1,1,1.25\n"
    "price=30000\n"
    "shop=overrosa:cars\n";

static ItemRecord item_records[8];
static VehicleRecord records[8];
static ModIssue issues[8];

/* Read the sections of one type. "out" has room for 8 records. */
static int read_type(const ModType *type, void *out, const char *text, ModParse *parse)
{
    memset(parse, 0, sizeof *parse);
    parse->records = out;
    parse->max = 8;
    parse->issues = issues;
    parse->max_issues = 8;
    return mod_records_parse(type, parse, text, strlen(text));
}

static void test_types(void)
{
    ModParse parse;
    static const char late[] = "[ak]\ntype=item\nmass=3\nsize=1,1,1\n[racer]\ntype=vehicle\nparent=overrosa:plane\n";

    check("the item reader takes the item and not the car",
          read_type(&mod_type_item, item_records, mixed, &parse) == 1 && parse.issue_count == 0 && strcmp(item_records[0].name, "ak") == 0);
    check("the car reader takes the car and not the item",
          read_type(&mod_type_vehicle, records, mixed, &parse) == 1 && parse.issue_count == 0 && strcmp(records[0].name, "racer") == 0);
    check("an issue has the line of the whole file",
          read_type(&mod_type_vehicle, records, late, &parse) == 0 && parse.issue_count == 1 && issues[0].line == 7);
}

static void test_bad_types(void)
{
    ModParse parse;
    const char *none = "[a]\nmass=1\nsize=1,1,1\n";
    const char *unknown = "[a]\ntype=plane\nmass=1\n";
    const char *twice = "[a]\ntype=item\ntype=item\nmass=1\n";

    check("a section with no type gives no record",
          read_type(&mod_type_item, item_records, none, &parse) == 0 && parse.issue_count == 1 && issues[0].line == 1 &&
              strstr(issues[0].text, "missing") != NULL);
    check("a type that is not known is an issue",
          read_type(&mod_type_item, item_records, unknown, &parse) == 0 && parse.issue_count == 1 && issues[0].line == 2 &&
              strstr(issues[0].text, "type: invalid value \"plane\", expected item, vehicle, prop, body, bullet, effect, action, status, shop, location, spawn_point, placement, light, team, mission, sound, ui, combat, input or sky") != NULL);
    check("two type lines are an issue",
          read_type(&mod_type_item, item_records, twice, &parse) == 0 && parse.issue_count == 1 && issues[0].line == 3 &&
              strstr(issues[0].text, "duplicate") != NULL);
    check("only one reader tells a bad type", read_type(&mod_type_vehicle, records, twice, &parse) == 0 && parse.issue_count == 0);
}

static void test_check(void)
{
    char why[MOD_ISSUE_TEXT_SIZE];
    const char *only_car = "[a]\ntype=vehicle\nparent=overrosa:town\n";
    const char *bad_car = "[a]\ntype=vehicle\nparent=overrosa:plane\n";
    const char *bad_item = "[a]\ntype=item\nmass=0\nsize=1,1,1\n";

    check("a mixed file passes the check", records_check(mixed, strlen(mixed), why, sizeof why) == NULL);
    check("a file with only a car passes the check", records_check(only_car, strlen(only_car), why, sizeof why) == NULL);
    check("a bad car fails the check", records_check(bad_car, strlen(bad_car), why, sizeof why) != NULL && why[0] == ':');
    check("a bad item fails the check", records_check(bad_item, strlen(bad_item), why, sizeof why) != NULL);
    check("a file with no section fails the check", records_check("; nothing\n", 10, why, sizeof why) != NULL);
    check("a section with no type fails the check", records_check("[a]\nmass=1\n", 11, why, sizeof why) != NULL);
}

static void test_vehicle_records(void)
{
    ModParse parse;
    const char *good = "[a]\ntype=vehicle\nparent=overrosa:Turbo\ntitle=Fast One\nmass=700\ndrive.power=1.5\nscale=1,1.25,1.5\nprice=30000\n"
                       "shop=overrosa:cars\n[b]\ntype=vehicle\nparent=overrosa:town\n";
    int added;

    added = read_type(&mod_type_vehicle, records, good, &parse);
    check("two good cars", added == 2 && parse.issue_count == 0);
    check("the fields", records[0].parent == 4 && records[0].mass == 700.0f && records[0].drive.power == 1.5f &&
                            records[0].scale[2] == 1.5f && records[0].sale.price == 30000 && strcmp(records[0].sale.shop, "overrosa:cars") == 0 &&
                            strcmp(records[0].title, "Fast One") == 0);
    check("the defaults", records[1].parent == 0 && records[1].mass == 0.0f && records[1].scale[0] == 1.0f &&
                              records[1].sale.price == MOD_PRICE_NOT_SET && records[1].sale.shop[0] == 0 &&
                              strcmp(records[1].title, "b") == 0);

#define BAD(name, keys)                                                                                                 \
    check(name, read_type(&mod_type_vehicle, records, "[a]\ntype=vehicle\n" keys, &parse) == 0 && parse.issue_count == 1)
    BAD("no base", "mass=700\n");
    BAD("a base that is not known", "parent=overrosa:plane\n");
    BAD("a base with no prefix", "parent=town\n");
    BAD("a mass under the limit", "parent=overrosa:town\nmass=10\n");
    BAD("a mass over the limit", "parent=overrosa:town\nmass=50000\n");
    BAD("a scale over the limit", "parent=overrosa:town\nscale=1,1,3\n");
    BAD("a scale under the limit", "parent=overrosa:town\nscale=0.1,1,1\n");
    BAD("a scale with two numbers", "parent=overrosa:town\nscale=1,1\n");
    BAD("a power of zero", "parent=overrosa:town\ndrive.power=0\n");
    BAD("a key that is not known", "parent=overrosa:town\nwheels=5\n");
    BAD("a key twice", "parent=overrosa:town\nparent=overrosa:limo\n");
    BAD("a price under zero", "parent=overrosa:town\nprice=-1\n");
    BAD("a title with a control character", "parent=overrosa:town\ntitle=a\tb\n");
#undef BAD
    check("a price of zero is a price", read_type(&mod_type_vehicle, records, "[a]\ntype=vehicle\nparent=overrosa:town\nprice=0\n", &parse) == 1 &&
                                            records[0].sale.price == 0);
    check("a name twice", read_type(&mod_type_vehicle, records, "[a]\ntype=vehicle\nparent=overrosa:town\n[A]\ntype=vehicle\nparent=overrosa:limo\n",
                                    &parse) == 1 &&
                              parse.issue_count == 1);
}

typedef struct FakeFile {
    const char *file;
    const char *text;
} FakeFile;

static const FakeFile *files;
static int file_total;

static int fake_read(void *context, const char *file, char *buffer, size_t size)
{
    int i;

    (void)context;
    for (i = 0; i < file_total; i++)
        if (strcmp(files[i].file, file) == 0) {
            size_t n = strlen(files[i].text);

            if (n > size)
                return -1;
            memcpy(buffer, files[i].text, n);
            return (int)n;
        }
    return -1;
}

static void source(ModSource *s, const char *mod, const char *file)
{
    memset(s, 0, sizeof *s);
    snprintf(s->mod, sizeof s->mod, "%s", mod);
    snprintf(s->file, sizeof s->file, "%s", file);
}

/* Build a catalog from the records file of the sources. "client" takes the text of the clients. */
static int build_cars(VehicleCatalog *catalog, const ModSource *sources, int count, int client)
{
    const ModBuild *build = records_build(sources, count, fake_read, NULL);
    const ModBuildText *text = client ? &build->client : &build->server;

    return vehicle_catalog_build(catalog, text->bytes, text->length);
}

static int build_items(ItemCatalog *catalog, const ModSource *sources, int count, int client)
{
    const ModBuild *build = records_build(sources, count, fake_read, NULL);
    const ModBuildText *text = client ? &build->client : &build->server;

    return item_catalog_build(catalog, text->bytes, text->length);
}

static VehicleCatalog cars, client_cars;
static ItemCatalog things;

static void test_catalogs(void)
{
    static const FakeFile two[] = {
        {"a/content/all.ini", mixed},
        {"a/content/old.ini", "[knife]\ntype=item\nmass=0.5\nsize=1,1,1\n"},
        {"b/content/cars.ini", "[racer]\ntype=vehicle\nparent=overrosa:beamer\nprice=1000\n[bad]\ntype=vehicle\nparent=none\n"},
    };
    ModSource src[3];

    files = two;
    file_total = 3;
    source(&src[0], "a", "a/content/all.ini");
    source(&src[1], "a", "a/content/old.ini");
    source(&src[2], "b", "b/content/cars.ini");
    check("the vehicle catalog takes the cars", build_cars(&cars, src, 3, 0) == 2);
    check("the numbers come after the base types", vehicle_catalog_find(&cars, "a", "racer") == CONTENT_OBJECT_TYPES_BASE &&
                                                       vehicle_catalog_find(&cars, "b", "racer") == CONTENT_OBJECT_TYPES_BASE + 1);
    check("a bad car has no place and an issue", vehicle_catalog_find(&cars, "b", "bad") == -1 && records_last->issues.count == 1);
    check("the find has no case", vehicle_catalog_find(&cars, "A", "RACER") == CONTENT_OBJECT_TYPES_BASE);
    build_cars(&client_cars, src, 3, 1);
    check("a client gets the price", client_cars.entries[0].record.sale.price == cars.entries[0].record.sale.price &&
                                        cars.entries[0].record.sale.price == 30000 &&
                                        client_cars.entries[0].record.mass == cars.entries[0].record.mass);
    check("the item catalog takes the items of all the files",
          build_items(&things, src, 3, 0) == 2 && item_catalog_find(&things, "a", "ak") >= 0 &&
              item_catalog_find(&things, "a", "knife") >= 0 && item_catalog_find(&things, "a", "racer") == -1);
    check("the item catalog has no issue for the cars", things.issue_count == 0);
}

static void test_full(void)
{
    char *text = (char *)malloc(64 * 1024);
    FakeFile one[1];
    ModSource src[1];
    size_t used = 0;
    int i;

    for (i = 0; i < CONTENT_NEW_VEHICLE_TYPES; i++)
        used += (size_t)sprintf(text + used, "[c%d]\ntype=vehicle\nparent=overrosa:town\n", i);
    one[0].file = "g/content/many.ini";
    one[0].text = text;
    files = one;
    file_total = 1;
    source(&src[0], "g", "g/content/many.ini");
    check("a catalog that is exactly full is kept", build_cars(&cars, src, 1, 0) == CONTENT_NEW_VEHICLE_TYPES &&
                                                        records_last->issues.count == 0);
    check("the last number is below the wire limit", vehicle_catalog_find(&cars, "g", "c63") == CONTENT_OBJECT_TYPES_BASE + 63 &&
                                                         CONTENT_OBJECT_TYPES_BASE + 63 < 256);
    used += (size_t)sprintf(text + used, "[extra]\ntype=vehicle\nparent=overrosa:town\n");
    check("one more has no number", build_cars(&cars, src, 1, 0) == CONTENT_NEW_VEHICLE_TYPES && records_last->issues.count == 1);
    free(text);
}

/* A body of overrosa:custom read after many changes of one good text: the reader must answer for each change and must not read out of
 * the text. A good text stays good. */
static void test_custom_mutations(void)
{
    static const char good[] =
        "[wedge]\ntype=vehicle\n\nparent=overrosa:custom\nmass=20\nframe=4\np0=0,0,0,1\np1=1,0,0,1\np2=0,1,0,1\np3=0,0,1,1\n"
        "b0=0,1\nb1=0,2\nb2=0,3\nb3=1,2\nb4=1,3\nb5=2,3\nt0=0,1,2,1,0\nt1=0,1,3,1,0\nw0=0,1,0.5,0.3,10,0\ns0=0,0,0\n";
    char text[sizeof good], why[MOD_ISSUE_TEXT_SIZE];
    unsigned seed = 12345u;
    int i, accepted = 0;

    why[0] = 0;
    check("the wedge is good", records_check(good, sizeof good - 1, why, sizeof why) == NULL);
    if (why[0] != 0)
        printf("why: %s\n", why);
    for (i = 0; i < 20000; i++) {
        size_t length = sizeof good - 1, edits = 1u + (seed >> 28) % 3u, k;

        memcpy(text, good, sizeof good);
        for (k = 0; k < edits; k++) {
            seed = seed * 1664525u + 1013904223u;
            text[(seed >> 8) % length] = (char)(seed >> 24);
        }
        seed = seed * 1664525u + 1013904223u;
        if ((seed >> 16) % 4u == 0)
            length = (seed >> 8) % length;
        accepted += records_check(text, length, why, sizeof why) == NULL;
    }
    check("some changes stay good and some do not", accepted > 0 && accepted < 20000);
}

/* The exact texts, one for each kind of problem and each reader. All of them have the form of mod_message.h. */
static void test_texts(void)
{
    static const struct {
        const char *file, *text;
    } cases[] = {
        {"[a]\ntype=efect\nsound=x\n", ":2: [a] type: invalid value \"efect\", expected item, vehicle, prop, body, bullet, effect, action, status, shop, location, spawn_point, placement, light, team, mission, sound, ui, combat, input or sky"},
        {"[a]\nsound=x\n", ":1: [a] missing key \"type\""},
        {"[a]\ntype=item\ntype=item\n", ":3: [a] duplicate key \"type\""},
        {"[a]\ntype=effect\nsound=x\nsound_volum=2\n", ":4: [a] unknown key \"sound_volum\", did you mean \"sound_volume\"?"},
        {"[a]\ntype=effect\nsound=x\nzebra=2\n", ":4: [a] unknown key \"zebra\""},
        {"[a]\ntype=effect\nsound=x\nsound_volume=9\n", ":4: [a] sound_volume: invalid value \"9\", expected a number from 0 to 4, or low..high"},
        {"[a]\ntype=effect\nsound=x\ncount=1.5\n", ":4: [a] count: invalid value \"1.5\", expected a whole number from 0 to 64"},
        {"[a]\ntype=effect\ntexture=x\nglow=1\n", ":4: [a] glow: invalid value \"1\", expected true or false"},
        {"[a]\ntype=effect\ntexture=x\ncolor=1, 2, 3\n", ":4: [a] color: invalid value \"1, 2, 3\", expected a color such as #FF8000 or 1, 0.5, 0, or 2 to 8 of them with > between them"},
        {"[a]\ntype=effect\nsound=my pop\n", ":3: [a] sound: invalid value \"my pop\", expected a sound name or a file name with no space, folder or extension"},
        {"[a]\ntype=effect\nsound=x\nend_effect=a b\n",
         ":4: [a] end_effect: invalid value \"a b\", expected effect or sound name, mod:name, overrosa:name or none"},
        {"[a]\ntype=effect\nmodel=cap\nframes=2, 2\n", ":1: [a] frames: requires texture"},
        {"[a]\ntype=effect\nsound=x\nland_effect=b\n", ":1: [a] land_effect: requires model or collision"},
        {"[a]\ntype=effect\nsound\n", ":3: [a] invalid line \"sound\", expected key=value"},
        {"[a]\ntype=effect\nsound=x\n[b/c]\ntype=effect\nsound=x\n", ":4: invalid section name \"b/c\", expected letters, digits, _, - and ."},
        {"[a]\ntype=item\nmass=1\n", ":1: [a] missing key \"size\""},
        {"[a]\ntype=item\nmass=heavy\n", ":3: [a] mass: invalid value \"heavy\", expected a mass from 0.001kg to 1000kg"},
        {"[a]\ntype=item\nsize=1,2\n", ":3: [a] size: invalid value \"1,2\", expected three numbers x, y, z from 0.001m to 32m"},
        {"[a]\ntype=item\nmas=1\n", ":3: [a] unknown key \"mas\", did you mean \"mass\"?"},
        {"[a]\ntype=item\nmass=1\nsize=1,1,1\ngun.fire_delay=1\n", ":1: [a] gun.fire_delay: requires gun.bullet"},
        {"[a]\ntype=item\nfire_effect=a b\n", ":3: [a] fire_effect: invalid value \"a b\", expected effect or sound name, mod:name, overrosa:name or none"},
        {"[a]\ntype=item\nfire_effect=x\nfire_effect=y\n", ":4: [a] duplicate key \"fire_effect\""},
        {"[a]\ntype=item\npoint.grip=1, 2\n", ":3: [a] point.grip: invalid value \"1, 2\", expected three numbers x, y, z from -32m to 32m"},
        {"[a]\ntype=item\npoint.a-b=1, 2, 3\n", ":3: [a] invalid key \"point.a-b\", expected point.<name> with letters, digits and _ (max 23)"},
        {"[a]\ntype=vehicle\nparent=overrosa:towm\n",
         ":3: [a] parent: invalid value \"overrosa:towm\", expected overrosa:town, overrosa:town2, overrosa:metro, overrosa:limo, overrosa:turbo, overrosa:turbo_s, "
         "overrosa:beamer, overrosa:van, overrosa:minivan, overrosa:truck, overrosa:trailer or overrosa:custom"},
        {"[a]\ntype=vehicle\nparent=overrosa:town\nstate=1\n", ":1: [a] state: requires parent=overrosa:custom"},
        {"[a]\ntype=vehicle\nparent=overrosa:custom\np1=0, 0, 0, 1\n", ":4: [a] p1: out of order, expected p0"},
        {"[a]\ntype=vehicle\nparent=overrosa:custom\np0=0, 0\n",
         ":4: [a] p0: invalid value \"0, 0\", expected x, y, z from -16 to 16 and a mass from 0.1 to 1000"},
        {"[a]\ntype=body\nmodel=a\nhands=left\n", ":4: [a] hands: invalid value \"left\", expected follow, fit or none"},
        {"[a]\ntype=body\nmodel=a\nscale=9\n", ":4: [a] scale: invalid value \"9\", expected a number from 0.5 to 2"},
        {"[a]\ntype=body\nmodel=a\nmodel=b\n", ":4: [a] duplicate key \"model\""},
        {"[a]\ntype=body\nmodl=a\n", ":3: [a] unknown key \"modl\", did you mean \"model\"?"},
        {"[a]\ntype=body\nmodel=a\ngroup.hair=long\n",
         ":4: [a] group.hair: invalid value \"long\", expected variants as name:part+part or none, with parts from 0 to 31"},
        {"[a]\ntype=body\nmodel=a\nhit15=0.1\n", ":4: [a] invalid key \"hit15\", expected hit0 to hit14"},
        /* The bytes of a file cannot control a terminal. */
        {"[a]\ntype=effect\nsound=x\n[\033[2J\ntype=effect\n", ":4: invalid section header \"[?[2J\", expected [name]"},
        {"[a]\ntype=effect\nsound=x\nv\033[2J=1\n", ":4: [a] unknown key \"v?[2J\""},
    };
    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        char why[256] = "";

        records_check(cases[i].file, strlen(cases[i].file), why, sizeof why);
        if (strcmp(why, cases[i].text) != 0)
            printf("  got  %s\n  want %s\n", why, cases[i].text);
        check("the text of an issue", strcmp(why, cases[i].text) == 0);
    }
}

/* The name of the file joins a text with a line and a text with no line. */
static void test_file(void)
{
    char line[64], text[96];

    message_line(line, sizeof line, 4, "a", "unknown key \"x\"");
    message_file(text, sizeof text, "m.bad", "content/a.ini", line);
    check("the file, the line and the section", strcmp(text, "m.bad: content/a.ini:4: [a] unknown key \"x\"") == 0);
    message_file(text, sizeof text, "m.bad", "content/a.ini", "file too large");
    check("a text with no line", strcmp(text, "m.bad: content/a.ini: file too large") == 0);
    message_file(text, sizeof text, "", "", "too many item types, none were loaded");
    check("a text with no file", strcmp(text, "too many item types, none were loaded") == 0);
}

/* The closest name: a small mistake finds it, another word does not. */
static void test_match(void)
{
    static const struct {
        const char *name, *candidates[3], *best;
    } cases[] = {
        {"volum", {"volume", "velocity"}, "volume"},   {"vloume", {"velocity", "volume"}, "volume"}, {"VOLUME", {"volume"}, "volume"},
        {"toy_reloa", {"toy_shot", "toy_reload"}, "toy_reload"}, {"at", {"it"}, ""}, {"pop", {"shot", "pip"}, "pip"},
        {"nope", {"shot", "flash"}, ""}, {"", {"a"}, ""},
    };
    char longest[400];
    MessageMatch match;
    size_t i, k;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        message_match_start(&match, cases[i].name);
        for (k = 0; k < 3 && cases[i].candidates[k] != NULL; k++)
            message_match_add(&match, cases[i].candidates[k]);
        check(cases[i].name, strcmp(match.best, cases[i].best) == 0);
    }
    memset(longest, 'a', sizeof longest - 1);
    longest[sizeof longest - 1] = 0;
    message_match_start(&match, longest);
    message_match_add(&match, longest);
    check("a name past the room has no match", match.best[0] == 0);
}

/* The steps of a light that blinks. */
static void test_light_pattern(void)
{
    ModLight light = {.pattern_step = 6};

    check("no pattern is always on", mod_light_pattern(&light, 12.3) == 1.0f && mod_light_flashes(&light) == 0.0f);
    light.pattern_count = 4;
    light.pattern[0] = 1.0f;
    light.pattern[2] = 0.5f;
    check("each step has its time", mod_light_pattern(&light, 0.05) == 1.0f && mod_light_pattern(&light, 0.15) == 0.0f && mod_light_pattern(&light, 0.25) == 0.5f);
    check("and then it starts again", mod_light_pattern(&light, 0.45) == 1.0f);
    check("two flashes in 0.4 seconds are 5 in a second", mod_light_flashes(&light) == 5.0f);
    light.pattern[1] = light.pattern[2] = light.pattern[3] = 0.95f;
    check("a small change is no flash", mod_light_flashes(&light) == 0.0f);
}

int main(void)
{
    test_light_pattern();
    test_types();
    test_bad_types();
    test_check();
    test_vehicle_records();
    test_catalogs();
    test_full();
    test_custom_mutations();
    test_texts();
    test_file();
    test_match();
    if (failures == 0)
        puts("content tests passed");
    return failures == 0 ? 0 : 1;
}
