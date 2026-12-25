/* The records file of a server (src/common/mod_build.c) and its reader (mod_table_read in mod_records.c). It checks the numbers, that the text of the
 * clients has the same records with no key of the server, and that a wrong or newer text gives a stand-in and never stops the rest. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "body_catalog.h"
#include "content_limits.h"
#include "item_catalog.h"
#include "records_help.h"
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
    check("a client gets no key of the server", strstr(build->client.bytes, "price=") == NULL && strstr(build->client.bytes, "shop=") == NULL &&
                                                    strstr(build->client.bytes, "traffic=") == NULL);
    check("a value with the name of such a key stays", strstr(build->client.bytes, "title=price\n") != NULL);
    item_catalog_build(&items, build->server.bytes, build->server.length);
    item_catalog_build(&client_items, build->client.bytes, build->client.length);
    check("both sides have the same numbers", items.count == 2 && client_items.count == 2 && item_catalog_find(&items, "b", "knife") == 28 &&
                                                  item_catalog_find(&client_items, "b", "knife") == 28 && items.issue_count == 0 && client_items.issue_count == 0);
    check("only the server has the price", items.entries[0].record.sale.price == 500 && client_items.entries[0].record.sale.price == 0);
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
    texts[0] = "[i]\ntype=body\nmodel=a\napplies_to=item\n[h]\ntype=body\nmodel=b\ndefault=yes\n[h2]\ntype=body\nmodel=c\ndefault=yes\n";
    build = records_build(two, 1, read_text, NULL);
    body_catalog_build(&bodies, build->client.bytes, build->client.length);
    check("each kind of body starts at 1", body_catalog_number(&bodies, BODY_FOR_ITEM, "a:i") == 1 && body_catalog_number(&bodies, BODY_FOR_HUMAN, "a:h") == 1 &&
                                               body_catalog_number(&bodies, BODY_FOR_HUMAN, "a:h2") == 2);
    check("a second default body is a warning", build->warnings.count == 1 && has(&build->warnings, "already has default=yes") &&
                                                    body_catalog_default(&bodies, BODY_FOR_HUMAN) == 1);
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

int main(void)
{
    test_two_texts();
    test_wrong_parts();
    test_rooms();
    test_lists();
    test_reader();
    test_bad_numbers();
    test_mutations();
    printf("mod build: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
