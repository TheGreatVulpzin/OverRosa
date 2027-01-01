/* Tests of the cache of the files that a server offered (asset_cache.c) and of the step from an offer
 * to the session layer (session_files.c), on a fake disk. A last group of checks uses the real disk in
 * a folder of its own under the temporary folder. It needs no game file and no window. Exit code 0
 * means that every check passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fake_cache_fs.h"
#include "../../src/client/overrosa/asset_cache.h"
#include "../../src/common/asset_core.h"
#include "../../src/common/mod_keys.h"
#include "../../src/client/overrosa/cache_disk.h"
#include "../../src/client/overrosa/offer_memory.h"
#include "../../src/client/overrosa/mod_manager.h"
#include "../../src/client/overrosa/session_files.h"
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

/* ---- helpers ---- */

static void hash_of(const void *data, size_t size, char hash[65])
{
    sha256_buffer(data, size, hash);
}

static void path_of(const char *hash, char *out)
{
    snprintf(out, 300, "overrosa/cache/%s", hash);
}

static void fake_start(uint64_t limit)
{
    disk_reset();
    cache_init(&fake_fs, ASSET_CACHE_ROOT, limit);
}

/* ---- the cache ---- */

static void test_store_and_verify(void)
{
    unsigned char data[1000];
    char hash[65], other[65], path[300];
    size_t i;
    File *file;

    for (i = 0; i < sizeof data; i++)
        data[i] = (unsigned char)(i * 5 + 1);
    hash_of(data, sizeof data, hash);
    fake_start(CACHE_DEFAULT_LIMIT);

    check("path: a hash gives a path", cache_path(hash, path, sizeof path) && strcmp(path, "overrosa/cache/") != 0 &&
                                           strncmp(path, "overrosa/cache/", 15) == 0 && strcmp(path + 15, hash) == 0);
    check("path: a short buffer", !cache_path(hash, path, 20));
    check("path: not a hash", !cache_path("../../x", path, sizeof path) && !cache_path(NULL, path, sizeof path));
    check("hash: upper case is not a hash", !cache_hash_ok("ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789"));
    check("hash: good", cache_hash_ok(hash));

    check("store: a file with its hash", cache_store(hash, data, sizeof data));
    path_of(hash, path);
    file = find(path);
    check("store: the file is under the hash", file != NULL && file->size == sizeof data && memcmp(file->data, data, sizeof data) == 0);
    check("verify: a stored file passes", cache_verify(hash, sizeof data));
    check("verify: it gets a new time of use", touches == 1);

    /* a wrong size or hash is not stored */
    hash_of("something else", 14, other);
    check("store: bytes with another hash are refused", !cache_store(other, data, sizeof data) && find(path) != NULL);
    path_of(other, path);
    check("store: nothing was written for it", find(path) == NULL);
    check("store: a bad hash text", !cache_store("nothash", data, sizeof data));
    check("store: no data with a size", !cache_store(hash, NULL, 5));

    /* an empty file */
    {
        char empty[65];

        hash_of("", 0, empty);
        check("empty: store", cache_store(empty, "", 0));
        check("empty: verify", cache_verify(empty, 0));
    }

    /* the disk fails */
    write_fails = 1;
    hash_of("fails", 5, other);
    check("store: a disk that fails", !cache_store(other, "fails", 5));
    write_fails = 0;
}

static void test_tampering(void)
{
    unsigned char data[500];
    char hash[65], path[300];
    unsigned char changed[500];
    size_t i;

    for (i = 0; i < sizeof data; i++)
        data[i] = (unsigned char)(i + 9);
    hash_of(data, sizeof data, hash);
    path_of(hash, path);

    /* another program changes one byte */
    fake_start(CACHE_DEFAULT_LIMIT);
    cache_store(hash, data, sizeof data);
    memcpy(changed, data, sizeof data);
    changed[250] ^= 1;
    put(path, changed, sizeof changed);
    check("tamper: one byte changed fails the check", !cache_verify(hash, sizeof data));
    check("tamper: the bad file is removed", find(path) == NULL);

    /* the file is longer */
    fake_start(CACHE_DEFAULT_LIMIT);
    {
        unsigned char longer[600];

        memcpy(longer, data, sizeof data);
        memset(longer + sizeof data, 'z', 100);
        put(path, longer, sizeof longer);
        check("tamper: a longer file fails", !cache_verify(hash, sizeof data));
        check("tamper: and is removed", find(path) == NULL);
    }

    /* the file is shorter */
    fake_start(CACHE_DEFAULT_LIMIT);
    put(path, data, sizeof data - 1);
    check("tamper: a shorter file fails", !cache_verify(hash, sizeof data));
    check("tamper: and is removed too", find(path) == NULL);

    /* the offer has another size than the file */
    fake_start(CACHE_DEFAULT_LIMIT);
    cache_store(hash, data, sizeof data);
    check("verify: the offer says a larger size", !cache_verify(hash, sizeof data + 1));
    check("verify: the offer says a smaller size", !cache_verify(hash, sizeof data - 1));
    check("verify: a wrong size does not remove a good file", find(path) != NULL && cache_verify(hash, sizeof data));

    /* a missing file */
    fake_start(CACHE_DEFAULT_LIMIT);
    check("verify: a missing file", !cache_verify(hash, sizeof data));

    /* an uninitialized cache */
    cache_init(NULL, NULL, 0);
    check("init: no disk means no file is ever good", !cache_verify(hash, sizeof data) && !cache_store(hash, data, sizeof data));
}

static void test_trim(void)
{
    char hash[4][65], path[300];
    unsigned char block[50];
    int i;
    const char *protect[2];
    uint64_t total;

    fake_start(120);
    for (i = 0; i < 4; i++) {
        memset(block, 'a' + i, sizeof block);
        hash_of(block, sizeof block, hash[i]);
        cache_store(hash[i], block, sizeof block);
    }
    /* 4 files of 50 bytes = 200. The oldest are the first stored. File 0 is used again now. */
    memset(block, 'a', sizeof block);
    check("trim: the first file is used again", cache_verify(hash[0], sizeof block));
    total = cache_trim(NULL, 0);
    check("trim: the total is within the limit", total <= 120 && total == 100);
    path_of(hash[0], path);
    check("trim: the file that was used again stays", find(path) != NULL);
    path_of(hash[1], path);
    check("trim: the oldest is gone", find(path) == NULL);
    path_of(hash[2], path);
    check("trim: the second oldest is gone", find(path) == NULL);
    path_of(hash[3], path);
    check("trim: the newest stays", find(path) != NULL);

    /* a protected file is never removed, even when the cache stays above the limit */
    fake_start(60);
    for (i = 0; i < 3; i++) {
        memset(block, 'a' + i, sizeof block);
        hash_of(block, sizeof block, hash[i]);
        cache_store(hash[i], block, sizeof block);
    }
    protect[0] = hash[0];
    protect[1] = hash[1];
    total = cache_trim(protect, 2);
    path_of(hash[0], path);
    check("trim: a protected file stays", find(path) != NULL);
    path_of(hash[1], path);
    check("trim: another protected file stays", find(path) != NULL);
    path_of(hash[2], path);
    check("trim: the one that is not protected goes", find(path) == NULL);
    check("trim: the total can stay above the limit when files are protected", total == 100);

    /* temporary files and other names */
    fake_start(1000);
    put("overrosa/cache/abc.tmp", "half", 4);
    put("overrosa/cache/notes.txt", "keep me", 7);
    memset(block, 'q', sizeof block);
    hash_of(block, sizeof block, hash[0]);
    cache_store(hash[0], block, sizeof block);
    total = cache_trim(NULL, 0);
    check("trim: a temporary file is removed", find("overrosa/cache/abc.tmp") == NULL);
    check("trim: a file with another name is left alone", find("overrosa/cache/notes.txt") != NULL);
    check("trim: only hashes count in the total", total == 50);

    /* under the limit nothing goes */
    fake_start(1000);
    memset(block, 'w', sizeof block);
    hash_of(block, sizeof block, hash[0]);
    cache_store(hash[0], block, sizeof block);
    removes = 0;
    cache_trim(NULL, 0);
    check("trim: nothing to remove under the limit", removes == 0);
}

/* ---- from an offer to the session ---- */

static unsigned char tex[200], snd[300], model[400], city[100];

static void make_bytes(void)
{
    size_t i;

    for (i = 0; i < sizeof tex; i++) tex[i] = (unsigned char)(i + 1);
    for (i = 0; i < sizeof snd; i++) snd[i] = (unsigned char)(i * 3);
    for (i = 0; i < sizeof model; i++) model[i] = (unsigned char)(i * 7 + 2);
    for (i = 0; i < sizeof city; i++) city[i] = (unsigned char)(255 - i);
}

/* An offer with three mods: "look" (texture and sound, optional), "gun" (a model and the same texture,
 * optional) and "map" (the city, required). */
static Offer offer;
static OfferFile look_files[2], gun_files[2], map_files[1];

static void file_entry(OfferFile *file, const char *path, const unsigned char *bytes, size_t size)
{
    memset(file, 0, sizeof *file);
    strcpy(file->path, path);
    hash_of(bytes, size, file->sha256);
    file->size = (uint32_t)size;
}

static void make_offer(void)
{
    memset(&offer, 0, sizeof offer);
    offer.api = 1;
    offer.status = OFFER_STATUS_OK;
    offer.mod_count = 3;
    file_entry(&look_files[0], "texture/desert01.png", tex, sizeof tex);
    file_entry(&look_files[1], "sound/shot.wav", snd, sizeof snd);
    file_entry(&gun_files[0], "model/item_ak47.csm", model, sizeof model);
    file_entry(&gun_files[1], "texture/desert01.png", tex, sizeof tex);
    file_entry(&map_files[0], "data/city.sbc", city, sizeof city);
    strcpy(offer.mods[0].id, "look");
    offer.mods[0].files = look_files;
    offer.mods[0].file_count = 2;
    strcpy(offer.mods[1].id, "gun");
    offer.mods[1].files = gun_files;
    offer.mods[1].file_count = 2;
    strcpy(offer.mods[2].id, "map");
    offer.mods[2].files = map_files;
    offer.mods[2].file_count = 1;
    offer.mods[2].required = 1;
    offer.mods[2].sim = 1;
}

static int core_exists(void *context, const char *path)
{
    (void)context;
    /* The asset core sees the same disk as the cache. */
    return find(path) != NULL;
}

static int core_read_text(void *context, const char *path, char *text, int size)
{
    (void)context;
    (void)path;
    (void)text;
    (void)size;
    return -1;
}

static void core_list(void *context, const char *folder, void (*visit)(void *, const char *), void *user)
{
    (void)context;
    (void)folder;
    (void)visit;
    (void)user;
}

static void session_start(void)
{
    AssetFs core;

    fake_start(CACHE_DEFAULT_LIMIT);
    core.context = NULL;
    core.exists = core_exists;
    core.read_text = core_read_text;
    core.list = core_list;
    asset_core_init(&core);
    make_offer();
}

static void store_all(void)
{
    char hash[65];

    hash_of(tex, sizeof tex, hash);
    cache_store(hash, tex, sizeof tex);
    hash_of(snd, sizeof snd, hash);
    cache_store(hash, snd, sizeof snd);
    hash_of(model, sizeof model, hash);
    cache_store(hash, model, sizeof model);
    hash_of(city, sizeof city, hash);
    cache_store(hash, city, sizeof city);
}

static void test_choice(void)
{
    SessionChoice choice;

    session_start();
    choice = session_take_all(&offer);
    check("choice: take all", choice.take[0] && choice.take[1] && choice.take[2] && !choice.take[3]);
    check("choice: allowed", session_choice_ok(&offer, &choice));
    choice.take[1] = 0;
    check("choice: an optional mod can be left out", session_choice_ok(&offer, &choice));
    choice.take[2] = 0;
    check("choice: a required mod must be taken", !session_choice_ok(&offer, &choice));
    offer.status = OFFER_STATUS_NONE;
    choice = session_take_all(&offer);
    check("choice: an offer with no mods is not a choice", !session_choice_ok(&offer, &choice));
    check("choice: no offer", !session_choice_ok(NULL, &choice));
}

static void test_missing(void)
{
    SessionChoice choice;
    SessionNeed needs[8];
    uint64_t bytes = 0;
    int n;

    session_start();
    choice = session_take_all(&offer);
    n = session_missing(&offer, &choice, needs, 8, &bytes);
    check("missing: an empty cache needs 4 files (the shared texture once)", n == 4);
    check("missing: the bytes", bytes == sizeof tex + sizeof snd + sizeof model + sizeof city);
    check("missing: the order is the order of the offer", needs[0].mod == 0 && needs[0].file == 0 && needs[1].mod == 0 && needs[1].file == 1 &&
                                                                needs[2].mod == 1 && needs[2].file == 0 && needs[3].mod == 2);

    /* with the texture already in the cache */
    {
        char hash[65];

        hash_of(tex, sizeof tex, hash);
        cache_store(hash, tex, sizeof tex);
    }
    n = session_missing(&offer, &choice, needs, 8, &bytes);
    check("missing: a file in the cache is not missing", n == 3 && bytes == sizeof snd + sizeof model + sizeof city);

    /* only the first max are listed, the count is the real one */
    n = session_missing(&offer, &choice, needs, 1, &bytes);
    check("missing: the count above max", n == 3 && needs[0].mod == 0 && needs[0].file == 1);

    /* a mod that is not taken adds nothing */
    choice.take[1] = 0;
    n = session_missing(&offer, &choice, needs, 8, &bytes);
    check("missing: a mod that is not taken", n == 2 && bytes == sizeof snd + sizeof city);

    /* a choice that leaves out a required mod */
    choice.take[2] = 0;
    check("missing: a choice that is not allowed", session_missing(&offer, &choice, needs, 8, &bytes) == -1);

    store_all();
    choice = session_take_all(&offer);
    check("missing: everything is in the cache", session_missing(&offer, &choice, needs, 8, &bytes) == 0 && bytes == 0);

    /* a bad file in the cache counts as missing */
    {
        char hash[65], path[300];

        hash_of(model, sizeof model, hash);
        path_of(hash, path);
        put(path, "bad", 3);
        check("missing: a bad file in the cache is missing again", session_missing(&offer, &choice, needs, 8, &bytes) == 1 &&
                                                                          needs[0].mod == 1 && needs[0].file == 0);
    }
}

static void test_activate(void)
{
    SessionChoice choice;
    char path[300], expect[300], hash[65];
    int n;

    session_start();
    store_all();
    choice = session_take_all(&offer);
    check("activate: no session before", !asset_core_session_active());
    n = session_activate(&offer, &choice);
    check("activate: three mods", n == 3 && asset_core_session_active() && asset_core_session_mod_count() == 3);
    hash_of(model, sizeof model, hash);
    snprintf(expect, sizeof expect, "overrosa/cache/%s", hash);
    check("activate: a game path gives the file of the cache", asset_core_path("model/item_ak47.csm", path, sizeof path) == 1 &&
                                                                  strcmp(path, expect) == 0);
    check("activate: a file that no mod has stays the game file", asset_core_path("model/item_other.csm", path, sizeof path) == 0);
    check("activate: the world file is the world file of the mod", asset_core_is_world_path("data/city.sbc"));
    session_leave();
    check("leave: the session is gone", !asset_core_session_active());
    check("leave: the game file again", asset_core_path("model/item_ak47.csm", path, sizeof path) == 0);

    /* only some mods */
    choice = session_take_all(&offer);
    choice.take[1] = 0;
    n = session_activate(&offer, &choice);
    check("activate: two mods when one is left out", n == 2 && asset_core_session_mod_count() == 2);
    check("activate: the model of the left out mod is not used", asset_core_path("model/item_ak47.csm", path, sizeof path) == 0);
    session_leave();

    /* a required mod that is not taken */
    choice.take[2] = 0;
    check("activate: a required mod that is not taken", session_activate(&offer, &choice) == -1 && !asset_core_session_active());

    /* a file that is missing */
    choice = session_take_all(&offer);
    hash_of(snd, sizeof snd, hash);
    path_of(hash, path);
    fs_remove(NULL, path);
    check("activate: a missing file stops it", session_activate(&offer, &choice) == -1 && !asset_core_session_active());
    cache_store(hash, snd, sizeof snd);

    /* a file changed after the download: it is checked again at the start */
    hash_of(city, sizeof city, hash);
    path_of(hash, path);
    {
        unsigned char changed[sizeof city];

        memcpy(changed, city, sizeof city);
        changed[3] ^= 0xff;
        put(path, changed, sizeof changed);
    }
    check("activate: a changed file stops it", session_activate(&offer, &choice) == -1 && !asset_core_session_active());
    check("activate: and the changed file is removed", find(path) == NULL);
    cache_store(hash, city, sizeof city);

    /* two mods with the same id: the asset core refuses */
    strcpy(offer.mods[1].id, "look");
    check("activate: a repeated id", session_activate(&offer, &choice) == -1 && !asset_core_session_active());
    strcpy(offer.mods[1].id, "gun");

    /* the generation counter moves when the session changes */
    {
        unsigned before = asset_core_generation();

        session_activate(&offer, &choice);
        check("activate: the generation grows", asset_core_generation() != before);
        session_leave();
    }
}

/* The records file of the offer goes with the files of the taken mods: it is needed, checked, given to the session and protected. */
static void test_records_file(void)
{
    static const char text[] = "format=1\n[gun:ak]\ntype=item\nnumber=27\nmass=1\nsize=1,1,1\n";
    SessionChoice choice;
    SessionNeed needs[8];
    uint64_t bytes = 0;
    char hash[65], path[300], expect[300], key[65], other[65];
    int n;

    session_start();
    choice = session_take_all(&offer);
    offer_memory_key(&offer, key);
    file_entry(&offer.records, "records.ini", (const unsigned char *)text, sizeof text - 1);
    offer_memory_key(&offer, other);
    check("records: a change of the records asks the player again", strcmp(key, other) != 0);
    check("records: the size counts", session_chosen_bytes(&offer, &choice) == sizeof tex + sizeof snd + sizeof model + sizeof city + sizeof text - 1);
    n = session_missing(&offer, &choice, needs, 8, &bytes);
    check("records: it is the first missing file", n == 5 && needs[0].mod == SESSION_RECORDS && needs[0].file == 0 &&
                                                       session_file(&offer, needs[0]) == &offer.records && session_file(&offer, needs[1]) == &look_files[0]);
    choice.take[0] = choice.take[1] = 0;
    check("records: it is needed with any choice", session_missing(&offer, &choice, needs, 8, &bytes) == 2 && needs[0].mod == SESSION_RECORDS);
    choice = session_take_all(&offer);
    store_all();
    check("records: the session does not start without it", session_activate(&offer, &choice) == -1 && !asset_core_session_active());
    hash_of(text, sizeof text - 1, hash);
    cache_store(hash, text, sizeof text - 1);
    check("records: nothing is missing", session_missing(&offer, &choice, needs, 8, &bytes) == 0);
    snprintf(expect, sizeof expect, "overrosa/cache/%s", hash);
    check("records: the session has the file", session_activate(&offer, &choice) == 3 && asset_core_records_file(path, sizeof path) && strcmp(path, expect) == 0);
    cache_init(&fake_fs, ASSET_CACHE_ROOT, 10);
    session_trim_cache(&offer, &choice);
    path_of(hash, path);
    check("records: the cache keeps it", find(path) != NULL);
    session_leave();
    check("records: it goes with the session", !asset_core_records_file(path, sizeof path));
}

static void test_trim_session(void)
{
    SessionChoice choice;
    char hash[65], path[300], extra[65];
    unsigned char old_file[900];

    session_start();
    store_all();
    memset(old_file, 'o', sizeof old_file);
    hash_of(old_file, sizeof old_file, extra);
    cache_store(extra, old_file, sizeof old_file);
    /* the old file is the newest in the clock, so make the offer files newer and use a small limit */
    cache_init(&fake_fs, ASSET_CACHE_ROOT, 1000);
    choice = session_take_all(&offer);
    session_activate(&offer, &choice);
    session_trim_cache(&offer, &choice);
    hash_of(tex, sizeof tex, hash);
    path_of(hash, path);
    check("session trim: the files of the session stay", find(path) != NULL);
    hash_of(city, sizeof city, hash);
    path_of(hash, path);
    check("session trim: the world file stays", find(path) != NULL);
    path_of(extra, path);
    check("session trim: a file that no session uses goes", find(path) == NULL);
    session_leave();
}

/* ---- remember my choice ---- */

static void test_memory(void)
{
    char key[65], other[65], text[400];
    SessionChoice choice, found;
    File *file;
    int i;

    session_start();
    offer_memory_init(&fake_fs, OFFER_MEMORY_PATH);
    offer_memory_key(&offer, key);
    check("memory: the key is a hash", cache_hash_ok(key));
    check("memory: nothing is remembered at first", !offer_memory_find(&offer, key, &found));

    choice = session_take_all(&offer);
    choice.take[1] = 0;
    check("memory: store", offer_memory_store(key, &choice, offer.mod_count));
    check("memory: find gives the same choice", offer_memory_find(&offer, key, &found) && found.take[0] == 1 && found.take[1] == 0 && found.take[2] == 1);
    file = find(OFFER_MEMORY_PATH);
    check("memory: the file has one line of 64 digits, a space and 8 digits", file != NULL && file->size == 74 && file->data[64] == ' ' && file->data[73] == '\n');
    {
        /* A file of an older version has 2 digits (at most 8 mods): it is still read. */
        char old[100];

        snprintf(old, sizeof old, "%s 05\n", key);
        put(OFFER_MEMORY_PATH, old, strlen(old));
        check("memory: a line of an older version, with 2 digits, is read",
              offer_memory_find(&offer, key, &found) && found.take[0] == 1 && found.take[1] == 0 && found.take[2] == 1);
        offer_memory_store(key, &choice, offer.mod_count);
    }
    check("memory: no address and no name in the file", file != NULL && memchr(file->data, '.', file->size) == NULL);

    /* the content of the offer decides the key */
    offer_memory_key(&offer, other);
    check("memory: the same offer, the same key", strcmp(key, other) == 0);
    strcpy(offer.mods[0].name, "Another name");
    strcpy(offer.motd, "A new message");
    offer.has_icon = 1;
    offer_memory_key(&offer, other);
    check("memory: the name, the message and the image are not in the key", strcmp(key, other) == 0);
    strcpy(offer.mods[0].version, "2");
    offer_memory_key(&offer, other);
    check("memory: a new version is another key", strcmp(key, other) != 0 && !offer_memory_find(&offer, other, &found));
    strcpy(offer.mods[0].version, "1");
    offer.mods[0].files[0].size++;
    offer_memory_key(&offer, other);
    check("memory: a changed size is another key", strcmp(key, other) != 0);
    offer.mods[0].files[0].size--;
    offer.mods[1].required = 1;
    offer_memory_key(&offer, other);
    check("memory: a changed flag is another key", strcmp(key, other) != 0);
    offer.mods[1].required = 0;
    hash_of("x", 1, offer.mods[2].files[0].sha256);
    offer_memory_key(&offer, other);
    check("memory: a changed file is another key", strcmp(key, other) != 0);
    make_offer();
    offer_memory_key(&offer, other);
    check("memory: the original offer finds its record again", strcmp(key, other) == 0 && offer_memory_find(&offer, key, &found));

    /* a choice that leaves out a required mod is not used */
    snprintf(text, sizeof text, "%s 01\n", key);
    put(OFFER_MEMORY_PATH, text, strlen(text));
    check("memory: a record that leaves out a required mod is not used", !offer_memory_find(&offer, key, &found));
    /* bits above the mods */
    snprintf(text, sizeof text, "%s ff\n", key);
    put(OFFER_MEMORY_PATH, text, strlen(text));
    check("memory: bits above the mods are not used", !offer_memory_find(&offer, key, &found));

    /* bad lines are dropped, a good line stays */
    snprintf(text, sizeof text, "junk\n%.63s 07\n%s 07 extra\n%s 07\n\n%s0 07\n", key, key, key, key);
    put(OFFER_MEMORY_PATH, text, strlen(text));
    check("memory: only the exact line counts", offer_memory_find(&offer, key, &found) && found.take[0] && found.take[1] && found.take[2]);
    snprintf(text, sizeof text, "%.64s 0G\n", key);
    put(OFFER_MEMORY_PATH, text, strlen(text));
    check("memory: a bad digit", !offer_memory_find(&offer, key, &found));
    snprintf(text, sizeof text, "%.60sABCD 07\n", key);
    put(OFFER_MEMORY_PATH, text, strlen(text));
    check("memory: upper case in the key", !offer_memory_find(&offer, key, &found));

    /* the oldest go first */
    disk_reset();
    for (i = 0; i < OFFER_MEMORY_MAX + 6; i++) {
        char number[20];

        snprintf(number, sizeof number, "%d", i);
        hash_of(number, strlen(number), other);
        offer_memory_store(other, &choice, offer.mod_count);
    }
    file = find(OFFER_MEMORY_PATH);
    check("memory: at most 64 lines", file != NULL && file->size == (size_t)OFFER_MEMORY_MAX * 74);
    hash_of("0", 1, other);
    check("memory: the oldest record is gone", !offer_memory_find(&offer, other, &found));
    hash_of("69", 2, other);
    check("memory: the newest record is there", offer_memory_find(&offer, other, &found));

    /* the same key twice: one line, at the end */
    disk_reset();
    offer_memory_store(key, &choice, offer.mod_count);
    hash_of("other", 5, other);
    offer_memory_store(other, &choice, offer.mod_count);
    offer_memory_store(key, &choice, offer.mod_count);
    file = find(OFFER_MEMORY_PATH);
    check("memory: the same key twice makes two lines in all", file != NULL && file->size == 2 * 74);
    check("memory: the last stored is at the end", file != NULL && memcmp(file->data + 74, key, 64) == 0);

    /* forget */
    offer_memory_forget(key);
    check("memory: forget removes it", !offer_memory_find(&offer, key, &found));
    file = find(OFFER_MEMORY_PATH);
    check("memory: the others stay", file != NULL && file->size == 74);

    /* the disk fails, a bad key, a bad count */
    write_fails = 1;
    check("memory: a disk that fails", !offer_memory_store(key, &choice, offer.mod_count));
    write_fails = 0;
    check("memory: a bad key is refused", !offer_memory_store("abc", &choice, offer.mod_count) && !offer_memory_find(&offer, "abc", &found));
    check("memory: a bad number of mods", !offer_memory_store(key, &choice, 0) && !offer_memory_store(key, &choice, OFFER_MAX_MODS + 1));

    /* a file that is too long is not read */
    {
        static unsigned char big[9000];

        memset(big, 'a', sizeof big);
        put(OFFER_MEMORY_PATH, big, sizeof big);
        check("memory: a huge file is not read", !offer_memory_find(&offer, key, &found));
    }
    /* no disk */
    offer_memory_init(NULL, NULL);
    check("memory: no disk, nothing is remembered", !offer_memory_find(&offer, key, &found) && !offer_memory_store(key, &choice, offer.mod_count));
    offer_memory_init(&fake_fs, OFFER_MEMORY_PATH);
}

/* ---- the Mod Manager ---- */

static void put_text(const char *path, const char *text)
{
    put(path, text, strlen(text));
}

static void put_mod(const char *id, int format, const char *extra)
{
    char path[200], text[200];

    snprintf(path, sizeof path, "overrosa/mods/%s/mod.ini", id);
    snprintf(text, sizeof text, "id=%s\nname=Mod %s\nversion=1.1\nformat=%d\n%s", id, id, format, extra);
    put_text(path, text);
}

static void test_mod_manager(void)
{
    static ModEntry mods[MOD_MANAGER_MAX];
    int count, i, at;
    char path[200];
    File *active;
    char saved[200] = "";

    disk_reset();
    mod_manager_init(&fake_fs);
    check("manager: no mods, no list", mod_manager_scan(mods, MOD_MANAGER_MAX) == 0);

    put_mod("b_mod", MOD_FORMAT, "");
    put("overrosa/mods/b_mod/texture/a.png", "0123456789", 10);
    put_mod("a_mod", MOD_FORMAT, "");
    put("overrosa/mods/a_mod/sound/x.wav", "01234", 5);
    put("overrosa/mods/a_mod/sound/y.wav", "01234", 5);
    put("overrosa/mods/nomanifest/texture/a.png", "x", 1);
    put_text("overrosa/mods/mismatch/mod.ini", "id=other\nname=X\nversion=1\nformat=2\n");
    put_mod("future", MOD_FORMAT + 1, "");
    put_mod("scripted", MOD_FORMAT, "");
    put("overrosa/mods/scripted/scripts/main.lua", "x", 1);
    put_text("overrosa/mods/helper/mod.ini", "id=helper\nname=Helper\nversion=1\nformat=2\nlibrary=true\n");
    put_text("overrosa/mods/bad..name/mod.ini", "id=bad..name\nformat=2\n");
    put_text("overrosa/mods/active.txt", "# comment\nb_mod\n\nghost\n  a_mod  \r\nfuture\nscripted\nb_mod\n");
    count = mod_manager_scan(mods, MOD_MANAGER_MAX);
    check("manager: 6 folders, the bad name and the library are left out", count == 6);
    check("manager: the mods that are on go first, in order",
          count >= 2 && strcmp(mods[0].id, "b_mod") == 0 && mods[0].active && strcmp(mods[1].id, "a_mod") == 0 && mods[1].active);
    check("manager: the rest is by name and off", count == 6 && strcmp(mods[2].id, "future") == 0 && strcmp(mods[3].id, "mismatch") == 0 &&
                                                      strcmp(mods[4].id, "nomanifest") == 0 && strcmp(mods[5].id, "scripted") == 0);
    check("manager: a mod with a problem is never on", !mods[2].active && !mods[5].active && mod_manager_active_count(mods, count) == 2);
    check("manager: the problems", mods[2].problem == MOD_NEWER_API && mods[3].problem == MOD_BAD_MANIFEST && mods[4].problem == MOD_NO_MANIFEST &&
                                       mods[5].problem == MOD_HAS_SCRIPTS);
    check("manager: name and version", strcmp(mods[0].name, "Mod b_mod") == 0 && strcmp(mods[0].version, "1.1") == 0);
    check("manager: the files and the size, with no manifest", mods[0].files == 1 && mods[0].bytes == 10 && mods[1].files == 2 && mods[1].bytes == 10);
    check("manager: a problem has a text", mod_manager_problem_text(MOD_HAS_SCRIPTS)[0] != 0 && mod_manager_problem_text(MOD_OK)[0] == 0);

    /* Turn a mod off: it leaves the mods that are on. */
    at = mod_manager_toggle(mods, count, 0);
    check("manager: off", at == 1 && !mods[1].active && strcmp(mods[0].id, "a_mod") == 0 && mods[0].active && mod_manager_active_count(mods, count) == 1);
    check("manager: off goes in the sort by name", strcmp(mods[1].id, "b_mod") == 0);
    /* Turn it on: it goes to the end of the mods that are on. */
    at = mod_manager_toggle(mods, count, 1);
    check("manager: on goes last of the mods that are on", at == 1 && strcmp(mods[1].id, "b_mod") == 0 && mods[1].active && strcmp(mods[0].id, "a_mod") == 0);
    check("manager: a mod with a problem cannot be turned on", mod_manager_toggle(mods, count, 2) == -1 && mod_manager_toggle(mods, count, 5) == -1 &&
                                                                   mod_manager_toggle(mods, count, -1) == -1 && mod_manager_toggle(mods, count, count) == -1);
    check("manager: save", mod_manager_save(mods, count));
    active = find("overrosa/mods/active.txt");
    if (active != NULL && active->size < sizeof saved) {
        memcpy(saved, active->data, active->size);
        saved[active->size] = 0;
    }
    check("manager: the file lists the mods in order", active != NULL && strstr(saved, "a_mod\nb_mod\n") != NULL && strstr(saved, "future") == NULL);
    count = mod_manager_scan(mods, MOD_MANAGER_MAX);
    check("manager: the list comes back as it was saved", count == 6 && strcmp(mods[0].id, "a_mod") == 0 && strcmp(mods[1].id, "b_mod") == 0 && mods[1].active);
    write_fails = 1;
    check("manager: a write that fails is reported", !mod_manager_save(mods, count));
    write_fails = 0;

    /* At most ASSET_MAX_MODS mods are on. */
    disk_reset();
    for (i = 0; i < ASSET_MAX_MODS + 2; i++) {
        snprintf(path, sizeof path, "m%d", i);
        put_mod(path, MOD_FORMAT, "");
        snprintf(path, sizeof path, "overrosa/mods/m%d/texture/a.png", i);
        put(path, "x", 1);
    }
    count = mod_manager_scan(mods, MOD_MANAGER_MAX);
    check("manager: more mods than the limit, none on", count == ASSET_MAX_MODS + 2 && mod_manager_active_count(mods, count) == 0);
    for (i = 0; i < ASSET_MAX_MODS; i++)
        if (mod_manager_toggle(mods, count, mod_manager_active_count(mods, count)) < 0)
            break;
    check("manager: the most can be on", mod_manager_active_count(mods, count) == ASSET_MAX_MODS);
    check("manager: one more is refused", mod_manager_toggle(mods, count, ASSET_MAX_MODS) == -1 && mod_manager_active_count(mods, count) == ASSET_MAX_MODS);
    mod_manager_save(mods, count);
    {
        char list[ASSET_MAX_MODS * 8 + 64] = "";

        for (i = 0; i < ASSET_MAX_MODS + 2; i++)
            snprintf(list + strlen(list), 16, "m%d\n", i);
        put_text("overrosa/mods/active.txt", list);
    }
    count = mod_manager_scan(mods, MOD_MANAGER_MAX);
    check("manager: a file with more than the limit gives the limit", mod_manager_active_count(mods, count) == ASSET_MAX_MODS);
    /* No disk. */
    mod_manager_init(NULL);
    check("manager: no disk, nothing", mod_manager_scan(mods, MOD_MANAGER_MAX) == 0 && !mod_manager_save(mods, 0));
}

/* ---- the real disk ---- */

#ifdef _WIN32
#include <windows.h>

static void test_real_disk(void)
{
    char folder[MAX_PATH + 40], temp[MAX_PATH], hash[65], path[MAX_PATH + 100];
    unsigned char data[5000];
    size_t i;
    DWORD got = GetTempPathA(sizeof temp, temp);

    check("disk: the temporary folder", got > 0 && got < sizeof temp);
    snprintf(folder, sizeof folder, "%soverrosa_cache_test_%lu", temp, (unsigned long)GetCurrentProcessId());
    cache_init(cache_disk_fs(), folder, 3000);
    for (i = 0; i < sizeof data; i++)
        data[i] = (unsigned char)(i * 13 + 7);
    hash_of(data, sizeof data, hash);
    check("disk: store makes the folders and the file", cache_store(hash, data, sizeof data));
    check("disk: verify", cache_verify(hash, sizeof data));
    snprintf(path, sizeof path, "%s/%s.tmp", folder, hash);
    check("disk: no temporary file is left", GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES);
    check("disk: store again replaces the file", cache_store(hash, data, sizeof data) && cache_verify(hash, sizeof data));

    /* a hand made bad file */
    {
        char bad[65];
        FILE *file;

        memset(bad, 'a', 64);
        bad[64] = 0;
        snprintf(path, sizeof path, "%s/%s", folder, bad);
        file = fopen(path, "wb");
        if (file != NULL) {
            fwrite("junk", 1, 4, file);
            fclose(file);
        }
        check("disk: a bad file does not pass", !cache_verify(bad, 4));
        check("disk: and is removed", GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES);
    }
    /* trim: the file is above the limit of 3000 */
    check("disk: trim removes a file above the limit", cache_trim(NULL, 0) == 0);
    check("disk: the file is gone", !cache_verify(hash, sizeof data));

    /* clean up the folder that this test made */
    {
        char pattern[MAX_PATH + 40];
        WIN32_FIND_DATAA found;
        HANDLE find_handle;

        snprintf(pattern, sizeof pattern, "%s\\*", folder);
        find_handle = FindFirstFileA(pattern, &found);
        if (find_handle != INVALID_HANDLE_VALUE) {
            do {
                if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    snprintf(path, sizeof path, "%s\\%s", folder, found.cFileName);
                    DeleteFileA(path);
                }
            } while (FindNextFileA(find_handle, &found));
            FindClose(find_handle);
        }
        RemoveDirectoryA(folder);
        check("disk: the test folder is removed", GetFileAttributesA(folder) == INVALID_FILE_ATTRIBUTES);
    }
}
#else
static void test_real_disk(void) {}
#endif

static uint64_t fake_free_space;

static uint64_t fake_free_bytes(void *context, const char *folder)
{
    (void)context;
    (void)folder;
    return fake_free_space;
}

/* The free space of the disk: a download that leaves less than the reserve is refused. */
static void test_room(void)
{
    CacheFs room_fs = fake_fs;
    uint64_t mb = 1024u * 1024u;

    disk_reset();
    room_fs.free_bytes = fake_free_bytes;
    cache_init(&room_fs, ASSET_CACHE_ROOT, 1000);
    fake_free_space = 100 * mb;
    check("room: a small file fits with the reserve", cache_has_room(30 * mb));
    check("room: the exact limit fits", cache_has_room(100 * mb - CACHE_DISK_RESERVE));
    check("room: one byte over does not fit", !cache_has_room(100 * mb - CACHE_DISK_RESERVE + 1));
    fake_free_space = 10 * mb;
    check("room: a disk below the reserve takes nothing", !cache_has_room(1));
    fake_free_space = CACHE_FREE_UNKNOWN;
    check("room: an unknown free space does not stop a download", cache_has_room(1000 * mb));
    cache_init(&fake_fs, ASSET_CACHE_ROOT, 1000);
    check("room: a disk with no free_bytes does not stop a download", cache_has_room(1000 * mb));
    cache_init(NULL, NULL, 0);
}

int main(void)
{
    make_bytes();
    test_store_and_verify();
    test_tampering();
    test_trim();
    test_choice();
    test_missing();
    test_activate();
    test_records_file();
    test_trim_session();
    test_memory();
    test_mod_manager();
    test_room();
    test_real_disk();
    disk_reset();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
