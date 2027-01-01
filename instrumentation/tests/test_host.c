/* Tests of the host catalog and the offer writer, on a fake disk. The offers that the writer makes
 * go through offer_parse, the reader of the client, so the two sides stay in step. It needs no game
 * file and no window. Exit code 0 means that every check passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fake_host_fs.h"
#include "../../src/host/host_catalog.h"
#include "../../src/host/host_offer.h"
#include "../../src/host/host_refs.h"
#include "../../src/common/mod_records.h"
#include "../../src/common/sha256.h"

static int has_issue(const HostCatalog *catalog, const char *part)
{
    int i;

    for (i = 0; i < catalog->issue_count; i++)
        if (strstr(catalog->issues[i], part) != NULL)
            return 1;
    return 0;
}

static void ini(const char *folder, const char *extra)
{
    char path[192], text[512];

    snprintf(path, sizeof path, "mods/%s/mod.ini", folder);
    snprintf(text, sizeof text, "id=%s\nname=Mod %s\nversion=1.0.0\nformat=2\n%s", folder, folder, extra);
    disk_text(path, text);
}

/* ---- the tests ---- */

static void build_disk(void)
{
    disk_clear();
    /* a good cosmetic mod */
    ini("good", "");
    disk_file("mods/good/texture/desert01.png", png_header, 8, 100);
    disk_file("mods/good/sound/shot.wav", wav_header, 12, 200);
    disk_file("mods/good/model/item_ak47.csm", "CSMo", 4, 300);
    disk_text("mods/good/readme.txt", "hello");
    disk_text("mods/good/CREDITS.txt", "the people");
    disk_text("mods/good/files.txt", "not read");
    disk_text("mods/good/urls.txt",
              "texture/desert01.png https://github.com/a/tex.png\r\n"
              "texture/desert01.png https://cdn.example.org/tex.png\n"
              "sound/shot.wav http://plain.example.org/shot.wav\n"
              "sound/shot.wav https://127.0.0.1/shot.wav\n"
              "model/other.csm https://github.com/a/other.csm\n"
              "no_address_here\n"
              "\n"
              "model/item_ak47.csm https://github.com/a/1\n"
              "model/item_ak47.csm https://github.com/a/2\n"
              "model/item_ak47.csm https://github.com/a/3\n"
              "model/item_ak47.csm https://github.com/a/4\n"
              "model/item_ak47.csm https://github.com/a/5\n");
    /* a good world mod */
    ini("world", "required=true\n");
    disk_text("mods/world/data/city.sbc", "x");
    /* a world mod that is not required */
    ini("world_soft", "");
    disk_text("mods/world_soft/data/city.sbc", "x");
    /* a bad type */
    ini("badtype", "");
    disk_file("mods/badtype/texture/a.png", "GIF8", 4, 50);
    /* scripts */
    ini("scripted", "");
    disk_file("mods/scripted/texture/a.png", png_header, 8, 50);
    disk_text("mods/scripted/scripts/main.lua", "print(1)");
    /* id and folder differ */
    disk_text("mods/mismatch/mod.ini", "id=other\nname=X\nversion=1\nformat=2\n");
    disk_file("mods/mismatch/texture/a.png", png_header, 8, 50);
    /* no manifest */
    disk_file("mods/nomanifest/texture/a.png", png_header, 8, 50);
    /* too new */
    disk_text("mods/future/mod.ini", "id=future\nname=F\nversion=1\nformat=3\n");
    disk_file("mods/future/texture/a.png", png_header, 8, 50);
    /* an older format, and no format */
    disk_text("mods/oldformat/mod.ini", "id=oldformat\nname=O\nversion=1\nformat=1\n");
    disk_file("mods/oldformat/texture/a.png", png_header, 8, 50);
    disk_text("mods/wrongyes/mod.ini", "id=wrongyes\nname=W\nversion=1\nformat=2\nrequired=1\n");
    disk_file("mods/wrongyes/texture/a.png", png_header, 8, 50);
    disk_text("mods/overrosa/mod.ini", "id=overrosa\nname=G\nversion=1\nformat=2\n");
    disk_file("mods/overrosa/texture/a.png", png_header, 8, 50);
    disk_text("mods/noformat/mod.ini", "id=noformat\nname=N\nversion=1\n");
    disk_file("mods/noformat/texture/a.png", png_header, 8, 50);
    /* nothing in a slot */
    ini("empty", "");
    disk_text("mods/empty/notes.txt", "x");
    /* not a mod folder name */
    disk_file("mods/bad..name/texture/a.png", png_header, 8, 50);
    /* a file that is not a mod */
    disk_text("mods/loose.txt", "x");
}

/* The needs of a mod: the order of the catalog, and what stays out. */
static void test_needs(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    static char big[9000];
    int i;

    disk_clear();
    ini("a_gun", "requires=z_lib 1.0\n");
    ini("b_old", "requires=z_lib 1.1\n");
    ini("c_lost", "requires=nothing\n");
    ini("d_bad", "requires=z_lib>=1\n");
    ini("e_note", "colour=red\n");
    ini("z_lib", "");
    for (i = 0; i < 6; i++) {
        static const char *const names[] = {"a_gun", "b_old", "c_lost", "d_bad", "e_note", "z_lib"};
        char path[64];

        snprintf(path, sizeof path, "mods/%s/texture/a.png", names[i]);
        disk_file(path, png_header, 8, 50 + i);
    }
    check("needs: three mods stay", host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0) == 3);
    check("needs: the library comes first", strcmp(catalog.mods[0].id, "e_note") == 0 && strcmp(catalog.mods[1].id, "z_lib") == 0 &&
                                                strcmp(catalog.mods[2].id, "a_gun") == 0);
    check("needs: the files stay with their mod", catalog.mods[2].file_count == 1 && catalog.mods[2].files[0].size == 50 && catalog.bytes == 159);
    check("needs: too old", has_issue(&catalog, "b_old: mod.ini: requires: mod \"z_lib\" has version 1.0.0, expected 1.1 or later"));
    check("needs: not there", has_issue(&catalog, "c_lost: mod.ini: requires: mod \"nothing\" not found"));
    check("needs: a wrong form has the line", has_issue(&catalog, "d_bad: mod.ini:5: requires: invalid value \"z_lib>=1\", expected"));
    check("needs: an unknown key is a warning", catalog.warning_count == 1 && strstr(catalog.warnings[0], "e_note: mod.ini:5: unknown key \"colour\"") != NULL);
    host_catalog_free(&catalog);

    /* A long mod.ini with an option. The name of the option section must not change the name of the mod. */
    disk_clear();
    i = snprintf(big, sizeof big, "id=long\nname=Long\nversion=1\nformat=2\n[option.a]\ntitle=A\nkind=int\ndefault=1\n");
    memset(big + i, ';', 8000);
    for (; i < 8000; i += 100)
        big[i] = '\n';
    disk_text("mods/long/mod.ini", big);
    disk_file("mods/long/texture/a.png", png_header, 8, 50);
    check("needs: a mod.ini of 8 KB with an option", host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0) == 1 && catalog.issue_count == 0);
    host_catalog_free(&catalog);
}

/* The owner gives values to the options, with no file: a server with its own store does this. */
static void test_options(void)
{
    static const ModOptionValue values[] = {{"shop", "rifle_price", "500"}, {"shop", "tint", "blue"}, {"gone", "x", "1"}};
    const HostChoices choices = {NULL, 0, values, 3};
    static const char text[] = "[gun]\ntype=item\nmass=1\nsize=1,1,1\nprice=$rifle_price\n";
    static HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    char before[65], after[65];
    const HostMod *mod = &catalog.mods[0];

    disk_clear();
    ini("shop", "required=true\n[option.rifle_price]\ntitle=Price\nkind=int\ndefault=700\nmin=100\nmax=5000\n[option.tint]\ntitle=Tint\nkind=choice\n"
                "choices=red, green\ndefault=red\n");
    disk_text("mods/shop/content/all.ini", text);
    host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 1, NULL);
    check("options: the panel gets them", catalog.mod_count == 1 && mod->option_count == 2 && strcmp(mod->options[0].title, "Price") == 0 &&
                                              strcmp(mod->options[0].value, "700") == 0 && mod->options[0].max == 5000.0);
    check("options: the default is in the records", catalog.records != NULL && strstr(catalog.records->server.bytes, "price=700\n") != NULL);
    sha256_buffer(catalog.records->server.bytes, catalog.records->server.length, before);
    host_catalog_free(&catalog);
    host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 1, &choices);
    check("options: a value of the owner", catalog.mod_count == 1 && strcmp(mod->options[0].value, "500") == 0 && strcmp(mod->options[0].default_value, "700") == 0 &&
                                               strstr(catalog.records->server.bytes, "price=500\n") != NULL);
    check("options: a wrong value keeps the default", strcmp(mod->options[1].value, "red") == 0 && catalog.warning_count == 2 &&
                                                          strstr(catalog.warnings[0], "shop: option tint: invalid value \"blue\", expected red or green, using \"red\"") != NULL);
    check("options: a mod that is not there", strstr(catalog.warnings[1], "mod \"gone\" not found") != NULL && catalog.issue_count == 0);
    sha256_buffer(catalog.records->server.bytes, catalog.records->server.length, after);
    check("options: the records change", strcmp(before, after) != 0);
    host_catalog_free(&catalog);
}

/* A mod that goes past the limits needs the word of the owner. */
static void test_unsafe(void)
{
    HostChoices choices = {0};
    static HostCatalog catalog;
    OfferLimits limits = offer_default_limits();

    disk_clear();
    ini("joke", "required=true\nunsafe_limits=true\n");
    disk_text("mods/joke/content/all.ini", "[ball]\ntype=bullet\nparent=overrosa:magnum_bullet\nmass=200000kg\n");
    ini("lib", "required=true\nrequires=joke\n");
    disk_text("mods/lib/content/all.ini", "[plain]\ntype=bullet\nparent=overrosa:magnum_bullet\n");
    host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 1, &choices);
    check("unsafe: the mod stays out", catalog.mod_count == 0 && catalog.records == NULL &&
                                           has_issue(&catalog, "joke: mod.ini: unsafe_limits: requires allow_unsafe_limits=true in the config of the server"));
    check("unsafe: so does a mod that needs it", has_issue(&catalog, "lib: mod.ini: requires: mod \"joke\" not found"));
    host_catalog_free(&catalog);
    choices.allow_unsafe_limits = 1;
    host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 1, &choices);
    check("unsafe: the owner takes it", catalog.mod_count == 2 && catalog.issue_count == 0 && catalog.records != NULL &&
                                            strstr(catalog.records->client.bytes, "unsafe_limits=true\nmass=200000kg\n") != NULL);
    check("unsafe: the log has the value", catalog.warning_count == 1 && strstr(catalog.warnings[0], "[ball] mass: \"200000kg\" for joke:ball exceeds the limit (") != NULL);
    host_catalog_free(&catalog);
}

/* A library is in the offer only when a mod needs it. */
static void test_library(void)
{
    HostChoices choices = {0};
    static HostCatalog catalog;
    OfferLimits limits = offer_default_limits();

    disk_clear();
    ini("lib", "required=true\nlibrary=true\n");
    disk_text("mods/lib/content/all.ini", "[plain]\ntype=bullet\nparent=overrosa:magnum_bullet\n");
    host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 0, &choices);
    check("library: alone it stays out, with no issue", catalog.mod_count == 0 && catalog.issue_count == 0 && catalog.records == NULL && catalog.bytes == 0 &&
                                                                     catalog.unused_libraries == 1);
    host_catalog_free(&catalog);
    choices.keep_libraries = 1;
    host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 1, &choices);
    check("library: a tool can keep it", catalog.mod_count == 1 && catalog.records != NULL && catalog.records->count == 1);
    host_catalog_free(&catalog);
    choices.keep_libraries = 0;
    ini("a", "required=true\nrequires=lib 1\n");
    disk_text("mods/a/content/all.ini", "[mine]\ntype=bullet\nparent=lib:plain\n");
    host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 0, &choices);
    check("library: a mod that needs it brings it", catalog.mod_count == 2 && strcmp(catalog.mods[0].id, "lib") == 0 && catalog.issue_count == 0 && catalog.unused_libraries == 0 &&
                                                        catalog.records != NULL && catalog.records->count == 2);
    host_catalog_free(&catalog);
}

static void test_scan(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    int count, i;
    const HostMod *mod = NULL;
    const HostFile *file;
    char hash[65];

    build_disk();
    count = host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    check("scan: two mods are good", count == 2);
    check("scan: order is by name", count == 2 && strcmp(catalog.mods[0].id, "good") == 0 &&
                                        strcmp(catalog.mods[1].id, "world") == 0);
    check("scan: good has 3 files", catalog.mods[0].file_count == 3);
    check("scan: good is cosmetic", catalog.mods[0].sim == 0 && catalog.mods[0].required == 0);
    check("scan: world is sim and required", catalog.mods[1].sim == 1 && catalog.mods[1].required == 1);
    check("scan: name is read", strcmp(catalog.mods[0].name, "Mod good") == 0);
    check("scan: bytes are counted", catalog.mods[0].bytes == 600 && catalog.bytes == 601);
    {
        const HostMod *good = &catalog.mods[0];
        int f, texture = -1, sound = -1, model = -1;

        for (f = 0; f < good->file_count; f++) {
            if (strcmp(good->files[f].path, "texture/desert01.png") == 0)
                texture = f;
            else if (strcmp(good->files[f].path, "sound/shot.wav") == 0)
                sound = f;
            else if (strcmp(good->files[f].path, "model/item_ak47.csm") == 0)
                model = f;
        }
        check("urls: the GitHub address stays, CR LF cut", texture >= 0 && good->files[texture].url_count == 1 &&
                                                               strcmp(good->files[texture].urls[0], "https://github.com/a/tex.png") == 0);
        check("urls: an address on another website is left out with an issue", has_issue(&catalog, "not on GitHub"));
        check("urls: an address that breaks the rules is left out", sound >= 0 && good->files[sound].url_count == 0);
        check("urls: at most 4 for a file", model >= 0 && good->files[model].url_count == 4 &&
                                                strcmp(good->files[model].urls[3], "https://github.com/a/4") == 0);
        check("urls: a name that is not in the mod is an issue", has_issue(&catalog, "\" not found"));
        check("urls: a refused address is an issue", has_issue(&catalog, "invalid URL"));
        check("urls: a line with no address is an issue", has_issue(&catalog, "line has no URL"));
        check("urls: a fifth address is an issue", has_issue(&catalog, "too many URLs"));
        check("urls: urls.txt is not a file of the mod", good->file_count == 3);
    }
    sha256_buffer("x", 1, hash);
    file = host_catalog_find(&catalog, hash, &mod);
    check("find: world file by hash", file != NULL && mod != NULL && strcmp(file->path, "data/city.sbc") == 0);
    check("find: the mod of the file", mod != NULL && strcmp(mod->id, "world") == 0);
    check("find: unknown hash", host_catalog_find(&catalog, "00", NULL) == NULL);
    check("issue: readme ignored", has_issue(&catalog, "readme.txt"));
    check("issue: a document of a mod is not an issue", !has_issue(&catalog, "CREDITS"));
    check("issue: not required", has_issue(&catalog, "world_soft") && has_issue(&catalog, "required=true"));
    check("issue: bad type", has_issue(&catalog, "badtype"));
    check("issue: scripts", has_issue(&catalog, "scripts"));
    check("issue: mismatch", has_issue(&catalog, "mismatch"));
    check("issue: no manifest", has_issue(&catalog, "nomanifest"));
    check("issue: future", has_issue(&catalog, "future: mod.ini: format: requires a newer version of OverRosa"));
    check("issue: older format", has_issue(&catalog, "oldformat: mod.ini: format: invalid value \"1\", expected 2"));
    check("issue: a wrong value of required", has_issue(&catalog, "wrongyes: mod.ini: required: invalid value \"1\", expected true or false"));
    check("issue: the id of the game", has_issue(&catalog, "overrosa: mod.ini: id: \"overrosa\" is reserved for the game"));
    check("issue: no format", has_issue(&catalog, "noformat: mod.ini: missing key \"format\""));
    check("issue: empty", has_issue(&catalog, "mod has no files"));
    check("issue: bad folder name", has_issue(&catalog, "bad..name"));
    for (i = 0; i < catalog.issue_count; i++)
        if (strstr(catalog.issues[i], "files.txt") != NULL)
            check("files.txt is not an issue", 0);
    host_catalog_free(&catalog);
    check("free: empty", catalog.mod_count == 0);

    /* an empty root and a missing root */
    check("scan: missing root", host_catalog_scan(&catalog, &fake_fs, "nothing", &limits, NULL, 0) == 0);
    host_catalog_free(&catalog);
}

static void test_limits(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    int i;
    char path[192];

    /* a file above the file limit */
    disk_clear();
    ini("a", "");
    disk_file("mods/a/texture/a.png", png_header, 8, 1000);
    limits.file = 999;
    check("limit: file", host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0) == 0);
    check("limit: file issue", has_issue(&catalog, "file too large"));
    host_catalog_free(&catalog);
    limits.file = 1000;
    check("limit: file at the limit", host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0) == 1);
    host_catalog_free(&catalog);

    /* a mod above the mod limit, and all mods above the total */
    disk_clear();
    ini("a", "");
    disk_file("mods/a/texture/a.png", png_header, 8, 600);
    disk_file("mods/a/texture/b.png", png_header, 8, 600);
    limits = offer_default_limits();
    limits.mod = 1000;
    check("limit: mod", host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0) == 0);
    host_catalog_free(&catalog);
    disk_clear();
    ini("a", "");
    ini("b", "");
    disk_file("mods/a/texture/a.png", png_header, 8, 600);
    disk_file("mods/b/texture/a.png", png_header, 8, 600);
    limits = offer_default_limits();
    limits.total = 1000;
    check("limit: total keeps the first mod", host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0) == 1 &&
                                                  strcmp(catalog.mods[0].id, "a") == 0);
    host_catalog_free(&catalog);

    /* one mod over the limit is left out */
    disk_clear();
    for (i = 0; i < OFFER_MAX_MODS + 1; i++) {
        char id[8];

        snprintf(id, sizeof id, "m%d", i);
        ini(id, "");
        snprintf(path, sizeof path, "mods/%s/texture/a.png", id);
        disk_file(path, png_header, 8, 20);
    }
    limits = offer_default_limits();
    check("limit: the most mods", host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0) == OFFER_MAX_MODS);
    check("limit: issue for the mod over the limit", has_issue(&catalog, "too many mods"));
    host_catalog_free(&catalog);

    /* more files than the offer allows in one mod */
    disk_clear();
    ini("a", "");
    for (i = 0; i < 70; i++)
        if (file_total < MAX_FILES - 1) {
            snprintf(path, sizeof path, "mods/a/texture/t%d.png", i);
            disk_file(path, png_header, 8, 10);
        }
    check("limit: many files inside the offer limit", host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0) == 1 &&
                                                       catalog.mods[0].file_count == file_total - 1);
    host_catalog_free(&catalog);
}

static void test_content(void)
{
    check("content: png", host_content_ok("texture/a.png", png_header, 8));
    check("content: png short", !host_content_ok("texture/a.png", png_header, 7));
    check("content: wav", host_content_ok("sound/a.wav", wav_header, 12));
    check("content: ogg", host_content_ok("sound/a.ogg", (const unsigned char *)"OggS", 4) && !host_content_ok("sound/a.ogg", wav_header, 12));
    check("content: wav not wave", !host_content_ok("sound/a.wav", (const unsigned char *)"RIFF0000AVI ", 12));
    check("content: csm", host_content_ok("model/a.csm", (const unsigned char *)"CSMo", 4));
    check("content: csm other", !host_content_ok("model/a.csm", (const unsigned char *)"CSMx", 4));
    check("content: map file", host_content_ok("data/city.sbc", (const unsigned char *)"x", 1));
    check("content: empty", !host_content_ok("data/city.sbc", (const unsigned char *)"x", 0));
    check("content: no slot", !host_content_ok("shader/a.png", png_header, 8));
}

/* A mod with item records (slice S3): a good file is a world mod, and a bad section is left out with the reason. The folder
 * items/ is not a folder of a mod. */
static void test_items(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    const char *good = "[gun_a]\ntype=item\nmass=2\nsize=0.1,0.1,0.5\nprice=100\n[gun_b]\ntype=item\nmass=3\nsize=0.1,0.1,0.6\n";
    const char *bad = "[gun_a]\ntype=item\nmass=0\nsize=0.1,0.1,0.5\n";
    int count, i, found_good = 0, found_bad = 0, old_files = -1;

    disk_clear();
    ini("itemsgood", "required=true\n");
    disk_text("mods/itemsgood/content/guns.ini", good);
    ini("itemsbad", "required=true\n");
    disk_text("mods/itemsbad/content/guns.ini", bad);
    ini("itemsold", "required=true\n");
    disk_text("mods/itemsold/content/guns.ini", good);
    disk_text("mods/itemsold/items/guns.ini", good);
    check("items: the content check takes the file", host_content_problem("content/guns.ini", (const unsigned char *)good, strlen(good)) == NULL);
    check("items: the content check refuses a file that is too large",
          host_content_problem("content/guns.ini", (const unsigned char *)good, MOD_FILE_MAX_BYTES + 1) != NULL);
    count = host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 1, NULL);
    for (i = 0; i < count; i++) {
        if (strcmp(catalog.mods[i].id, "itemsgood") == 0)
            found_good = catalog.mods[i].sim;
        if (strcmp(catalog.mods[i].id, "itemsbad") == 0)
            found_bad = 1;
        if (strcmp(catalog.mods[i].id, "itemsold") == 0)
            old_files = catalog.mods[i].file_count + catalog.mods[i].source_count;
    }
    check("items: a mod with records is a world mod", count >= 1 && found_good == 1);
    check("items: a mod with a bad record stays", found_bad == 1);
    check("items: a file of items/ is not a file of the mod", old_files == 1 &&
                                                                 has_issue(&catalog, "itemsold: items/guns.ini: not a mod file, ignored"));
    check("items: the catalog has the records of the good sections", catalog.records != NULL && catalog.records->count == 4);
    if (catalog.records != NULL) {
        const char *client = catalog.records->client.bytes, *server = catalog.records->server.bytes;

        check("items: the hash is the one of the text of the clients", strlen(catalog.records_sha256) == 64);
        check("items: a client gets the price", strstr(client, "price=100") != NULL && strstr(server, "price=100") != NULL);
        check("items: the other keys stay", strstr(client, "[itemsgood:gun_b]") != NULL && strstr(client, "mass=3") != NULL);
    }
    check("items: a mod has no file to download", catalog.mods[0].file_count == 0 && host_catalog_find(&catalog, catalog.records_sha256, NULL) == NULL);
    check("items: the issue says why", has_issue(&catalog, "itemsbad: content/guns.ini:3: [gun_a] mass: invalid value \"0\""));
    host_catalog_free(&catalog);
}

/* A file of content/ (slice S4): items and cars in one file. A section with no type is left out. */
static void test_content_files(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    const char *good = "[a_gun]\ntype=item\nmass=2\nsize=0.1,0.1,0.5\nprice=100\n[a_car]\ntype=vehicle\nparent=overrosa:town\nprice=900\nshop=overrosa:cars\n";
    const char *no_type = "[a_gun]\nmass=2\nsize=0.1,0.1,0.5\n";
    const char *bad_car = "[a_car]\ntype=vehicle\nparent=overrosa:plane\n";
    int count, i, found_good = 0, found_bad = 0;

    disk_clear();
    ini("contentgood", "required=true\n");
    disk_text("mods/contentgood/content/all.ini", good);
    ini("contentbad", "required=true\n");
    disk_text("mods/contentbad/content/all.ini", no_type);
    disk_text("mods/contentbad/content/car.ini", bad_car);
    count = host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 1, NULL);
    for (i = 0; i < count; i++) {
        if (strcmp(catalog.mods[i].id, "contentgood") == 0)
            found_good = catalog.mods[i].sim;
        if (strcmp(catalog.mods[i].id, "contentbad") == 0)
            found_bad = 1;
    }
    check("content files: a mod with content is a world mod", count >= 1 && found_good == 1);
    check("content files: a mod with a bad section stays", found_bad == 1 && has_issue(&catalog, "contentbad: content/all.ini:1: [a_gun] missing key \"type\"") &&
                                                              has_issue(&catalog, "contentbad: content/car.ini:3: [a_car] parent: invalid value"));
    if (catalog.records != NULL) {
        const char *client = catalog.records->client.bytes;

        check("content files: a client gets the price and the shop", strstr(client, "price") != NULL && strstr(client, "shop") != NULL);
        check("content files: the types stay", strstr(client, "type=vehicle\nnumber=128\n") != NULL && strstr(client, "parent=overrosa:town") != NULL);
    }
    host_catalog_free(&catalog);
}

/* ---- the offer ---- */

static void test_offer_roundtrip(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    Offer offer;
    HostPlugin plugins[2] = {{"sv.bans", "Bans", "0.1.0"}, {"sv.\"q\"", "Back\\slash", "1"}};
    int all[2] = {0, 1}, reversed[2] = {1, 0};
    size_t length;
    char *text;
    OfferError error;

    build_disk();
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);

    memset(&offer, 0, sizeof offer);
    text = host_offer_write(&catalog, all, 2, OFFER_STATUS_OK, NULL, plugins, 2, NULL, &length);
    check("offer: written", text != NULL && length == strlen(text));
    error = text != NULL ? offer_parse(text, length, &limits, &offer) : OFFER_ERR_MEMORY;
    check("offer: the reader takes it", error == OFFER_ERR_NONE);
    if (error == OFFER_ERR_NONE) {
        check("offer: status", offer.status == OFFER_STATUS_OK);
        check("offer: mod count", offer.mod_count == 2);
        check("offer: mod id and order", strcmp(offer.mods[0].id, "good") == 0 && strcmp(offer.mods[1].id, "world") == 0);
        check("offer: flags", !offer.mods[0].required && !offer.mods[0].sim && offer.mods[1].required && offer.mods[1].sim);
        check("offer: file count", offer.mods[0].file_count == 3 && offer.mods[1].file_count == 1);
        check("offer: file size", offer.mods[1].files[0].size == 1);
        check("offer: plugins", offer.plugin_count == 2 && strcmp(offer.plugins[0].id, "sv.bans") == 0);
        check("offer: escaped plugin", strcmp(offer.plugins[1].id, "sv.\"q\"") == 0 &&
                                           strcmp(offer.plugins[1].name, "Back\\slash") == 0);
        check("offer: hash roundtrip", strcmp(offer.mods[1].files[0].sha256, catalog.mods[1].files[0].sha256) == 0);
        {
            int f, urls = 0;

            for (f = 0; f < offer.mods[0].file_count; f++)
                urls += offer.mods[0].files[f].url_count;
            check("offer: the addresses go to the offer (1 + 0 + 4)", urls == 5 && offer.mods[1].files[0].url_count == 0);
        }
        offer_free(&offer);
    }
    free(text);

    /* the order of the list is the order of the layers */
    text = host_offer_write(&catalog, reversed, 2, OFFER_STATUS_OK, NULL, NULL, 0, NULL, &length);
    error = text != NULL ? offer_parse(text, length, &limits, &offer) : OFFER_ERR_MEMORY;
    check("offer: reversed order", error == OFFER_ERR_NONE && strcmp(offer.mods[0].id, "world") == 0);
    if (error == OFFER_ERR_NONE)
        offer_free(&offer);
    free(text);

    /* a client with a lower file limit refuses the same offer: the writer does not know the client */
    text = host_offer_write(&catalog, all, 2, OFFER_STATUS_OK, NULL, NULL, 0, NULL, &length);
    limits.file = 250;
    error = text != NULL ? offer_parse(text, length, &limits, &offer) : OFFER_ERR_NONE;
    check("offer: client too small", error == OFFER_ERR_LIMIT);
    free(text);
    limits = offer_default_limits();

    /* none and incompatible */
    text = host_offer_write(&catalog, NULL, 0, OFFER_STATUS_NONE, NULL, NULL, 0, NULL, &length);
    error = text != NULL ? offer_parse(text, length, &limits, &offer) : OFFER_ERR_MEMORY;
    check("offer: none", error == OFFER_ERR_NONE && offer.status == OFFER_STATUS_NONE && offer.mod_count == 0);
    if (error == OFFER_ERR_NONE)
        offer_free(&offer);
    free(text);
    text = host_offer_write(&catalog, NULL, 0, OFFER_STATUS_INCOMPATIBLE, "Needs a \"bigger\" client", NULL, 0, NULL, &length);
    error = text != NULL ? offer_parse(text, length, &limits, &offer) : OFFER_ERR_MEMORY;
    check("offer: incompatible", error == OFFER_ERR_NONE && offer.status == OFFER_STATUS_INCOMPATIBLE &&
                                     strcmp(offer.reason, "Needs a \"bigger\" client") == 0);
    if (error == OFFER_ERR_NONE)
        offer_free(&offer);
    free(text);

    /* combinations that the writer refuses */
    check("offer: ok with no mod", host_offer_write(&catalog, NULL, 0, OFFER_STATUS_OK, NULL, NULL, 0, NULL, &length) == NULL);
    check("offer: none with a mod", host_offer_write(&catalog, all, 1, OFFER_STATUS_NONE, NULL, NULL, 0, NULL, &length) == NULL);
    check("offer: incompatible with no reason",
          host_offer_write(&catalog, NULL, 0, OFFER_STATUS_INCOMPATIBLE, "", NULL, 0, NULL, &length) == NULL);
    reversed[0] = 5;
    check("offer: index out of the catalog", host_offer_write(&catalog, reversed, 1, OFFER_STATUS_OK, NULL, NULL, 0, NULL, &length) == NULL);
    check("offer: too many mods", host_offer_write(&catalog, all, OFFER_MAX_MODS + 1, OFFER_STATUS_OK, NULL, NULL, 0, NULL, &length) == NULL);
    host_catalog_free(&catalog);
}

/* The message of the day and the image of the server go into the offer and the client reader takes them. */
static void test_info(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    Offer offer;
    HostInfo info;
    size_t length;
    char *text;
    char hash[65];

    memset(hash, 'b', 64);
    hash[64] = 0;
    build_disk();
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);

    memset(&info, 0, sizeof info);
    info.motd = "Welcome to \"my\" server \\ \xc3\xa9";
    info.icon_sha256 = hash;
    info.icon_size = 4096;
    text = host_offer_write(&catalog, NULL, 0, OFFER_STATUS_NONE, NULL, NULL, 0, &info, &length);
    check("info: written", text != NULL);
    memset(&offer, 0, sizeof offer);
    check("info: the reader takes it", text != NULL && offer_parse(text, length, &limits, &offer) == OFFER_ERR_NONE);
    check("info: the message is the same", strcmp(offer.motd, info.motd) == 0);
    check("info: the image is the same", offer.has_icon && strcmp(offer.icon_sha256, hash) == 0 && offer.icon_size == 4096);
    offer_free(&offer);
    free(text);

    /* no message and no image: the fields are not written */
    info.motd = "";
    info.icon_sha256 = NULL;
    info.icon_size = 0;
    text = host_offer_write(&catalog, NULL, 0, OFFER_STATUS_NONE, NULL, NULL, 0, &info, &length);
    check("info: empty values are left out", text != NULL && strstr(text, "motd") == NULL && strstr(text, "icon") == NULL);
    free(text);
    host_catalog_free(&catalog);
}

/* The lines of information and the names of the players go into the offer and the client reader takes them. */
static void test_server_info(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    Offer offer;
    HostInfo info;
    static const HostDetail details[2] = {{"Mode", "Round game"}, {"Map", "Quote \" and \\ slash"}};
    static const char *const players[3] = {"Ann", "B\"ob", "Cy"};
    size_t length;
    char *text;

    build_disk();
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    memset(&info, 0, sizeof info);
    info.details = details;
    info.detail_count = 2;
    info.players = players;
    info.player_count = 3;
    text = host_offer_write(&catalog, NULL, 0, OFFER_STATUS_NONE, NULL, NULL, 0, &info, &length);
    memset(&offer, 0, sizeof offer);
    check("server info: the reader takes the offer", text != NULL && offer_parse(text, length, &limits, &offer) == OFFER_ERR_NONE);
    check("server info: the players are the same", offer.player_count == 3 && strcmp(offer.players[1], "B\"ob") == 0);
    check("server info: the details are the same", offer.detail_count == 2 && strcmp(offer.details[0].value, "Round game") == 0 &&
                                                       strcmp(offer.details[1].value, "Quote \" and \\ slash") == 0);
    offer_free(&offer);
    free(text);
    info.detail_count = 0;
    info.player_count = 0;
    text = host_offer_write(&catalog, NULL, 0, OFFER_STATUS_NONE, NULL, NULL, 0, &info, &length);
    check("server info: nothing to say, nothing written", text != NULL && strstr(text, "players") == NULL && strstr(text, "details") == NULL);
    free(text);
    host_catalog_free(&catalog);
}

static void test_escape(void)
{
    char out[16];
    size_t used;

    used = host_json_escape(out, sizeof out, "a\"b\\c\n");
    check("escape: text", strcmp(out, "a\\\"b\\\\c\\u000a") == 0 && used == strlen(out));
    used = host_json_escape(out, 6, "abcdefgh");
    check("escape: cut at the size", used == 5 && strcmp(out, "abcde") == 0);
    used = host_json_escape(out, 4, "a\"\"");
    check("escape: never half an escape", out[used] == 0 && used <= 3 && strcmp(out, "a\\\"") == 0);
}

static void test_overrides(void)
{
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    static const char *const good_urls[] = {
        "texture/desert01.png https://raw.githubusercontent.com/a/b/main/tex.png",
        "texture/desert01.png https://mirror.example.org/tex.png",
        "sound/other.wav https://github.com/a/other.wav",
    };
    HostModOverride overrides[3];
    const HostMod *good = NULL, *soft = NULL;
    int f, texture = -1;

    disk_clear();
    ini("good", "");
    disk_file("mods/good/texture/desert01.png", png_header, 8, 100);
    disk_file("mods/good/sound/shot.wav", wav_header, 12, 200);
    ini("world_soft", "");
    disk_text("mods/world_soft/data/city.sbc", "x");

    overrides[0].id = "good";
    overrides[0].required = 1;
    overrides[0].urls = good_urls;
    overrides[0].url_count = 3;
    overrides[1].id = "world_soft";
    overrides[1].required = 1;
    overrides[1].urls = NULL;
    overrides[1].url_count = 0;
    overrides[2].id = "ghost";
    overrides[2].required = 1;
    overrides[2].urls = NULL;
    overrides[2].url_count = 0;

    check("override: both mods join", host_catalog_scan(&catalog, &fake_fs, "mods", &limits, overrides, 3) == 2);
    for (f = 0; f < catalog.mod_count; f++) {
        if (strcmp(catalog.mods[f].id, "good") == 0)
            good = &catalog.mods[f];
        else if (strcmp(catalog.mods[f].id, "world_soft") == 0)
            soft = &catalog.mods[f];
    }
    check("override: required forced on a cosmetic mod", good != NULL && good->required == 1 && good->sim == 0);
    check("override: required forced on a world mod", soft != NULL && soft->required == 1 && soft->sim == 1);
    for (f = 0; good != NULL && f < good->file_count; f++)
        if (strcmp(good->files[f].path, "texture/desert01.png") == 0)
            texture = f;
    check("override: the GitHub address joins the file",
          texture >= 0 && good->files[texture].url_count == 1 &&
              strcmp(good->files[texture].urls[0], "https://raw.githubusercontent.com/a/b/main/tex.png") == 0);
    check("override: an address on another website is an issue", has_issue(&catalog, "not on GitHub"));
    check("override: an address for a missing file is an issue", has_issue(&catalog, "\" not found"));
    check("override: an override with no mod is an issue", has_issue(&catalog, "mod override: mod"));
    host_catalog_free(&catalog);

    /* an override that makes a world mod optional is refused: the map rule stays */
    disk_clear();
    ini("world", "required=true\n");
    disk_text("mods/world/data/city.sbc", "x");
    overrides[0].id = "world";
    overrides[0].required = 0;
    overrides[0].urls = NULL;
    overrides[0].url_count = 0;
    check("override: a world mod cannot be optional",
          host_catalog_scan(&catalog, &fake_fs, "mods", &limits, overrides, 1) == 0);
    check("override: the map rule issue stays", has_issue(&catalog, "required=true"));
    host_catalog_free(&catalog);

    /* an override with required=-1 keeps the value of the manifest */
    disk_clear();
    ini("good", "");
    disk_file("mods/good/texture/desert01.png", png_header, 8, 100);
    overrides[0].id = "good";
    overrides[0].required = -1;
    overrides[0].urls = NULL;
    overrides[0].url_count = 0;
    check("override: -1 keeps the value of the manifest",
          host_catalog_scan(&catalog, &fake_fs, "mods", &limits, overrides, 1) == 1 && catalog.mods[0].required == 0);
    host_catalog_free(&catalog);
}

/* The host finds the API of a mod from its files: 2 for a map file with chunks, 3 for a file of records, and 1 for each
 * other file. The building files are 0 by 0 cells, so each one is the header, the counts and the 16 areas, with no chunk. */
static void test_mod_api(void)
{
    static const unsigned char version_1010[4] = {0xf2, 3, 0, 0};
    static const unsigned char version_10[4] = {10, 0, 0, 0};
    static const unsigned char version_1006[4] = {0xee, 3, 0, 0};
    static const unsigned char version_1002[4] = {0xea, 3, 0, 0};
    HostCatalog catalog;
    OfferLimits limits = offer_default_limits();
    int count;

    disk_clear();
    ini("chunks", "required=true\n");
    disk_file("mods/chunks/data/building/shop.sbb", version_1010, 4, 472);
    ini("plain", "required=true\n");
    disk_file("mods/plain/data/building/shop.sbb", version_10, 4, 472);
    count = host_catalog_scan_deep(&catalog, &fake_fs, "mods", &limits, 1, NULL);
    check("mod api: both mods stay", count == 2 && strcmp(catalog.mods[0].id, "chunks") == 0 &&
                                         strcmp(catalog.mods[1].id, "plain") == 0);
    check("mod api: a building of version 1010 needs 2", count == 2 && catalog.mods[0].min_api == 2 && catalog.mods[1].min_api == 1);
    check("mod api: the file of the mod is kept", count == 2 && catalog.mods[0].file_count == 1);
    host_catalog_free(&catalog);

    disk_clear();
    ini("block", "required=true\n");
    disk_file("mods/block/data/block/a.sbl", version_1002, 4, 472);
    ini("city", "required=true\n");
    disk_file("mods/city/data/city.sbc", version_1006, 4, 472);
    ini("records", "required=true\n");
    disk_text("mods/records/content/a.ini", "[knife]\ntype=item\nmass=1\nsize=1,1,1\n");
    count = host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    check("mod api: a block of version 1002 needs 2", count == 3 && catalog.mods[0].min_api == 2);
    check("mod api: a city of version 1006 needs 2", count == 3 && catalog.mods[1].min_api == 2);
    check("mod api: a file of records needs 4", count == 3 && catalog.mods[2].min_api == 4);
    host_catalog_free(&catalog);
}

static int has_warning(const HostCatalog *catalog, const char *text)
{
    int i;

    for (i = 0; i < catalog->warning_count; i++)
        if (strcmp(catalog->warnings[i], text) == 0)
            return 1;
    return 0;
}

/* The names of a record that lead to nothing are warnings, and the mod stays. */
static void test_refs(void)
{
    static HostCatalog catalog;
    OfferLimits limits = offer_default_limits();

    disk_clear();
    ini("refs.good", "required=true\n");
    disk_file("mods/refs.good/sound/pop.wav", wav_header, 12, 200);
    disk_file("mods/refs.good/texture/puff.png", png_header, 8, 100);
    disk_file("mods/refs.good/model/gun.csm", "CSMo", 4, 300);
    disk_text("mods/refs.good/content/all.ini", "[gun]\ntype=item\nmass=1\nsize=1,1,1\nmodel=GUN\ngun.bullet=overrosa:ak47_bullet\nfits_in=overrosa:ak47\n"
                                               "fire_effect=shot\nload_effect=none\nunload_effect=overrosa:magazine\n"
                                               "[shot]\ntype=effect\nsound=pop\ntexture=puff\nsub_effects=overrosa:casing\n"
                                               "[cap]\ntype=effect\nmodel=overrosa:casing\n"
                                               "[bang]\ntype=sound\nfile=pop\n[loud]\ntype=effect\nsound=bang\nend_effect=bang\n"
                                               "[menu]\ntype=ui\nclick_effect=bang\n");
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    host_refs_check(&catalog);
    check("refs: good names give no warning", catalog.mod_count == 1 && catalog.warning_count == 0);
    host_catalog_free(&catalog);

    ini("refs.typo", "required=true\n");
    disk_text("mods/refs.typo/content/old.ini", "[knife]\ntype=item\nmass=1\nsize=1,1,1\ntexture=stel\n");
    disk_text("mods/refs.typo/content/all.ini", "[gun]\ntype=item\nmass=1\nsize=1,1,1\ngun.bullet=overrosa:ak48_bullet\nfits_in=launcher\n"
                                               "fire_effect=shoot\nload_effect=refs.good:shot\n"
                                               "[shot]\ntype=effect\nsound=pop\nend_effect=overrosa:car\n"
                                               "[car]\ntype=vehicle\nparent=overrosa:town\nwheel.model=whel\n");
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    host_refs_check(&catalog);
    check("refs: the mod stays, and each wrong name is told", catalog.mod_count == 2 && catalog.warning_count == 7);
    check("refs: a file of another mod does not count", has_warning(&catalog, "refs.typo: [shot] sound: sound \"pop\" not found, expected sound/pop.wav or .ogg"));
    check("refs: an effect", has_warning(&catalog, "refs.typo: [gun] fire_effect: effect \"shoot\" not found, did you mean \"shot\"?"));
    check("refs: an effect of the base", has_warning(&catalog, "refs.typo: [shot] end_effect: effect \"overrosa:car\" not found"));
    check("refs: a texture of an item", has_warning(&catalog, "refs.typo: [knife] texture: texture \"stel\" not found, expected texture/stel.png or .dds"));
    check("refs: a model of a wheel", has_warning(&catalog, "refs.typo: [car] wheel.model: model \"whel\" not found, expected model/whel.csm"));
    check("refs: a bullet of a gun", has_warning(&catalog, "refs.typo: [gun] gun.bullet: bullet \"overrosa:ak48_bullet\" not found, did you mean \"overrosa:ak47_bullet\"?"));
    check("refs: an item that another goes into",
          has_warning(&catalog, "refs.typo: [gun] fits_in: item \"launcher\" not found, expected a section [launcher] with type=item"));
    host_catalog_free(&catalog);

    /* The build leaves out a bad record and tells it, so the check of the names does not see it. */
    disk_clear();
    ini("refs.bad", "required=true\n");
    disk_text("mods/refs.bad/content/all.ini", "[stone]\ntype=item\nmass=0\nsize=1,1,1\ntexture=stel\n");
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    host_refs_check(&catalog);
    check("refs: a bad record is an issue of the catalog", catalog.mod_count == 1 && catalog.warning_count == 0 &&
                                                               has_issue(&catalog, "refs.bad: content/all.ini:3: [stone] mass: invalid value \"0\""));
    host_catalog_free(&catalog);

    disk_clear();
    ini("refs.run", "required=true\n");
    disk_text("mods/refs.run/content/all.ini", "[run]\ntype=mission\ntitle=A\ndescription=B\ncondition=mission.overrosa:transaction.complete\n"
                                              "[go]\ntype=action\naction=start_mission\nmission=run, rum\ncondition=mission.ran.active\n");
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    host_refs_check(&catalog);
    check("refs: the missions", catalog.warning_count == 2 && has_warning(&catalog, "refs.run: [go] mission: mission \"rum\" not found, did you mean \"run\"?") &&
                                    has_warning(&catalog, "refs.run: [go] condition: mission \"ran\" not found, did you mean \"run\"?"));
    host_catalog_free(&catalog);

    disk_clear();
    ini("refs.key", "required=true\n");
    disk_text("mods/refs.key/content/all.ini", "[siren]\ntype=input\nkey=H\npress_action=tell\n[horn]\ntype=input\npress_action=tel\n"
                                              "[tell]\ntype=action\naction=message\nmessage={input.siren} {input.refs.key:horn} {input.sirn}\n");
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    host_refs_check(&catalog);
    check("refs: the inputs", catalog.warning_count == 2 && has_warning(&catalog, "refs.key: [tell] message: input \"sirn\" not found, did you mean \"siren\"?") &&
                                  has_warning(&catalog, "refs.key: [horn] press_action: action \"tel\" not found, did you mean \"tell\"?"));
    host_catalog_free(&catalog);

    disk_clear();
    ini("refs.car", "required=true\n");
    disk_text("mods/refs.car/content/all.ini", "[patrol]\ntype=vehicle\nparent=overrosa:town\nstate.siren=off\nlight.red.condition=state.siren\n"
                                              "light.blue.condition=state.brake\nlight.blue.pattern=1,0\nlight.blue.pattern_step=100ms\n"
                                              "[go]\ntype=action\naction=set_state\nstate=siran\n"
                                              "[taxi]\ntype=vehicle\nparent=overrosa:town\nstate.sign=on\nlight.top.condition=state.sing\n");
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits, NULL, 0);
    host_refs_check(&catalog);
    check("refs: the states", catalog.warning_count == 2 && has_issue(&catalog, "[taxi] light.top.condition: state \"sing\" not found, did you mean \"sign\"?") &&
                                  has_warning(&catalog, "refs.car: [go] state: state \"siran\" not found, did you mean \"siren\"?"));
    check("refs: a light that flashes too fast", has_warning(&catalog, "refs.car: [patrol] light.blue.pattern: 5 flashes per second, more than 3 can cause seizures"));
    for (int i = 0; catalog.warning_count != 2 && i < catalog.warning_count; i++)
        printf("  %s\n", catalog.warnings[i]);
    host_catalog_free(&catalog);
}

int main(void)
{
    test_mod_api();
    test_scan();
    test_needs();
    test_limits();
    test_content();
    test_items();
    test_content_files();
    test_refs();
    test_offer_roundtrip();
    test_info();
    test_server_info();
    test_escape();
    test_overrides();
    test_options();
    test_unsafe();
    test_library();
    disk_clear();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
