/* Tests of the code that checks what a server sends: SHA-256 and the reader of an offer.
 * It links only src/common/sha256.c, name_rules.c, asset_slots.c and offer.c, so it needs no game
 * file and no window. Exit code 0 means that every check passed. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/content_limits.h"
#include "../../src/common/offer.h"
#include "../../src/common/sha256.h"

static int failures;
static int checks;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", name);
    }
}

static void check_error(const char *name, OfferError expected, OfferError got)
{
    char label[160];

    snprintf(label, sizeof label, "%s (expected %s, got %s)", name, offer_error_text(expected), offer_error_text(got));
    check(label, expected == got);
}

/* ---- SHA-256 ---- */

static void sha_vector(const char *name, const char *text, const char *expected)
{
    char hex[65];

    sha256_buffer(text, strlen(text), hex);
    check(name, strcmp(hex, expected) == 0);
}

static void test_sha256(void)
{
    static const char *a_million_digest = "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0";
    Sha256 hash;
    uint8_t digest[32];
    char hex[65];
    char *big;
    size_t i;

    sha_vector("sha256 empty", "", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    sha_vector("sha256 abc", "abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    sha_vector("sha256 two blocks", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
               "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    big = malloc(1000000);
    check("sha256 memory", big != NULL);
    if (big != NULL) {
        memset(big, 'a', 1000000);
        sha256_buffer(big, 1000000, hex);
        check("sha256 a million a", strcmp(hex, a_million_digest) == 0);
        /* The same data in odd pieces gives the same hash. */
        sha256_start(&hash);
        for (i = 0; i < 1000000;) {
            size_t piece = 1 + (i * 7) % 130;

            if (piece > 1000000 - i)
                piece = 1000000 - i;
            sha256_add(&hash, big + i, piece);
            i += piece;
        }
        sha256_finish(&hash, digest);
        sha256_hex(digest, hex);
        check("sha256 pieces", strcmp(hex, a_million_digest) == 0);
        free(big);
    }
}

/* ---- the offer ---- */

#define H1 "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define H2 "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"

static const char good_offer[] =
    "{\"api\":1,\"status\":\"ok\",\"extra\":{\"deep\":[1,2,{\"x\":null}],\"flag\":true},"
    "\"plugins\":[{\"id\":\"sv.bans\",\"name\":\"Bans\",\"version\":\"0.1.0\",\"capabilities\":[\"read\"]}],"
    "\"mods\":["
    "{\"id\":\"example.guns\",\"name\":\"Better guns\",\"version\":\"1.0.0\",\"required\":false,\"sim\":false,"
    "\"files\":[{\"path\":\"model/item_ak47.csm\",\"sha256\":\"" H1 "\",\"size\":40213,"
    "\"urls\":[\"https://github.com/example/mods/releases/download/v1/ak47.csm\"]},"
    "{\"path\":\"texture/gen_half_brown.png\",\"sha256\":\"" H2 "\",\"size\":512}]},"
    "{\"id\":\"example.small-city\",\"name\":\"Small \\u00c7ity\",\"version\":\"0.3.0\",\"required\":true,\"sim\":true,"
    "\"files\":[{\"path\":\"data/city.sbc\",\"sha256\":\"" H1 "\",\"size\":4096}]}"
    "]}";

static OfferError parse_text(const char *text, const OfferLimits *limits)
{
    Offer offer;
    OfferError error = offer_parse(text, strlen(text), limits, &offer);

    offer_free(&offer);
    return error;
}

static OfferError parse_default(const char *text)
{
    OfferLimits limits = offer_default_limits();

    return parse_text(text, &limits);
}

/* An offer with one mod and one file, with the given pieces. */
static OfferError one_file(const char *mod_flags, const char *file_text)
{
    char text[2048];

    snprintf(text, sizeof text,
             "{\"api\":1,\"status\":\"ok\",\"mods\":[{\"id\":\"m\",\"name\":\"M\",\"version\":\"1\",%s,\"files\":[%s]}]}",
             mod_flags, file_text);
    return parse_default(text);
}

static const char *plain_flags = "\"required\":false,\"sim\":false";

static void test_good_offer(void)
{
    OfferLimits limits = offer_default_limits();
    Offer offer;
    OfferError error = offer_parse(good_offer, sizeof good_offer - 1, &limits, &offer);

    check_error("good offer", OFFER_ERR_NONE, error);
    if (error != OFFER_ERR_NONE)
        return;
    check("good offer status", offer.status == OFFER_STATUS_OK && offer.api == 1);
    check("good offer mods", offer.mod_count == 2 && strcmp(offer.mods[0].id, "example.guns") == 0);
    check("good offer files", offer.mods[0].file_count == 2 && offer.mods[1].file_count == 1);
    check("good offer file", strcmp(offer.mods[0].files[0].path, "model/item_ak47.csm") == 0 &&
                             offer.mods[0].files[0].size == 40213 && strcmp(offer.mods[0].files[0].sha256, H1) == 0);
    check("good offer url", offer.mods[0].files[0].url_count == 1 &&
                            strncmp(offer.mods[0].files[0].urls[0], "https://github.com/", 19) == 0);
    check("good offer plugin", offer.plugin_count == 1 && strcmp(offer.plugins[0].id, "sv.bans") == 0);
    check("good offer flags", !offer.mods[0].required && offer.mods[1].required && offer.mods[1].sim);
    check("good offer utf8", strcmp(offer.mods[1].name, "Small \xc3\x87ity") == 0);
    offer_free(&offer);
    check("free twice", (offer_free(&offer), 1));
    check_error("status none", OFFER_ERR_NONE, parse_default("{\"api\":1,\"status\":\"none\"}"));
    check_error("status incompatible", OFFER_ERR_NONE,
                parse_default("{\"api\":1,\"status\":\"incompatible\",\"reason\":\"needs maps\"}"));
    check_error("lower api", OFFER_ERR_NONE, parse_default("{\"api\":1,\"status\":\"none\"}"));
}

static void test_bad_shape(void)
{
    char *big;

    check_error("empty", OFFER_ERR_SIZE, parse_default(""));
    big = malloc(OFFER_MAX_BYTES + 2);
    if (big != NULL) {
        memset(big, ' ', OFFER_MAX_BYTES + 1);
        big[OFFER_MAX_BYTES + 1] = 0;
        check_error("over the size limit", OFFER_ERR_SIZE, parse_default(big));
        free(big);
    }
    check_error("open brace", OFFER_ERR_SYNTAX, parse_default("{"));
    check_error("not an object", OFFER_ERR_SYNTAX, parse_default("[1,2]"));
    check_error("trailing text", OFFER_ERR_SYNTAX, parse_default("{\"api\":1,\"status\":\"none\"} x"));
    check_error("missing status", OFFER_ERR_FIELD, parse_default("{\"api\":1}"));
    check_error("missing api", OFFER_ERR_FIELD, parse_default("{\"status\":\"none\"}"));
    check_error("api five", OFFER_ERR_API, parse_default("{\"api\":5,\"status\":\"none\"}"));
    check_error("api zero", OFFER_ERR_API, parse_default("{\"api\":0,\"status\":\"none\"}"));
    check_error("api text", OFFER_ERR_FIELD, parse_default("{\"api\":\"1\",\"status\":\"none\"}"));
    check_error("api repeated", OFFER_ERR_FIELD, parse_default("{\"api\":1,\"api\":1,\"status\":\"none\"}"));
    check_error("status unknown", OFFER_ERR_STATUS, parse_default("{\"api\":1,\"status\":\"maybe\"}"));
    check_error("ok with no mods", OFFER_ERR_STATUS, parse_default("{\"api\":1,\"status\":\"ok\",\"mods\":[]}"));
    check_error("none with mods", OFFER_ERR_STATUS,
                parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[{\"id\":\"m\",\"name\":\"M\",\"version\":\"1\","
                              "\"required\":false,\"sim\":false,\"files\":[]}]}"));
    check_error("incompatible with no reason", OFFER_ERR_STATUS, parse_default("{\"api\":1,\"status\":\"incompatible\"}"));
    check_error("float size", OFFER_ERR_FIELD,
                one_file(plain_flags, "{\"path\":\"texture/a.png\",\"sha256\":\"" H1 "\",\"size\":1.5}"));
    check_error("leading zero", OFFER_ERR_SYNTAX,
                one_file(plain_flags, "{\"path\":\"texture/a.png\",\"sha256\":\"" H1 "\",\"size\":01}"));
    check_error("control character", OFFER_ERR_SYNTAX,
                parse_default("{\"api\":1,\"status\":\"incompatible\",\"reason\":\"a\nb\"}"));
    check_error("bad utf8", OFFER_ERR_SYNTAX,
                parse_default("{\"api\":1,\"status\":\"incompatible\",\"reason\":\"a\xff\"}"));
    check_error("surrogate escape", OFFER_ERR_SYNTAX,
                parse_default("{\"api\":1,\"status\":\"incompatible\",\"reason\":\"\\ud800\"}"));
    check_error("unknown escape", OFFER_ERR_SYNTAX,
                parse_default("{\"api\":1,\"status\":\"incompatible\",\"reason\":\"\\q\"}"));
    check_error("nul escape", OFFER_ERR_SYNTAX,
                parse_default("{\"api\":1,\"status\":\"incompatible\",\"reason\":\"\\u0000\"}"));
}

static void test_depth_and_length(void)
{
    char *text = malloc(OFFER_MAX_BYTES);
    size_t i, n = 5000;

    if (text == NULL)
        return;
    strcpy(text, "{\"api\":1,\"status\":\"none\",\"x\":");
    i = strlen(text);
    memset(text + i, '[', n);
    i += n;
    memset(text + i, ']', n);
    i += n;
    text[i++] = '}';
    text[i] = 0;
    check_error("nesting bomb", OFFER_ERR_DEPTH, parse_default(text));
    strcpy(text, "{\"api\":1,\"status\":\"incompatible\",\"reason\":\"");
    i = strlen(text);
    memset(text + i, 'a', 200);
    strcpy(text + i + 200, "\"}");
    check_error("reason too long", OFFER_ERR_FIELD, parse_default(text));
    free(text);
}

static void test_mods(void)
{
    OfferLimits small = offer_default_limits();
    static char text[OFFER_MAX_MODS * 256 + 256];
    char one[256];
    int i;

    /* One mod more than the limit. */
    strcpy(text, "{\"api\":1,\"status\":\"ok\",\"mods\":[");
    for (i = 0; i < OFFER_MAX_MODS + 1; i++) {
        snprintf(one, sizeof one, "%s{\"id\":\"m%d\",\"name\":\"M\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":[]}",
                 i ? "," : "", i);
        strcat(text, one);
    }
    strcat(text, "]}");
    check_error("one mod over the limit", OFFER_ERR_LIMIT, parse_default(text));
    check_error("same mod id twice", OFFER_ERR_DUPLICATE,
                parse_default("{\"api\":1,\"status\":\"ok\",\"mods\":["
                              "{\"id\":\"m\",\"name\":\"M\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":[]},"
                              "{\"id\":\"m\",\"name\":\"M\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":[]}]}"));
    check_error("bad mod id", OFFER_ERR_FIELD,
                parse_default("{\"api\":1,\"status\":\"ok\",\"mods\":["
                              "{\"id\":\"../m\",\"name\":\"M\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":[]}]}"));
    check_error("empty mod name", OFFER_ERR_FIELD,
                parse_default("{\"api\":1,\"status\":\"ok\",\"mods\":["
                              "{\"id\":\"m\",\"name\":\"\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":[]}]}"));
    check_error("mod field missing", OFFER_ERR_FIELD,
                parse_default("{\"api\":1,\"status\":\"ok\",\"mods\":["
                              "{\"id\":\"m\",\"name\":\"M\",\"version\":\"1\",\"required\":false,\"files\":[]}]}"));
    check_error("mod field repeated", OFFER_ERR_FIELD,
                parse_default("{\"api\":1,\"status\":\"ok\",\"mods\":["
                              "{\"id\":\"m\",\"id\":\"n\",\"name\":\"M\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":[]}]}"));
    /* The size limits: one file, one mod and all mods. */
    small.file = 100;
    small.mod = 150;
    small.total = 200;
    check_error("file over the limit", OFFER_ERR_LIMIT,
                parse_text("{\"api\":1,\"status\":\"ok\",\"mods\":[{\"id\":\"m\",\"name\":\"M\",\"version\":\"1\","
                           "\"required\":false,\"sim\":false,\"files\":[{\"path\":\"texture/a.png\",\"sha256\":\"" H1
                           "\",\"size\":101}]}]}",
                           &small));
    check_error("mod over the limit", OFFER_ERR_LIMIT,
                parse_text("{\"api\":1,\"status\":\"ok\",\"mods\":[{\"id\":\"m\",\"name\":\"M\",\"version\":\"1\","
                           "\"required\":false,\"sim\":false,\"files\":[{\"path\":\"texture/a.png\",\"sha256\":\"" H1
                           "\",\"size\":100},{\"path\":\"texture/b.png\",\"sha256\":\"" H2 "\",\"size\":60}]}]}",
                           &small));
    check_error("all mods over the limit", OFFER_ERR_LIMIT,
                parse_text("{\"api\":1,\"status\":\"ok\",\"mods\":["
                           "{\"id\":\"a\",\"name\":\"A\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":["
                           "{\"path\":\"texture/a.png\",\"sha256\":\"" H1 "\",\"size\":100}]},"
                           "{\"id\":\"b\",\"name\":\"B\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":["
                           "{\"path\":\"texture/a.png\",\"sha256\":\"" H1 "\",\"size\":100}]},"
                           "{\"id\":\"c\",\"name\":\"C\",\"version\":\"1\",\"required\":false,\"sim\":false,\"files\":["
                           "{\"path\":\"texture/a.png\",\"sha256\":\"" H1 "\",\"size\":10}]}]}",
                           &small));
}

static void test_files(void)
{
    check_error("path with dots", OFFER_ERR_PATH,
                one_file(plain_flags, "{\"path\":\"texture/../a.png\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("path of a shader", OFFER_ERR_PATH,
                one_file(plain_flags, "{\"path\":\"shader/main.glvs\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("path in a subfolder", OFFER_ERR_PATH,
                one_file(plain_flags, "{\"path\":\"texture/a/b.png\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("path with a backslash", OFFER_ERR_PATH,
                one_file(plain_flags, "{\"path\":\"texture\\\\a.png\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("path with a stream name", OFFER_ERR_PATH,
                one_file(plain_flags, "{\"path\":\"texture/a.png:x\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("path of a device", OFFER_ERR_PATH,
                one_file(plain_flags, "{\"path\":\"texture/nul.png\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("path with a bad extension", OFFER_ERR_PATH,
                one_file(plain_flags, "{\"path\":\"texture/a.exe\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("path of a drive", OFFER_ERR_PATH,
                one_file(plain_flags, "{\"path\":\"C:/texture/a.png\",\"sha256\":\"" H1 "\",\"size\":1}"));
    {
        char file[512];
        char name[260];

        memset(name, 'a', 200);
        strcpy(name + 200, ".png");
        snprintf(file, sizeof file, "{\"path\":\"texture/%s\",\"sha256\":\"" H1 "\",\"size\":1}", name);
        check_error("path too long", OFFER_ERR_PATH, one_file(plain_flags, file));
    }
    check_error("hash upper case", OFFER_ERR_HASH,
                one_file(plain_flags, "{\"path\":\"texture/a.png\",\"sha256\":\"0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":1}"));
    check_error("hash short", OFFER_ERR_HASH, one_file(plain_flags, "{\"path\":\"texture/a.png\",\"sha256\":\"abc\",\"size\":1}"));
    check_error("hash not hex", OFFER_ERR_HASH,
                one_file(plain_flags, "{\"path\":\"texture/a.png\",\"sha256\":\"zz23456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"size\":1}"));
    check_error("file field missing", OFFER_ERR_FIELD, one_file(plain_flags, "{\"path\":\"texture/a.png\",\"size\":1}"));
    check_error("file field repeated", OFFER_ERR_FIELD,
                one_file(plain_flags, "{\"path\":\"texture/a.png\",\"path\":\"texture/b.png\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("same path twice", OFFER_ERR_DUPLICATE,
                one_file(plain_flags, "{\"path\":\"texture/a.png\",\"sha256\":\"" H1 "\",\"size\":1},"
                                      "{\"path\":\"texture/a.png\",\"sha256\":\"" H2 "\",\"size\":2}"));
    check_error("world file in a mod that is not required", OFFER_ERR_WORLD,
                one_file(plain_flags, "{\"path\":\"data/city.sbc\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("world file in a mod that is not sim", OFFER_ERR_WORLD,
                one_file("\"required\":true,\"sim\":false", "{\"path\":\"data/block/x.sbl\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("world file in a required sim mod", OFFER_ERR_NONE,
                one_file("\"required\":true,\"sim\":true", "{\"path\":\"data/building/x.sbb\",\"sha256\":\"" H1 "\",\"size\":1}"));
    check_error("material picture is not a world file", OFFER_ERR_NONE,
                one_file(plain_flags, "{\"path\":\"data/texture/x.png\",\"sha256\":\"" H1 "\",\"size\":1}"));
}

static void test_urls(void)
{
    static const char *const bad[] = {
        "http://github.com/a.png", "https://127.0.0.1/a.png", "https://localhost/a.png", "https://a.localhost/a.png",
        "https://user:pass@github.com/a.png", "https://github.com/a.png#x", "https://[::1]/a.png", "https://github.com@evil.com/a.png",
        "https://github.com/a b.png", "https://", "ftp://github.com/a.png", "HTTPS://github.com/a.png", "https://10.0.0.1:8080/a.png"};
    char file[1024];
    size_t i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        char label[96];

        snprintf(file, sizeof file, "{\"path\":\"texture/a.png\",\"sha256\":\"" H1 "\",\"size\":1,\"urls\":[\"%s\"]}", bad[i]);
        snprintf(label, sizeof label, "url refused: %s", bad[i]);
        check_error(label, OFFER_ERR_URL, one_file(plain_flags, file));
    }
    check_error("five addresses", OFFER_ERR_LIMIT,
                one_file(plain_flags, "{\"path\":\"texture/a.png\",\"sha256\":\"" H1 "\",\"size\":1,\"urls\":["
                                      "\"https://a.example/1\",\"https://a.example/2\",\"https://a.example/3\","
                                      "\"https://a.example/4\",\"https://a.example/5\"]}"));
    check_error("four addresses", OFFER_ERR_NONE,
                one_file(plain_flags, "{\"path\":\"texture/a.png\",\"sha256\":\"" H1 "\",\"size\":1,\"urls\":["
                                      "\"https://a.example/1\",\"https://a.example/2\",\"https://a.example/3\","
                                      "\"https://release-assets.githubusercontent.com/4?sig=a\"]}"));
}

/* ---- a mutation run: no crash, no leak that the tools show, whatever the bytes ---- */

/* The message of the day and the image of the server (the consent screen). */
/* The records file of an offer: {"sha256", "size"}, one time, and only with mods. */
static void test_records(void)
{
    static const char *const hash = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    static const char *const head = "{\"api\":4,\"status\":\"ok\",\"mods\":[{\"id\":\"a\",\"name\":\"A\",\"version\":\"1\",\"required\":true,\"sim\":true,\"files\":[]}],";
    OfferLimits limits = offer_default_limits();
    char text[900];
    Offer offer;

    snprintf(text, sizeof text, "%s\"records\":{\"sha256\":\"%s\",\"size\":300,\"later\":[1]}}", head, hash);
    check_error("records: good, and the mod has no file of its own", OFFER_ERR_NONE, offer_parse(text, strlen(text), &limits, &offer));
    check("records: the values", offer.records.size == 300 && strcmp(offer.records.sha256, hash) == 0 && strcmp(offer.records.path, "records.ini") == 0 &&
                                     offer.records.url_count == 0);
    offer_free(&offer);
    check("records: free clears them", offer.records.size == 0);
    snprintf(text, sizeof text, "%s\"x\":1}", head);
    check("records: an offer can have none", offer_parse(text, strlen(text), &limits, &offer) == OFFER_ERR_NONE && offer.records.size == 0);
    offer_free(&offer);
    snprintf(text, sizeof text, "%s\"records\":{\"sha256\":\"%s\",\"size\":%d}}", head, hash, CONTENT_RECORDS_MAX_BYTES);
    check_error("records: the largest size", OFFER_ERR_NONE, parse_default(text));
    snprintf(text, sizeof text, "%s\"records\":{\"sha256\":\"%s\",\"size\":%d}}", head, hash, CONTENT_RECORDS_MAX_BYTES + 1);
    check("records: one byte above the limit", parse_default(text) != OFFER_ERR_NONE);
    snprintf(text, sizeof text, "%s\"records\":{\"sha256\":\"%s\",\"size\":0}}", head, hash);
    check("records: size 0", parse_default(text) != OFFER_ERR_NONE);
    snprintf(text, sizeof text, "%s\"records\":{\"sha256\":\"../x\",\"size\":3}}", head);
    check("records: a wrong hash", parse_default(text) == OFFER_ERR_HASH);
    snprintf(text, sizeof text, "%s\"records\":{\"sha256\":\"%s\",\"size\":3},\"records\":{\"sha256\":\"%s\",\"size\":3}}", head, hash, hash);
    check("records: twice", parse_default(text) == OFFER_ERR_FIELD);
    snprintf(text, sizeof text, "{\"api\":4,\"status\":\"none\",\"mods\":[],\"records\":{\"sha256\":\"%s\",\"size\":3}}", hash);
    check("records: not in an offer with no mods", parse_default(text) != OFFER_ERR_NONE);
}

static void test_motd_and_icon(void)
{
    Offer offer;
    OfferLimits limits = offer_default_limits();
    char text[1200], motd[400], hash[65];
    int i;
    const char *prefix = "{\"api\":1,\"status\":\"none\",\"mods\":[],";

    memset(hash, 'a', 64);
    hash[64] = 0;

    snprintf(text, sizeof text, "%s\"motd\":\"Welcome \\u00e9 to the server\",\"icon\":{\"sha256\":\"%s\",\"size\":2048}}", prefix, hash);
    check_error("motd and icon: good", OFFER_ERR_NONE, offer_parse(text, strlen(text), &limits, &offer));
    check("motd and icon: the values", strcmp(offer.motd, "Welcome \xc3\xa9 to the server") == 0 && offer.has_icon &&
                                           strcmp(offer.icon_sha256, hash) == 0 && offer.icon_size == 2048);
    offer_free(&offer);
    check("motd and icon: free clears them", offer.motd[0] == 0 && !offer.has_icon);

    check_error("motd: absent is fine", OFFER_ERR_NONE, parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[]}"));
    {
        static const char plain[] = "{\"api\":1,\"status\":\"none\",\"mods\":[]}";
        OfferError e = offer_parse(plain, strlen(plain), &limits, &offer);

        check("motd: absent gives an empty text and no icon", e == OFFER_ERR_NONE && offer.motd[0] == 0 && !offer.has_icon);
        offer_free(&offer);
    }

    /* 256 characters fit, 257 do not */
    memset(motd, 'm', 256);
    motd[256] = 0;
    snprintf(text, sizeof text, "%s\"motd\":\"%s\"}", prefix, motd);
    check_error("motd: 256 characters", OFFER_ERR_NONE, parse_default(text));
    memset(motd, 'm', 257);
    motd[257] = 0;
    snprintf(text, sizeof text, "%s\"motd\":\"%s\"}", prefix, motd);
    check("motd: 257 characters are refused", parse_default(text) != OFFER_ERR_NONE);

    check("motd: a number", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"motd\":5}") != OFFER_ERR_NONE);
    check("motd: twice", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"motd\":\"a\",\"motd\":\"b\"}") != OFFER_ERR_NONE);
    check("motd: a raw control character", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"motd\":\"a\x01z\"}") != OFFER_ERR_NONE);
    check("motd: bad UTF-8", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"motd\":\"a\xff\"}") != OFFER_ERR_NONE);
    check("motd: a surrogate", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"motd\":\"\\ud800\"}") != OFFER_ERR_NONE);

    /* the icon */
    snprintf(text, sizeof text, "%s\"icon\":{\"sha256\":\"%s\",\"size\":%d}}", prefix, hash, OFFER_ICON_MAX);
    check_error("icon: the largest size", OFFER_ERR_NONE, parse_default(text));
    snprintf(text, sizeof text, "%s\"icon\":{\"sha256\":\"%s\",\"size\":%d}}", prefix, hash, OFFER_ICON_MAX + 1);
    check("icon: one byte above the limit", parse_default(text) != OFFER_ERR_NONE);
    snprintf(text, sizeof text, "%s\"icon\":{\"sha256\":\"%s\",\"size\":0}}", prefix, hash);
    check("icon: size 0", parse_default(text) != OFFER_ERR_NONE);
    snprintf(text, sizeof text, "%s\"icon\":{\"size\":100}}", prefix);
    check("icon: no hash", parse_default(text) != OFFER_ERR_NONE);
    snprintf(text, sizeof text, "%s\"icon\":{\"sha256\":\"%s\"}}", prefix, hash);
    check("icon: no size", parse_default(text) != OFFER_ERR_NONE);
    snprintf(text, sizeof text, "%s\"icon\":{\"sha256\":\"%s\",\"size\":10,\"size\":10}}", prefix, hash);
    check("icon: size twice", parse_default(text) != OFFER_ERR_NONE);
    snprintf(text, sizeof text, "%s\"icon\":{\"sha256\":\"ABCD\",\"size\":10}}", prefix);
    check("icon: a bad hash", parse_default(text) != OFFER_ERR_NONE);
    snprintf(text, sizeof text, "%s\"icon\":\"%s\"}", prefix, hash);
    check("icon: a string in place of an object", parse_default(text) != OFFER_ERR_NONE);
    snprintf(text, sizeof text, "%s\"icon\":{\"sha256\":\"%s\",\"size\":10,\"urls\":[\"https://github.com/x\"],\"extra\":{\"a\":[1]}}}", prefix, hash);
    check_error("icon: fields that are not known are skipped", OFFER_ERR_NONE, parse_default(text));
    snprintf(text, sizeof text, "%s\"icon\":{\"sha256\":\"%s\",\"size\":10},\"icon\":{\"sha256\":\"%s\",\"size\":10}}", prefix, hash, hash);
    check("icon: twice", parse_default(text) != OFFER_ERR_NONE);

    /* with the mods of a good offer */
    snprintf(text, sizeof text, "{\"api\":1,\"status\":\"ok\",\"motd\":\"Hi\",\"icon\":{\"sha256\":\"%s\",\"size\":5},"
                                "\"mods\":[{\"id\":\"m\",\"name\":\"M\",\"version\":\"1\",\"required\":false,\"sim\":false,"
                                "\"files\":[{\"path\":\"texture/a.png\",\"sha256\":\"%s\",\"size\":9}]}]}", hash, hash);
    check_error("motd and icon: with a mod", OFFER_ERR_NONE, parse_default(text));

    /* changed copies: no crash */
    snprintf(text, sizeof text, "%s\"motd\":\"Hi\",\"icon\":{\"sha256\":\"%s\",\"size\":2048}}", prefix, hash);
    for (i = 0; i < 3000; i++) {
        char copy[1200];
        size_t length = strlen(text);

        memcpy(copy, text, length + 1);
        copy[(i * 7) % (int)length] = (char)(i * 31);
        if (offer_parse(copy, length, &limits, &offer) == OFFER_ERR_NONE)
            offer_free(&offer);
    }
}

/* The lines of information and the names of the players (the server tab of the consent screen). */
static void test_players_and_details(void)
{
    Offer offer;
    OfferLimits limits = offer_default_limits();
    const char *prefix = "{\"api\":1,\"status\":\"none\",\"mods\":[],";
    char text[3000], many[3000];
    int i;
    size_t at;

    snprintf(text, sizeof text, "%s\"players\":[\"Ann\",\"Bob\",\"Cy\"],\"details\":[{\"name\":\"Mode\",\"value\":\"Round\"},{\"name\":\"Map\",\"value\":\"City\"}]}", prefix);
    check_error("players and details: good", OFFER_ERR_NONE, offer_parse(text, strlen(text), &limits, &offer));
    check("players and details: the values", offer.player_count == 3 && strcmp(offer.players[1], "Bob") == 0 && offer.detail_count == 2 &&
                                                  strcmp(offer.details[0].name, "Mode") == 0 && strcmp(offer.details[1].value, "City") == 0);
    offer_free(&offer);
    check("players and details: free clears them", offer.player_count == 0 && offer.detail_count == 0);

    check_error("players: an empty list", OFFER_ERR_NONE, parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"players\":[]}"));
    check("players: not an array", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"players\":\"Ann\"}") != OFFER_ERR_NONE);
    check("players: a number in the list", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"players\":[1]}") != OFFER_ERR_NONE);
    check("players: twice", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"players\":[],\"players\":[]}") != OFFER_ERR_NONE);
    check("players: a name of 33 bytes", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"players\":[\"123456789012345678901234567890123\"]}") != OFFER_ERR_NONE);
    check_error("players: a name of 32 bytes", OFFER_ERR_NONE, parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"players\":[\"12345678901234567890123456789012\"]}"));
    check("players: bad UTF-8", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"players\":[\"a\xff\"]}") != OFFER_ERR_NONE);

    /* 32 players fit, 33 do not */
    at = (size_t)snprintf(many, sizeof many, "%s\"players\":[", prefix);
    for (i = 0; i < 33; i++)
        at += (size_t)snprintf(many + at, sizeof many - at, "%s\"p%d\"", i > 0 ? "," : "", i);
    snprintf(many + at, sizeof many - at, "]}");
    check("players: 33 are refused", parse_default(many) != OFFER_ERR_NONE);
    at = (size_t)snprintf(many, sizeof many, "%s\"players\":[", prefix);
    for (i = 0; i < 32; i++)
        at += (size_t)snprintf(many + at, sizeof many - at, "%s\"p%d\"", i > 0 ? "," : "", i);
    snprintf(many + at, sizeof many - at, "]}");
    check_error("players: 32 fit", OFFER_ERR_NONE, parse_default(many));

    check("details: not an array", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":{}}") != OFFER_ERR_NONE);
    check("details: no value", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":[{\"name\":\"a\"}]}") != OFFER_ERR_NONE);
    check("details: no name", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":[{\"value\":\"a\"}]}") != OFFER_ERR_NONE);
    check("details: an empty name", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":[{\"name\":\"\",\"value\":\"a\"}]}") != OFFER_ERR_NONE);
    check_error("details: an empty value", OFFER_ERR_NONE, parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":[{\"name\":\"a\",\"value\":\"\"}]}"));
    check("details: a name twice", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":[{\"name\":\"a\",\"name\":\"b\",\"value\":\"c\"}]}") != OFFER_ERR_NONE);
    check("details: a name of 25 bytes", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":[{\"name\":\"1234567890123456789012345\",\"value\":\"c\"}]}") != OFFER_ERR_NONE);
    check_error("details: a name of 24 bytes", OFFER_ERR_NONE, parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":[{\"name\":\"123456789012345678901234\",\"value\":\"c\"}]}"));
    check("details: a value of 49 bytes", parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":[{\"name\":\"a\",\"value\":\"1234567890123456789012345678901234567890123456789\"}]}") != OFFER_ERR_NONE);
    check_error("details: a field that is not known is skipped", OFFER_ERR_NONE, parse_default("{\"api\":1,\"status\":\"none\",\"mods\":[],\"details\":[{\"name\":\"a\",\"value\":\"b\",\"x\":[1,{\"y\":2}]}]}"));
    at = (size_t)snprintf(many, sizeof many, "%s\"details\":[", prefix);
    for (i = 0; i < 9; i++)
        at += (size_t)snprintf(many + at, sizeof many - at, "%s{\"name\":\"n%d\",\"value\":\"v\"}", i > 0 ? "," : "", i);
    snprintf(many + at, sizeof many - at, "]}");
    check("details: 9 are refused", parse_default(many) != OFFER_ERR_NONE);

    /* changed copies: no crash */
    snprintf(text, sizeof text, "%s\"players\":[\"Ann\",\"Bob\"],\"details\":[{\"name\":\"Mode\",\"value\":\"Round\"}]}", prefix);
    for (i = 0; i < 3000; i++) {
        char copy[3000];
        size_t length = strlen(text);

        memcpy(copy, text, length + 1);
        copy[(i * 11) % (int)length] = (char)(i * 29);
        if (offer_parse(copy, length, &limits, &offer) == OFFER_ERR_NONE)
            offer_free(&offer);
    }
}

static uint32_t rng_state = 2463534242u;

static uint32_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void test_mutations(void)
{
    static const char alphabet[] = {'{', '}', '[', ']', ',', ':', '"', '\\', '0', '1', '2', '3', '4', '5',
                                    '6', '7', '8', '9', 't', 'f', 'n', '-', '.'};
    OfferLimits limits = offer_default_limits();
    char text[sizeof good_offer + 64];
    size_t length = sizeof good_offer - 1;
    int round, accepted = 0;

    for (round = 0; round < 60000; round++) {
        Offer offer;
        size_t size = length, k;
        int edits = 1 + (int)(rng() % 4);

        memcpy(text, good_offer, length);
        for (k = 0; k < (size_t)edits; k++) {
            uint32_t kind = rng() % 5;
            size_t at = rng() % size;

            if (kind == 0)
                text[at] = (char)rng();
            else if (kind == 1)
                text[at] = alphabet[rng() % sizeof alphabet];
            else if (kind == 2)
                size = at > 0 ? at : 1;
            else if (kind == 3 && size + 1 < sizeof text) {
                memmove(text + at + 1, text + at, size - at);
                text[at] = (char)rng();
                size++;
            } else if (kind == 4 && size > 1) {
                memmove(text + at, text + at + 1, size - at - 1);
                size--;
            }
        }
        if (offer_parse(text, size, &limits, &offer) == OFFER_ERR_NONE) {
            accepted++;
            offer_free(&offer);
        }
    }
    printf("mutations: %d accepted of 60000\n", accepted);
    check("mutations ran", 1);
}

int main(void)
{
    test_sha256();
    test_good_offer();
    test_bad_shape();
    test_depth_and_length();
    test_mods();
    test_files();
    test_urls();
    test_records();
    test_motd_and_icon();
    test_players_and_details();
    test_mutations();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
