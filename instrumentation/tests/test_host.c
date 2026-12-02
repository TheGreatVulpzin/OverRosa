/* Tests of the host catalog and the offer writer, on a fake disk. The offers that the writer makes
 * go through offer_parse, the reader of the client, so the two sides stay in step. It needs no game
 * file and no window. Exit code 0 means that every check passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/host/host_catalog.h"
#include "../../src/host/host_offer.h"
#include "../../src/common/sha256.h"

static int checks, failures;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", name);
    }
}

/* ---- the fake disk ---- */

enum { MAX_FILES = 64 };

static char file_path[MAX_FILES][192];
static unsigned char *file_data[MAX_FILES];
static size_t file_size[MAX_FILES];
static int file_total;

static void disk_clear(void)
{
    int i;

    for (i = 0; i < file_total; i++)
        free(file_data[i]);
    file_total = 0;
}

static void disk_add(const char *path, const void *data, size_t size)
{
    strcpy(file_path[file_total], path);
    file_data[file_total] = malloc(size + 1);
    memcpy(file_data[file_total], data, size);
    file_size[file_total] = size;
    file_total++;
}

static void disk_text(const char *path, const char *text)
{
    disk_add(path, text, strlen(text));
}

/* A file of "size" bytes that starts with a header. */
static void disk_file(const char *path, const void *header, size_t header_size, size_t size)
{
    unsigned char *data = calloc(1, size + 1);

    memcpy(data, header, header_size);
    disk_add(path, data, size);
    free(data);
}

static const unsigned char png_header[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
static const unsigned char wav_header[12] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E'};

static void disk_list(void *context, const char *folder, void (*visit)(void *, const char *, int), void *user)
{
    size_t length = strlen(folder);
    char seen[MAX_FILES][64];
    int seen_count = 0, i, k;

    (void)context;
    for (i = 0; i < file_total; i++) {
        const char *rest, *slash;
        char name[64];
        int is_folder, duplicate = 0;

        if (strncmp(file_path[i], folder, length) != 0 || file_path[i][length] != '/')
            continue;
        rest = file_path[i] + length + 1;
        slash = strchr(rest, '/');
        is_folder = slash != NULL;
        snprintf(name, sizeof name, "%.*s", is_folder ? (int)(slash - rest) : (int)strlen(rest), rest);
        for (k = 0; k < seen_count; k++)
            if (strcmp(seen[k], name) == 0)
                duplicate = 1;
        if (duplicate)
            continue;
        strcpy(seen[seen_count++], name);
        visit(user, name, is_folder);
    }
}

static unsigned char *disk_read(void *context, const char *path, size_t max, size_t *size)
{
    int i;

    (void)context;
    for (i = 0; i < file_total; i++)
        if (strcmp(file_path[i], path) == 0) {
            unsigned char *copy;

            if (file_size[i] > max)
                return NULL;
            copy = malloc(file_size[i] + 1);
            memcpy(copy, file_data[i], file_size[i]);
            *size = file_size[i];
            return copy;
        }
    return NULL;
}

static const HostFs fake_fs = {NULL, disk_list, disk_read};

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
    snprintf(text, sizeof text, "id=%s\nname=Mod %s\nversion=1.0.0\nmin_api=1\n%s", folder, folder, extra);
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
    disk_text("mods/good/files.txt", "not read");
    /* a good world mod */
    ini("world", "required=1\n");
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
    disk_text("mods/mismatch/mod.ini", "id=other\nname=X\nversion=1\nmin_api=1\n");
    disk_file("mods/mismatch/texture/a.png", png_header, 8, 50);
    /* no manifest */
    disk_file("mods/nomanifest/texture/a.png", png_header, 8, 50);
    /* too new */
    disk_text("mods/future/mod.ini", "id=future\nname=F\nversion=1\nmin_api=2\n");
    disk_file("mods/future/texture/a.png", png_header, 8, 50);
    /* nothing in a slot */
    ini("empty", "");
    disk_text("mods/empty/notes.txt", "x");
    /* not a mod folder name */
    disk_file("mods/bad..name/texture/a.png", png_header, 8, 50);
    /* a file that is not a mod */
    disk_text("mods/loose.txt", "x");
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
    count = host_catalog_scan(&catalog, &fake_fs, "mods", &limits);
    check("scan: two mods are good", count == 2);
    check("scan: order is by name", count == 2 && strcmp(catalog.mods[0].id, "good") == 0 &&
                                        strcmp(catalog.mods[1].id, "world") == 0);
    check("scan: good has 3 files", catalog.mods[0].file_count == 3);
    check("scan: good is cosmetic", catalog.mods[0].sim == 0 && catalog.mods[0].required == 0);
    check("scan: world is sim and required", catalog.mods[1].sim == 1 && catalog.mods[1].required == 1);
    check("scan: name is read", strcmp(catalog.mods[0].name, "Mod good") == 0);
    check("scan: bytes are counted", catalog.mods[0].bytes == 600 && catalog.bytes == 601);
    sha256_buffer("x", 1, hash);
    file = host_catalog_find(&catalog, hash, &mod);
    check("find: world file by hash", file != NULL && mod != NULL && strcmp(file->path, "data/city.sbc") == 0);
    check("find: the mod of the file", mod != NULL && strcmp(mod->id, "world") == 0);
    check("find: unknown hash", host_catalog_find(&catalog, "00", NULL) == NULL);
    check("issue: readme ignored", has_issue(&catalog, "readme.txt"));
    check("issue: not required", has_issue(&catalog, "world_soft") && has_issue(&catalog, "required=1"));
    check("issue: bad type", has_issue(&catalog, "badtype"));
    check("issue: scripts", has_issue(&catalog, "scripts"));
    check("issue: mismatch", has_issue(&catalog, "mismatch"));
    check("issue: no manifest", has_issue(&catalog, "nomanifest"));
    check("issue: future", has_issue(&catalog, "newer API"));
    check("issue: empty", has_issue(&catalog, "no file in a slot"));
    check("issue: bad folder name", has_issue(&catalog, "bad..name"));
    for (i = 0; i < catalog.issue_count; i++)
        if (strstr(catalog.issues[i], "files.txt") != NULL)
            check("files.txt is not an issue", 0);
    host_catalog_free(&catalog);
    check("free: empty", catalog.mod_count == 0);

    /* an empty root and a missing root */
    check("scan: missing root", host_catalog_scan(&catalog, &fake_fs, "nothing", &limits) == 0);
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
    check("limit: file", host_catalog_scan(&catalog, &fake_fs, "mods", &limits) == 0);
    check("limit: file issue", has_issue(&catalog, "file limit"));
    host_catalog_free(&catalog);
    limits.file = 1000;
    check("limit: file at the limit", host_catalog_scan(&catalog, &fake_fs, "mods", &limits) == 1);
    host_catalog_free(&catalog);

    /* a mod above the mod limit, and all mods above the total */
    disk_clear();
    ini("a", "");
    disk_file("mods/a/texture/a.png", png_header, 8, 600);
    disk_file("mods/a/texture/b.png", png_header, 8, 600);
    limits = offer_default_limits();
    limits.mod = 1000;
    check("limit: mod", host_catalog_scan(&catalog, &fake_fs, "mods", &limits) == 0);
    host_catalog_free(&catalog);
    disk_clear();
    ini("a", "");
    ini("b", "");
    disk_file("mods/a/texture/a.png", png_header, 8, 600);
    disk_file("mods/b/texture/a.png", png_header, 8, 600);
    limits = offer_default_limits();
    limits.total = 1000;
    check("limit: total keeps the first mod", host_catalog_scan(&catalog, &fake_fs, "mods", &limits) == 1 &&
                                                  strcmp(catalog.mods[0].id, "a") == 0);
    host_catalog_free(&catalog);

    /* nine mods: the ninth is left out */
    disk_clear();
    for (i = 0; i < 9; i++) {
        char id[8];

        snprintf(id, sizeof id, "m%d", i);
        ini(id, "");
        snprintf(path, sizeof path, "mods/%s/texture/a.png", id);
        disk_file(path, png_header, 8, 20);
    }
    limits = offer_default_limits();
    check("limit: 8 mods", host_catalog_scan(&catalog, &fake_fs, "mods", &limits) == 8);
    check("limit: 9th issue", has_issue(&catalog, "more mods"));
    host_catalog_free(&catalog);

    /* more files than the offer allows in one mod */
    disk_clear();
    ini("a", "");
    for (i = 0; i < 70; i++)
        if (file_total < MAX_FILES - 1) {
            snprintf(path, sizeof path, "mods/a/texture/t%d.png", i);
            disk_file(path, png_header, 8, 10);
        }
    check("limit: many files inside the offer limit", host_catalog_scan(&catalog, &fake_fs, "mods", &limits) == 1 &&
                                                       catalog.mods[0].file_count == file_total - 1);
    host_catalog_free(&catalog);
}

static void test_content(void)
{
    check("content: png", host_content_ok("texture/a.png", png_header, 8));
    check("content: png short", !host_content_ok("texture/a.png", png_header, 7));
    check("content: wav", host_content_ok("sound/a.wav", wav_header, 12));
    check("content: wav not wave", !host_content_ok("sound/a.wav", (const unsigned char *)"RIFF0000AVI ", 12));
    check("content: csm", host_content_ok("model/a.csm", (const unsigned char *)"CSMo", 4));
    check("content: csm other", !host_content_ok("model/a.csm", (const unsigned char *)"CSMx", 4));
    check("content: map file", host_content_ok("data/city.sbc", (const unsigned char *)"x", 1));
    check("content: empty", !host_content_ok("data/city.sbc", (const unsigned char *)"x", 0));
    check("content: no slot", !host_content_ok("shader/a.png", png_header, 8));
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
    host_catalog_scan(&catalog, &fake_fs, "mods", &limits);

    memset(&offer, 0, sizeof offer);
    text = host_offer_write(&catalog, all, 2, OFFER_STATUS_OK, NULL, plugins, 2, &length);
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
        offer_free(&offer);
    }
    free(text);

    /* the order of the list is the order of the layers */
    text = host_offer_write(&catalog, reversed, 2, OFFER_STATUS_OK, NULL, NULL, 0, &length);
    error = text != NULL ? offer_parse(text, length, &limits, &offer) : OFFER_ERR_MEMORY;
    check("offer: reversed order", error == OFFER_ERR_NONE && strcmp(offer.mods[0].id, "world") == 0);
    if (error == OFFER_ERR_NONE)
        offer_free(&offer);
    free(text);

    /* a client with a lower file limit refuses the same offer: the writer does not know the client */
    text = host_offer_write(&catalog, all, 2, OFFER_STATUS_OK, NULL, NULL, 0, &length);
    limits.file = 250;
    error = text != NULL ? offer_parse(text, length, &limits, &offer) : OFFER_ERR_NONE;
    check("offer: client too small", error == OFFER_ERR_LIMIT);
    free(text);
    limits = offer_default_limits();

    /* none and incompatible */
    text = host_offer_write(&catalog, NULL, 0, OFFER_STATUS_NONE, NULL, NULL, 0, &length);
    error = text != NULL ? offer_parse(text, length, &limits, &offer) : OFFER_ERR_MEMORY;
    check("offer: none", error == OFFER_ERR_NONE && offer.status == OFFER_STATUS_NONE && offer.mod_count == 0);
    if (error == OFFER_ERR_NONE)
        offer_free(&offer);
    free(text);
    text = host_offer_write(&catalog, NULL, 0, OFFER_STATUS_INCOMPATIBLE, "Needs a \"bigger\" client", NULL, 0, &length);
    error = text != NULL ? offer_parse(text, length, &limits, &offer) : OFFER_ERR_MEMORY;
    check("offer: incompatible", error == OFFER_ERR_NONE && offer.status == OFFER_STATUS_INCOMPATIBLE &&
                                     strcmp(offer.reason, "Needs a \"bigger\" client") == 0);
    if (error == OFFER_ERR_NONE)
        offer_free(&offer);
    free(text);

    /* combinations that the writer refuses */
    check("offer: ok with no mod", host_offer_write(&catalog, NULL, 0, OFFER_STATUS_OK, NULL, NULL, 0, &length) == NULL);
    check("offer: none with a mod", host_offer_write(&catalog, all, 1, OFFER_STATUS_NONE, NULL, NULL, 0, &length) == NULL);
    check("offer: incompatible with no reason",
          host_offer_write(&catalog, NULL, 0, OFFER_STATUS_INCOMPATIBLE, "", NULL, 0, &length) == NULL);
    reversed[0] = 5;
    check("offer: index out of the catalog", host_offer_write(&catalog, reversed, 1, OFFER_STATUS_OK, NULL, NULL, 0, &length) == NULL);
    check("offer: too many mods", host_offer_write(&catalog, all, OFFER_MAX_MODS + 1, OFFER_STATUS_OK, NULL, NULL, 0, &length) == NULL);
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

int main(void)
{
    test_scan();
    test_limits();
    test_content();
    test_offer_roundtrip();
    test_escape();
    disk_clear();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
