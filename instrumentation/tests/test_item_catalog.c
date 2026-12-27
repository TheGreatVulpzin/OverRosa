/* The catalog of the new item types (src/common/item_catalog.c): the numbers, the order, and that a server and a client that read
 * the same files get the same shared record for each number. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "item_catalog.h"
#include "records_help.h"

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

typedef struct FakeFile {
    const char *file;
    const char *text;
} FakeFile;

static const FakeFile *files;
static int file_total;
static char *generated;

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

static const FakeFile two_mods[] = {
    {"a/content/guns.ini", "[ak]\ntype=item\nmass=3\nsize=1,1,1\nprice=500\ngun.bullet=overrosa:ak47_bullet\ngun.fire_delay=8\nammo=30\n"
                           "[pistol]\ntype=item\nmass=1\nsize=1,1,1\nprice=300\n"},
    {"a/content/more.ini", "[ak]\ntype=item\nmass=3\nsize=1,1,1\n[knife]\ntype=item\nmass=0.5\nsize=1,1,1\n"},
    {"b/content/guns.ini", "[ak]\ntype=item\nmass=4\nsize=1,1,1\nprice=900\n"},
    {"b/content/bad.ini", "[broken]\ntype=item\nmass=0\nsize=1,1,1\n"},
};

/* Build a catalog from the records file of the sources. "client" takes the text of the clients. */
static int build_items(ItemCatalog *catalog, const ModSource *sources, int count, int client)
{
    const ModBuild *build = records_build(sources, count, fake_read, NULL);
    const ModBuildText *text = client ? &build->client : &build->server;

    return item_catalog_build(catalog, text->bytes, text->length);
}

static ItemCatalog server, client;

static void test_numbers(void)
{
    ModSource src[5];
    int count;

    files = two_mods;
    file_total = 4;
    source(&src[0], "a", "a/content/guns.ini");
    source(&src[1], "a", "a/content/more.ini");
    source(&src[2], "b", "b/content/guns.ini");
    source(&src[3], "b", "b/content/bad.ini");
    source(&src[4], "b", "b/content/missing.ini");
    count = build_items(&server, src, 5, 0);
    check("the good records get a place", count == 4);
    check("the numbers come after the base types", item_catalog_find(&server, "a", "ak") == CONTENT_ITEM_TYPES_BASE &&
                                                       item_catalog_find(&server, "a", "pistol") == CONTENT_ITEM_TYPES_BASE + 1);
    check("the order of the files gives the order", item_catalog_find(&server, "a", "knife") == CONTENT_ITEM_TYPES_BASE + 2 &&
                                                        item_catalog_find(&server, "b", "ak") == CONTENT_ITEM_TYPES_BASE + 3);
    check("the same name in two mods is two types", item_catalog_find(&server, "a", "ak") != item_catalog_find(&server, "b", "ak"));
    check("a name twice in a mod keeps the first", server.entries[0].record.mass == 3.0f && server.entries[0].record.sale.price == 500);
    check("the find has no case", item_catalog_find(&server, "A", "AK") == CONTENT_ITEM_TYPES_BASE);
    check("a bad section has no place", item_catalog_find(&server, "b", "broken") == -1);
    check("an unknown name is not found", item_catalog_find(&server, "a", "none") == -1 && item_catalog_find(&server, "c", "ak") == -1);
    check("the issues are kept: the bad section, the name twice, the missing file", records_last->issues.count == 3 && server.issue_count == 0);
}

static void test_client_equals_server(void)
{
    ModSource src[4];
    int i, same = 1;

    files = two_mods;
    file_total = 4;
    source(&src[0], "a", "a/content/guns.ini");
    source(&src[1], "a", "a/content/more.ini");
    source(&src[2], "b", "b/content/guns.ini");
    source(&src[3], "b", "b/content/bad.ini");
    build_items(&server, src, 4, 0);
    build_items(&client, src, 4, 1);
    check("a client has the same count", client.count == server.count && client.count == 4);
    for (i = 0; i < server.count; i++) {
        const ItemRecord *s = &server.entries[i].record, *c = &client.entries[i].record;

        if (strcmp(server.entries[i].mod, client.entries[i].mod) != 0 || strcmp(s->name, c->name) != 0 || s->mass != c->mass ||
            s->gun.fire_delay != c->gun.fire_delay || s->ammo != c->ammo || strcmp(s->gun.bullet, c->gun.bullet) != 0 || s->size[0] != c->size[0])
            same = 0;
    }
    check("a client reads the same shared record as the server", same);
    check("a client has no price, the server has it", client.entries[0].record.sale.price == 0 && server.entries[0].record.sale.price == 500);
}

static void test_full(void)
{
    ModSource src[1];
    size_t used = 0, size = (size_t)(CONTENT_NEW_ITEM_TYPES + 5) * 64 + 16;
    FakeFile one;
    int i;

    generated = (char *)malloc(size);
    for (i = 0; i < CONTENT_NEW_ITEM_TYPES; i++)
        used += (size_t)snprintf(generated + used, size - used, "[t%d]\ntype=item\nmass=1\nsize=1,1,1\n", i);
    one.file = "g/content/all.ini";
    one.text = generated;
    files = &one;
    file_total = 1;
    source(&src[0], "g", "g/content/all.ini");
    check("a catalog that is exactly full is kept", build_items(&server, src, 1, 0) == CONTENT_NEW_ITEM_TYPES &&
                                                        records_last->issues.count == 0);
    check("the last number is below the wire limit", item_catalog_find(&server, "g", "t0") == CONTENT_ITEM_TYPES_BASE &&
                                                         CONTENT_ITEM_TYPES_BASE + CONTENT_NEW_ITEM_TYPES == CONTENT_ITEM_TYPE_STORAGE);
    used += (size_t)snprintf(generated + used, size - used, "[extra]\ntype=item\nmass=1\nsize=1,1,1\n");
    check("one more has no number", build_items(&server, src, 1, 0) == CONTENT_NEW_ITEM_TYPES && records_last->issues.count == 1 &&
                                        strstr(records_last->issues.items[0], "[extra] too many records with type=item") != NULL);
    check("the others keep their numbers", item_catalog_find(&server, "g", "t0") == CONTENT_ITEM_TYPES_BASE &&
                                               item_catalog_find(&server, "g", "extra") == -1);
    free(generated);
}

static void test_empty(void)
{
    check("no source gives an empty catalog", build_items(&server, NULL, 0, 0) == 0 && server.count == 0);
}

int main(void)
{
    test_numbers();
    test_client_equals_server();
    test_full();
    test_empty();
    if (failures == 0)
        puts("item catalog tests passed");
    return failures == 0 ? 0 : 1;
}
