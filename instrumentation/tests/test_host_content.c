/* Test of the type numbers that a host gives to the records of its mods (src/host/host_content.c). It needs no game file:
 * the files are in memory and the catalog is made by hand. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "content_limits.h"
#include "host_content.h"
#include "host_records.h"
#include "item_catalog.h"
#include "vehicle_catalog.h"

static int checks;
static int failures;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

typedef struct Memory {
    const char *path;
    const char *text;
} Memory;

static const Memory disk[] = {
    {"mods/diner/mod.ini", "id=diner\nname=Diner\nversion=1\nformat=2\nrequired=true\n"},
    {"mods/arcade/mod.ini", "id=arcade\nname=Arcade\nversion=1\nformat=2\nrequired=true\n"},
    {"mods/diner/content/food.ini", "[burger]\ntype=item\nmass=0.3\nsize=0.1,0.05,0.1\nprice=8\n"
                                     "[fries]\ntype=item\nmass=0.2\nsize=0.1,0.05,0.1\nprice=4\n"},
    {"mods/diner/content/truck.ini", "[van]\ntype=vehicle\nparent=overrosa:van\n[counter]\ntype=vehicle\nparent=overrosa:custom\n"
                                      "p0=0,0,0,1\np1=1,0,0,1\np2=0,1,0,1\np3=0,0,1,1\n"
                                      "b0=0,1\nb1=0,2\nb2=0,3\nb3=1,2\nb4=1,3\nb5=2,3\n"
                                      "t0=0,1,2,1,0\nstate=0\nmass=20\n"},
    {"mods/diner/content/menu.ini", "[soda]\ntype=item\nmass=0.3\nsize=0.1,0.1,0.1\nprice=2\n[stool]\ntype=prop\nmass=3\nsize=0.4,0.6,0.4\n[bar]\ntype=prop\nstatic=true\nsize=4,1,1\n"
                                    "[full]\ntype=status\nduration=1min\n[thirst]\ntype=status\n[kiosk]\ntype=shop\nlocation=bar\nbuy_list=soda\n"},
    {"mods/arcade/content/toy.ini", "[ball]\ntype=item\nmass=0.1\nsize=0.1,0.1,0.1\nprice=1\n[bad]\ntype=item\nmass=0\n"},
};

static unsigned char *read_memory(void *context, const char *path, size_t max, size_t *size)
{
    size_t i;

    (void)context;
    for (i = 0; i < sizeof disk / sizeof disk[0]; i++) {
        if (strcmp(disk[i].path, path) == 0) {
            size_t length = strlen(disk[i].text);
            unsigned char *copy;

            if (length > max)
                return NULL;
            copy = malloc(length + 1);
            memcpy(copy, disk[i].text, length + 1);
            *size = length;
            return copy;
        }
    }
    return NULL;
}

static void list_nothing(void *context, const char *folder, void (*visit)(void *, const char *, int), void *user)
{
    (void)context;
    (void)folder;
    (void)visit;
    (void)user;
}

static void make_mod(HostMod *mod, const char *id, const char *const *paths, int count)
{
    int i;

    memset(mod, 0, sizeof *mod);
    snprintf(mod->id, sizeof mod->id, "%s", id);
    snprintf(mod->folder, sizeof mod->folder, "%s", id);
    mod->source_count = count;
    mod->sources = calloc((size_t)count, sizeof *mod->sources);
    for (i = 0; i < count; i++)
        snprintf(mod->sources[i], sizeof mod->sources[i], "%s", paths[i]);
}

int main(void)
{
    static const char *const diner_files[] = {"content/food.ini", "content/menu.ini", "content/truck.ini"};
    static const char *const arcade_files[] = {"content/toy.ini"};
    static const HostChoices nothing = {NULL, 0, NULL, 0};
    HostFs fs = {NULL, list_nothing, read_memory};
    HostCatalog catalog;
    HostContent *content, *again;

    memset(&catalog, 0, sizeof catalog);
    make_mod(&catalog.mods[0], "diner", diner_files, 3);
    make_mod(&catalog.mods[1], "arcade", arcade_files, 1);
    catalog.mod_count = 2;
    strcpy(catalog.root, "mods");
    host_records_build(&catalog, &fs, &nothing);
    check("the catalog has the records and their hash", catalog.records != NULL && strlen(catalog.records_sha256) == 64);
    check("the text of the clients has the price", strstr(catalog.records->client.bytes, "price") != NULL &&
                                                      strstr(catalog.records->server.bytes, "price=8") != NULL);

    content = host_content_build(&catalog);
    check("the build gives a result", content != NULL);
    /* Order: the mods of the catalog, and in a mod its files of content/ (food, menu, truck). */
    check("burger is the first item", host_content_item(content, "diner:burger") == CONTENT_ITEM_TYPES_BASE);
    check("fries is the second item", host_content_item(content, "diner:fries") == CONTENT_ITEM_TYPES_BASE + 1);
    check("the item of the next file follows", host_content_item(content, "diner:soda") == CONTENT_ITEM_TYPES_BASE + 2);
    check("the item of the next mod follows", host_content_item(content, "arcade:ball") == CONTENT_ITEM_TYPES_BASE + 3);
    check("the key has no case", host_content_item(content, "Diner:BURGER") == CONTENT_ITEM_TYPES_BASE);
    check("a bad record takes no number", host_content_item(content, "arcade:bad") == -1);
    check("four items have a number", host_content_item_count(content) == 4);
    check("a vehicle is not an item", host_content_item(content, "diner:van") == -1);
    check("van is the first vehicle", host_content_vehicle(content, "diner:van") == CONTENT_OBJECT_TYPES_BASE);
    check("a custom body has the next number", host_content_vehicle(content, "diner:counter") == CONTENT_OBJECT_TYPES_BASE + 1);
    check("two vehicles", host_content_vehicle_count(content) == 2);
    check("the props have their own numbers", host_content_prop(content, "diner:stool") == CONTENT_PROP_TYPES_BASE &&
                                                 host_content_prop(content, "diner:bar") == CONTENT_PROP_TYPES_BASE + 1 && host_content_prop_count(content) == 2);
    check("a prop is not a vehicle", host_content_vehicle(content, "diner:stool") == -1 && host_content_prop(content, "diner:van") == -1);
    check("the numbers of the statuses start at 1", host_content_status(content, "diner:full") == 1 && host_content_status(content, "diner:thirst") == 2 &&
                                                         host_content_status(content, "diner:bar") == -1 && host_content_status_count(content) == 2);
    check("the numbers of the shops start at 1", host_content_shop(content, "diner:kiosk") == 1 && host_content_shop(content, "diner:bar") == -1 &&
                                                      host_content_shop_count(content) == 1);
    check("an item is not a vehicle", host_content_vehicle(content, "diner:burger") == -1);
    check("a key with no colon gives -1", host_content_item(content, "burger") == -1);
    check("an empty name gives -1", host_content_item(content, "diner:") == -1);
    check("a null key gives -1", host_content_item(content, NULL) == -1 && host_content_vehicle(content, NULL) == -1);
    check("a null module gives -1", host_content_item(NULL, "diner:burger") == -1);
    check("the bad record is an issue of the catalog", catalog.issue_count == 1);
    for (int i = 0; catalog.issue_count != 1 && i < catalog.issue_count; i++)
        printf("  %s\n", catalog.issues[i]);

    again = host_content_build(&catalog);
    check("the same files give the same numbers", host_content_item(again, "diner:soda") == host_content_item(content, "diner:soda") &&
                                                      host_content_vehicle(again, "diner:counter") ==
                                                          host_content_vehicle(content, "diner:counter"));
    check("no catalog is refused", host_content_build(NULL) == NULL);

    host_content_free(again);
    host_content_free(content);
    host_catalog_free(&catalog);
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
