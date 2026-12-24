/* The files of content/ (src/common/content_file.c), the vehicle records and the vehicle catalog. A section has a type, the
 * filter gives each reader its own sections, and a server and a client read the same records. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "content_file.h"
#include "mod_message.h"
#include "item_catalog.h"
#include "vehicle_catalog.h"

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

static int lines_of(const char *text)
{
    int n = 0;

    for (; *text; text++)
        n += *text == '\n';
    return n;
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
    "base=turbo\n"
    "mass=700\n"
    "scale=1,1,1.25\n"
    "price=30000\n"
    "shop=1\n";

static void test_filter(void)
{
    char items[512], cars[512];
    int item_sections = -1, car_sections = -1, n_items, n_cars;
    ContentIssue issue;

    n_items = content_filter(mixed, strlen(mixed), CONTENT_TYPE_ITEM, items, sizeof items, &item_sections, &issue);
    n_cars = content_filter(mixed, strlen(mixed), CONTENT_TYPE_VEHICLE, cars, sizeof cars, &car_sections, &issue);
    check("the filter takes one section of each type", item_sections == 1 && car_sections == 1);
    check("the item text has the item and not the car", strstr(items, "[ak]") && !strstr(items, "[racer]") && !strstr(items, "base="));
    check("the car text has the car and not the item", strstr(cars, "[racer]") && !strstr(cars, "[ak]") && !strstr(cars, "mass=3"));
    check("the type line goes away", !strstr(items, "type=") && !strstr(cars, "type=") && !strstr(cars, "VEHICLE"));
    check("the lines keep their number", lines_of(items) == lines_of(mixed) && lines_of(cars) == lines_of(mixed));
    check("the length is the length of the text", n_items == (int)strlen(items) && n_cars == (int)strlen(cars));
    check("no issue for a good file", issue.text[0] == 0);
    check("a small buffer is refused", content_filter(mixed, strlen(mixed), CONTENT_TYPE_ITEM, items, 10, NULL, NULL) == -1);
}

static void test_bad_types(void)
{
    char out[256];
    int sections = -1;
    ContentIssue issue;
    const char *none = "[a]\nmass=1\nsize=1,1,1\n";
    const char *unknown = "[a]\ntype=plane\nmass=1\n";
    const char *twice = "[a]\ntype=item\ntype=item\nmass=1\n";

    content_filter(none, strlen(none), CONTENT_TYPE_ITEM, out, sizeof out, &sections, &issue);
    check("a section with no type goes to no text", sections == 0 && issue.line == 1 && strstr(issue.text, "missing") != NULL);
    content_filter(unknown, strlen(unknown), CONTENT_TYPE_ITEM, out, sizeof out, &sections, &issue);
    check("a type that is not known is an issue", sections == 0 && issue.line == 2 && strstr(issue.text, "type: invalid value \"plane\", expected item, vehicle, body or effect") != NULL);
    content_filter(twice, strlen(twice), CONTENT_TYPE_ITEM, out, sizeof out, &sections, &issue);
    check("two type lines are an issue", sections == 0 && issue.line == 3 && strstr(issue.text, "duplicate") != NULL);
    content_filter(twice, strlen(twice), CONTENT_TYPE_VEHICLE, out, sizeof out, &sections, NULL);
    check("a bad section goes to the other text too", sections == 0 && strchr(out, '[') == NULL);
}

static void test_check(void)
{
    char why[160];
    const char *only_car = "[a]\ntype=vehicle\nbase=town\n";
    const char *bad_car = "[a]\ntype=vehicle\nbase=plane\n";
    const char *bad_item = "[a]\ntype=item\nmass=0\nsize=1,1,1\n";

    check("a mixed file passes the check", content_check(mixed, strlen(mixed), why, sizeof why) == NULL);
    check("a file with only a car passes the check", content_check(only_car, strlen(only_car), why, sizeof why) == NULL);
    check("a bad car fails the check", content_check(bad_car, strlen(bad_car), why, sizeof why) != NULL && why[0] == ':');
    check("a bad item fails the check", content_check(bad_item, strlen(bad_item), why, sizeof why) != NULL);
    check("a file with no section fails the check", content_check("; nothing\n", 10, why, sizeof why) != NULL);
    check("a section with no type fails the check", content_check("[a]\nmass=1\n", 11, why, sizeof why) != NULL);
}

static void test_vehicle_records(void)
{
    VehicleRecord records[8];
    VehicleIssue issues[8];
    VehicleParse parse;
    const char *good = "[a]\nbase=Turbo\ntitle=Fast One\nmass=700\npower=1.5\nscale=1,1.25,1.5\nprice=30000\nshop=1\n[b]\nbase=town\n";
    int added;

    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = 8;
    parse.issues = issues;
    parse.max_issues = 8;
    added = vehicle_records_parse(&parse, good, strlen(good));
    check("two good cars", added == 2 && parse.issue_count == 0);
    check("the fields", records[0].base == 4 && records[0].mass == 700.0f && records[0].power == 1.5f &&
                            records[0].scale[2] == 1.5f && records[0].price == 30000 && records[0].shop == 1 &&
                            strcmp(records[0].title, "Fast One") == 0);
    check("the defaults", records[1].base == 0 && records[1].mass == 0.0f && records[1].scale[0] == 1.0f &&
                              records[1].price == 0 && strcmp(records[1].title, "b") == 0);

    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = 8;
    parse.issues = issues;
    parse.max_issues = 8;
    parse.client = 1;
    vehicle_records_parse(&parse, good, strlen(good));
    check("a client has no price and no shop", records[0].price == 0 && records[0].shop == 0 && records[0].mass == 700.0f);

#define BAD(name, text)                                                                                       \
    do {                                                                                                      \
        memset(&parse, 0, sizeof parse);                                                                      \
        parse.records = records;                                                                              \
        parse.max = 8;                                                                                        \
        parse.issues = issues;                                                                                \
        parse.max_issues = 8;                                                                                 \
        check(name, vehicle_records_parse(&parse, text, strlen(text)) == 0 && parse.issue_count == 1);        \
    } while (0)
    BAD("no base", "[a]\nmass=700\n");
    BAD("a base that is not known", "[a]\nbase=plane\n");
    BAD("a mass under the limit", "[a]\nbase=town\nmass=10\n");
    BAD("a mass over the limit", "[a]\nbase=town\nmass=50000\n");
    BAD("a scale over the limit", "[a]\nbase=town\nscale=1,1,3\n");
    BAD("a scale under the limit", "[a]\nbase=town\nscale=0.1,1,1\n");
    BAD("a scale with two numbers", "[a]\nbase=town\nscale=1,1\n");
    BAD("a power of zero", "[a]\nbase=town\npower=0\n");
    BAD("a key that is not known", "[a]\nbase=town\nwheels=5\n");
    BAD("a key twice", "[a]\nbase=town\nbase=limo\n");
    BAD("a price of zero", "[a]\nbase=town\nprice=0\n");
    BAD("a title with a control character", "[a]\nbase=town\ntitle=a\tb\n");
#undef BAD
    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = 8;
    parse.issues = issues;
    parse.max_issues = 8;
    check("a name twice", vehicle_records_parse(&parse, "[a]\nbase=town\n[A]\nbase=limo\n", 28) == 1 && parse.issue_count == 1);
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

static void source(ItemSource *s, const char *mod, const char *file, int content)
{
    memset(s, 0, sizeof *s);
    snprintf(s->mod, sizeof s->mod, "%s", mod);
    snprintf(s->file, sizeof s->file, "%s", file);
    s->content = content;
}

static VehicleCatalog cars, client_cars;
static ItemCatalog things;

static void test_catalogs(void)
{
    static const FakeFile two[] = {
        {"a/content/all.ini", mixed},
        {"a/items/old.ini", "[knife]\nmass=0.5\nsize=1,1,1\n"},
        {"b/content/cars.ini", "[racer]\ntype=vehicle\nbase=beamer\nprice=1000\n[bad]\ntype=vehicle\nbase=none\n"},
    };
    ItemSource src[3];

    files = two;
    file_total = 3;
    source(&src[0], "a", "a/content/all.ini", 1);
    source(&src[1], "a", "a/items/old.ini", 0);
    source(&src[2], "b", "b/content/cars.ini", 1);
    check("the vehicle catalog takes the cars of content/", vehicle_catalog_build(&cars, src, 3, fake_read, NULL, 0) == 2);
    check("the numbers come after the base types", vehicle_catalog_find(&cars, "a", "racer") == CONTENT_OBJECT_TYPES_BASE &&
                                                       vehicle_catalog_find(&cars, "b", "racer") == CONTENT_OBJECT_TYPES_BASE + 1);
    check("a bad car has no place and an issue", vehicle_catalog_find(&cars, "b", "bad") == -1 && cars.issue_count == 1);
    check("the find has no case", vehicle_catalog_find(&cars, "A", "RACER") == CONTENT_OBJECT_TYPES_BASE);
    vehicle_catalog_build(&client_cars, src, 3, fake_read, NULL, 1);
    check("a client gets no price", client_cars.entries[0].record.price == 0 && cars.entries[0].record.price == 30000 &&
                                        client_cars.entries[0].record.mass == cars.entries[0].record.mass);
    check("the item catalog takes the items of content/ and of items/",
          item_catalog_build(&things, src, 3, fake_read, NULL, 0) == 2 && item_catalog_find(&things, "a", "ak") >= 0 &&
              item_catalog_find(&things, "a", "knife") >= 0 && item_catalog_find(&things, "a", "racer") == -1);
    check("the item catalog has no issue for the cars", things.issue_count == 0);
}

static void test_full(void)
{
    char *text = (char *)malloc(64 * 1024);
    FakeFile one[1];
    ItemSource src[1];
    size_t used = 0;
    int i;

    for (i = 0; i < CONTENT_NEW_VEHICLE_TYPES; i++)
        used += (size_t)sprintf(text + used, "[c%d]\ntype=vehicle\nbase=town\n", i);
    one[0].file = "g/content/many.ini";
    one[0].text = text;
    files = one;
    file_total = 1;
    source(&src[0], "g", "g/content/many.ini", 1);
    check("a catalog that is exactly full is kept", vehicle_catalog_build(&cars, src, 1, fake_read, NULL, 0) == CONTENT_NEW_VEHICLE_TYPES &&
                                                        cars.full == 0);
    check("the last number is below the wire limit", vehicle_catalog_find(&cars, "g", "c63") == CONTENT_OBJECT_TYPES_BASE + 63 &&
                                                         CONTENT_OBJECT_TYPES_BASE + 63 < 256);
    used += (size_t)sprintf(text + used, "[extra]\ntype=vehicle\nbase=town\n");
    check("one more refuses all", vehicle_catalog_build(&cars, src, 1, fake_read, NULL, 0) == 0 && cars.full == 1);
    free(text);
}

/* A body of the base custom read after many changes of one good text: the reader must answer for each change and must not read out of
 * the text. A good text stays good. */
static void test_custom_mutations(void)
{
    static const char good[] =
        "[wedge]\n\nbase=custom\nmass=20\nframe=4\np0=0,0,0,1\np1=1,0,0,1\np2=0,1,0,1\np3=0,0,1,1\n"
        "b0=0,1\nb1=0,2\nb2=0,3\nb3=1,2\nb4=1,3\nb5=2,3\nt0=0,1,2,1,0\nt1=0,1,3,1,0\nw0=0,1,0.5,0.3,10,0\ns0=0,0,0\n";
    char text[sizeof good], why[160];
    unsigned seed = 12345u;
    int i, accepted = 0;

    why[0] = 0;
    check("the wedge is good", vehicle_records_check(good, sizeof good - 1, why, sizeof why) == NULL);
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
        accepted += vehicle_records_check(text, length, why, sizeof why) == NULL;
    }
    check("some changes stay good and some do not", accepted > 0 && accepted < 20000);
}

/* The exact texts, one for each kind of problem and each reader. All of them have the form of mod_message.h. */
static void test_texts(void)
{
    static const struct {
        const char *file, *text;
    } cases[] = {
        {"[a]\ntype=efect\nsound=x\n", ":2: [a] type: invalid value \"efect\", expected item, vehicle, body or effect"},
        {"[a]\nsound=x\n", ":1: [a] missing key \"type\""},
        {"[a]\ntype=item\ntype=item\n", ":3: [a] duplicate key \"type\""},
        {"[a]\ntype=effect\nsound=x\nvolum=2\n", ":4: [a] unknown key \"volum\", did you mean \"volume\"?"},
        {"[a]\ntype=effect\nsound=x\nzebra=2\n", ":4: [a] unknown key \"zebra\""},
        {"[a]\ntype=effect\nsound=x\nvolume=9\n", ":4: [a] volume: invalid value \"9\", expected a number from 0 to 4"},
        {"[a]\ntype=effect\nsound=x\ncount=1.5\n", ":4: [a] count: invalid value \"1.5\", expected a whole number from 1 to 32"},
        {"[a]\ntype=effect\ntexture=x\nglow=2\n", ":4: [a] glow: invalid value \"2\", expected 0 or 1"},
        {"[a]\ntype=effect\ntexture=x\ncolor=1, 2, 3\n", ":4: [a] color: invalid value \"1, 2, 3\", expected three numbers x, y, z from -1 to 1"},
        {"[a]\ntype=effect\nsound=my pop\n", ":3: [a] sound: invalid value \"my pop\", expected a file name with no space, folder or extension"},
        {"[a]\ntype=effect\nsound=x\non_end=a b\n", ":4: [a] on_end: invalid value \"a b\", expected none, an effect name or mod:name"},
        {"[a]\ntype=effect\nmodel=cap\nsize=1\n", ":1: [a] size: cannot be used with model"},
        {"[a]\ntype=effect\nsound=x\non_land=b\n", ":1: [a] on_land: requires model"},
        {"[a]\ntype=effect\nsound\n", ":3: [a] invalid line \"sound\", expected key=value"},
        {"[a]\ntype=effect\nsound=x\n[b/c]\ntype=effect\nsound=x\n", ":4: invalid section name \"b/c\", expected letters, digits, _, - and ."},
        {"[a]\ntype=item\nmass=1\n", ":1: [a] missing key \"size\""},
        {"[a]\ntype=item\nmass=heavy\n", ":3: [a] mass: invalid value \"heavy\", expected a number from 0.001 to 1000"},
        {"[a]\ntype=item\nsize=1,2\n", ":3: [a] size: invalid value \"1,2\", expected three numbers x, y, z from 0.001 to 32"},
        {"[a]\ntype=item\nmas=1\n", ":3: [a] unknown key \"mas\", did you mean \"mass\"?"},
        {"[a]\ntype=item\non_fire=a b\n", ":3: [a] on_fire: invalid value \"a b\", expected none, an effect name or mod:name"},
        {"[a]\ntype=item\non_fire=x\non_fire=y\n", ":4: [a] duplicate key \"on_fire\""},
        {"[a]\ntype=item\npoint.grip=1, 2\n", ":3: [a] point.grip: invalid value \"1, 2\", expected three numbers x, y, z from -32 to 32"},
        {"[a]\ntype=item\npoint.a-b=1, 2, 3\n", ":3: [a] invalid key \"point.a-b\", expected point.<name> with letters, digits and _ (max 23)"},
        {"[a]\ntype=vehicle\nbase=towm\n",
         ":3: [a] base: invalid value \"towm\", expected town, town2, metro, limo, turbo, turbo_s, beamer, van, minivan, truck, trailer or custom"},
        {"[a]\ntype=vehicle\nbase=town\nstate=1\n", ":1: [a] state: requires base=custom"},
        {"[a]\ntype=vehicle\nbase=custom\np1=0, 0, 0, 1\n", ":4: [a] p1: out of order, expected p0"},
        {"[a]\ntype=vehicle\nbase=custom\np0=0, 0\n",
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

        content_check(cases[i].file, strlen(cases[i].file), why, sizeof why);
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

int main(void)
{
    test_filter();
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
