/* Tests of the core of the asset layer, on a fake disk. It links only src/common/asset_core.c, asset_registry.c,
 * asset_slots.c and name_rules.c, so it needs no game file and no window. Exit code 0 means that
 * every check passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/asset_core.h"
#include "../../src/common/mod_keys.h"

static int checks, failures;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", name);
    }
}

/* ---- the fake disk: a list of files, some with text ---- */

enum { MAX_FILES = ASSET_MAX_ENTRIES + 1000 };

static char file_path[MAX_FILES][ASSET_PATH_SIZE];
static char file_text[MAX_FILES][400];
static int file_total;
static int exists_calls, read_calls, list_calls;

static void disk_clear(void)
{
    file_total = 0;
    exists_calls = read_calls = list_calls = 0;
}

static void disk_add(const char *path, const char *text)
{
    strcpy(file_path[file_total], path);
    strcpy(file_text[file_total], text != NULL ? text : "");
    file_total++;
}

static int disk_exists(void *context, const char *path)
{
    size_t length = strlen(path);
    int i;

    (void)context;
    exists_calls++;
    for (i = 0; i < file_total; i++)
        if (_stricmp(file_path[i], path) == 0 ||
            (_strnicmp(file_path[i], path, length) == 0 && file_path[i][length] == '/'))
            return 1;
    return 0;
}

static int disk_read_text(void *context, const char *path, char *text, int size)
{
    int i;

    (void)context;
    read_calls++;
    for (i = 0; i < file_total; i++)
        if (_stricmp(file_path[i], path) == 0) {
            if ((int)strlen(file_text[i]) >= size)
                return -1;
            strcpy(text, file_text[i]);
            return (int)strlen(text);
        }
    return -1;
}

static void disk_list(void *context, const char *folder, void (*visit)(void *user, const char *name), void *user)
{
    size_t length = strlen(folder);
    int i;

    (void)context;
    list_calls++;
    for (i = 0; i < file_total; i++)
        if (_strnicmp(file_path[i], folder, length) == 0 && file_path[i][length] == '/' &&
            strchr(file_path[i] + length + 1, '/') == NULL)
            visit(user, file_path[i] + length + 1);
}

static const AssetFs fake_fs = {NULL, disk_exists, disk_read_text, disk_list};

static const char *good_ini(const char *id, int format)
{
    static char text[200];

    snprintf(text, sizeof text, "id=%s\r\nname=Test\r\nversion=1\r\nformat=%d\r\n", id, format);
    return text;
}

static void add_mod(const char *id)
{
    char path[ASSET_PATH_SIZE];

    snprintf(path, sizeof path, "overrosa/mods/%s/mod.ini", id);
    disk_add(path, good_ini(id, MOD_FORMAT));
}

static void add_mod_file(const char *id, const char *game_path)
{
    char path[ASSET_PATH_SIZE];

    snprintf(path, sizeof path, "overrosa/mods/%s/%s", id, game_path);
    disk_add(path, "file");
}

static int mods(const char *a, const char *b)
{
    const char *ids[2];
    int count = 0;

    if (a)
        ids[count++] = a;
    if (b)
        ids[count++] = b;
    return asset_core_mods_set(ids, count);
}

/* Return the result of asset_core_path and put the path in "out". */
static int path_of(const char *game_path, char *out)
{
    return asset_core_path(game_path, out, ASSET_PATH_SIZE);
}

static void path_check(const char *label, const char *game_path, int expected, const char *expected_path)
{
    char out[ASSET_PATH_SIZE], name[160];
    int got = path_of(game_path, out);

    snprintf(name, sizeof name, "%s: answer", label);
    check(name, got == expected);
    snprintf(name, sizeof name, "%s: path", label);
    check(name, strcmp(out, expected_path) == 0);
}

#define HASH_A "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define HASH_B "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
#define HASH_MISSING "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd"

static void test_validation(void)
{
    const char *bad[] = {"zz_badid", "zz_scripts", "zz_future", "zz_noini", "..", "a/b", "zz_missing", ""};
    int i;

    disk_clear();
    asset_core_init(&fake_fs);
    disk_add("overrosa/mods/zz_badid/mod.ini", good_ini("zz_other", MOD_FORMAT));
    disk_add("overrosa/mods/zz_scripts/mod.ini", good_ini("zz_scripts", MOD_FORMAT));
    disk_add("overrosa/mods/zz_scripts/scripts/run.lua", "x");
    disk_add("overrosa/mods/zz_future/mod.ini", good_ini("zz_future", 99));
    disk_add("overrosa/mods/zz_noini/texture/desert01.png", "x");
    disk_add("overrosa/mods/zz_nonumber/mod.ini", "id=zz_nonumber\r\nname=Test\r\nversion=1\r\nformat=abc\r\n");
    disk_add("overrosa/mods/zz_zero/mod.ini", good_ini("zz_zero", 0));
    for (i = 0; i < (int)(sizeof bad / sizeof bad[0]); i++) {
        char label[64];

        snprintf(label, sizeof label, "refused mod %d", i);
        check(label, mods(bad[i], NULL) == 0);
    }
    check("refused: format not a number", mods("zz_nonumber", NULL) == 0);
    check("refused: format zero", mods("zz_zero", NULL) == 0);
    disk_add("overrosa/mods/zz_old/mod.ini", good_ini("zz_old", MOD_FORMAT - 1));
    check("refused: an older format", mods("zz_old", NULL) == 0);
    check("refused: all together", asset_core_mods_set(bad, (int)(sizeof bad / sizeof bad[0])) == 0);
    add_mod("zz_a");
    check("valid mod", mods("zz_a", NULL) == 1);
    check("valid mod id", strcmp(asset_core_mod_id(0), "zz_a") == 0);
    check("mod id out of range", asset_core_mod_id(1) == NULL && asset_core_mod_id(-1) == NULL);
    check("same mod twice", mods("zz_a", "ZZ_A") == 1);
    disk_add("overrosa/mods/zz_comment/mod.ini", "# a comment\r\n\r\n  id = zz_comment  \r\n; another\r\nname = Test\r\nversion = 1\r\nformat = 2\r\n");
    check("manifest with spaces and comments", mods("zz_comment", NULL) == 1);
}

static void test_one_mod(void)
{
    char out[ASSET_PATH_SIZE], tiny[8];

    disk_clear();
    asset_core_init(&fake_fs);
    add_mod("zz_a");
    add_mod_file("zz_a", "texture/desert01.png");
    add_mod_file("zz_a", "data/texture/zzmat.png");
    add_mod_file("zz_a", "sound/rifle01.wav");
    add_mod_file("zz_a", "model/item_ak47.csm");
    add_mod_file("zz_a", "data/building/zzmod.sbb");
    add_mod_file("zz_a", "data/block/zz_newblock.sbl");
    add_mod_file("zz_a", "data/city.sbc");
    add_mod_file("zz_a", "config.txt");
    add_mod_file("zz_a", "shader/main.glvs");
    add_mod_file("zz_a", "texture/sub/x.png");
    add_mod_file("zz_a", "texture/readme.txt");
    path_check("no mod", "texture/desert01.png", 0, "texture/desert01.png");
    check("one mod", mods("zz_a", NULL) == 1);
    path_check("texture", "texture/desert01.png", 1, "overrosa/mods/zz_a/texture/desert01.png");
    path_check("material", "data/texture/zzmat.png", 1, "overrosa/mods/zz_a/data/texture/zzmat.png");
    path_check("sound", "sound/rifle01.wav", 1, "overrosa/mods/zz_a/sound/rifle01.wav");
    path_check("model", "model/item_ak47.csm", 1, "overrosa/mods/zz_a/model/item_ak47.csm");
    path_check("building", "data/building/zzmod.sbb", 1, "overrosa/mods/zz_a/data/building/zzmod.sbb");
    path_check("block", "data/block/zz_newblock.sbl", 1, "overrosa/mods/zz_a/data/block/zz_newblock.sbl");
    path_check("city", "data/city.sbc", 1, "overrosa/mods/zz_a/data/city.sbc");
    path_check("case of the file name", "texture/DESERT01.PNG", 1, "overrosa/mods/zz_a/texture/DESERT01.PNG");
    path_check("not in the mod", "texture/twitter01.png", 0, "texture/twitter01.png");
    path_check("config is no slot", "config.txt", 0, "config.txt");
    path_check("shader is no slot", "shader/main.glvs", 0, "shader/main.glvs");
    path_check("subfolder is no slot", "texture/sub/x.png", 0, "texture/sub/x.png");
    path_check("wrong extension", "texture/readme.txt", 0, "texture/readme.txt");
    path_check("dots", "texture/../config.txt", 0, "texture/../config.txt");
    path_check("other city name", "data/zzcity.sbc", 0, "data/zzcity.sbc");
    check("path too long for the buffer", asset_core_path("texture/desert01.png", tiny, sizeof tiny) == -1);
    check("null path", asset_core_path(NULL, out, sizeof out) == 0 && out[0] == 0);
}

static void test_lookups_do_not_touch_the_disk(void)
{
    char out[ASSET_PATH_SIZE];
    int i, lists_before, reads_before;

    disk_clear();
    asset_core_init(&fake_fs);
    add_mod("zz_a");
    add_mod_file("zz_a", "texture/desert01.png");
    mods("zz_a", NULL);
    lists_before = list_calls;
    reads_before = read_calls;
    exists_calls = 0;
    for (i = 0; i < 1000; i++) {
        path_of("texture/desert01.png", out);
        path_of("texture/other.png", out);
        path_of("sound/x.wav", out);
    }
    check("lookups: no folder listed", list_calls == lists_before);
    check("lookups: no file read", read_calls == reads_before);
    check("lookups: no existence test", exists_calls == 0);
}

static void test_two_mods(void)
{
    disk_clear();
    asset_core_init(&fake_fs);
    add_mod("zz_a");
    add_mod("zz_b");
    add_mod_file("zz_a", "texture/desert01.png");
    add_mod_file("zz_a", "sound/rifle01.wav");
    add_mod_file("zz_b", "texture/desert01.png");
    check("two mods", mods("zz_a", "zz_b") == 2);
    path_check("later mod wins", "texture/desert01.png", 1, "overrosa/mods/zz_b/texture/desert01.png");
    path_check("earlier mod fills in", "sound/rifle01.wav", 1, "overrosa/mods/zz_a/sound/rifle01.wav");
    check("reverse order", mods("zz_b", "zz_a") == 2);
    path_check("the order decides", "texture/desert01.png", 1, "overrosa/mods/zz_a/texture/desert01.png");
}

static void test_active_file(void)
{
    disk_clear();
    asset_core_init(&fake_fs);
    add_mod("zz_a");
    add_mod("zz_b");
    check("no list file", asset_core_mods_load() == 0);
    disk_add("overrosa/mods/active.txt", "# the mods\r\nzz_a\r\n\r\n  zz_b  \r\nzz_badid\r\n; x\r\nzz_missing\r\n");
    check("list file", asset_core_mods_load() == 2);
    check("list file order", strcmp(asset_core_mod_id(0), "zz_a") == 0 && strcmp(asset_core_mod_id(1), "zz_b") == 0);
}

/* The player turns a mod on. The libraries that it needs come with it, before it. */
static void test_libraries(void)
{
    disk_clear();
    asset_core_init(&fake_fs);
    disk_add("overrosa/mods/zz_a/mod.ini", "id=zz_a\nname=A\nversion=1\nformat=2\nrequires=zz_lib 1.0, zz_b, zz_missing\noptional=zz_extra\n");
    disk_add("overrosa/mods/zz_lib/mod.ini", "id=zz_lib\nname=Lib\nversion=1\nformat=2\nlibrary=true\nrequires=zz_deep, zz_lib\n");
    disk_add("overrosa/mods/zz_deep/mod.ini", "id=zz_deep\nname=Deep\nversion=1\nformat=2\nlibrary=true\nrequires=zz_lib\n");
    disk_add("overrosa/mods/zz_extra/mod.ini", "id=zz_extra\nname=Extra\nversion=1\nformat=2\nlibrary=true\n");
    add_mod("zz_b");
    disk_add("overrosa/mods/active.txt", "zz_a\n");
    check("libraries: they come with the mod, and another mod does not", asset_core_mods_load() == 4);
    check("libraries: they come first", strcmp(asset_core_mod_id(0), "zz_deep") == 0 && strcmp(asset_core_mod_id(1), "zz_extra") == 0 &&
                                            strcmp(asset_core_mod_id(2), "zz_lib") == 0 && strcmp(asset_core_mod_id(3), "zz_a") == 0);
}

static void test_many_mods(void)
{
    const char *ids[ASSET_MAX_MODS + 4];
    char names[ASSET_MAX_MODS + 4][16];
    int i;

    disk_clear();
    asset_core_init(&fake_fs);
    for (i = 0; i < ASSET_MAX_MODS + 4; i++) {
        snprintf(names[i], sizeof names[i], "zz_%d", i);
        ids[i] = names[i];
        add_mod(names[i]);
    }
    check("no more mods than the limit", asset_core_mods_set(ids, ASSET_MAX_MODS + 4) == ASSET_MAX_MODS);
}

static void test_names(void)
{
    static char names[ASSET_MAX_NAMES][ASSET_NAME_SIZE];
    const AssetSlot *blocks = asset_slot_of_folder("data/block");
    int count, i;

    disk_clear();
    asset_core_init(&fake_fs);
    add_mod("zz_a");
    add_mod("zz_b");
    add_mod_file("zz_a", "data/block/zz_newblock.sbl");
    add_mod_file("zz_a", "data/block/alpha.sbl");
    add_mod_file("zz_a", "data/block/ZZ_Zeta.sbl");
    add_mod_file("zz_b", "data/block/beta.sbl");
    add_mod_file("zz_b", "data/block/zz_newblock.sbl");
    strcpy(names[0], "alpha.sbl");
    strcpy(names[1], "gamma.sbl");
    count = asset_core_add_names(blocks, names, 2, ASSET_MAX_NAMES - 1);
    check("no mod: names stay", count == 2);
    mods("zz_a", "zz_b");
    count = asset_core_add_names(blocks, names, 2, ASSET_MAX_NAMES - 1);
    check("names: the game names keep their place", strcmp(names[0], "alpha.sbl") == 0 && strcmp(names[1], "gamma.sbl") == 0);
    /* zz_a adds ZZ_Zeta and zz_newblock (alpha is already there), then zz_b adds beta. */
    check("names: count", count == 5);
    check("names: sorted for one mod", strcmp(names[2], "ZZ_Zeta.sbl") == 0 && strcmp(names[3], "zz_newblock.sbl") == 0);
    check("names: second mod after the first", strcmp(names[4], "beta.sbl") == 0);
    strcpy(names[0], "alpha.sbl");
    count = asset_core_add_names(blocks, names, 1, 3);
    check("names: the list stops at the maximum", count == 3);
    check("names: fixed slot has no list", asset_core_add_names(asset_slot_of_path("data/city.sbc"), names, 1, 10) == 1);
    check("names: no slot", asset_core_add_names(NULL, names, 4, 10) == 4);
    for (i = 0; i < 4; i++)
        names[i][0] = 0;
}

static void test_session(void)
{
    static const AssetEntry entries[] = {
        {"texture/desert01.png", HASH_A}, {"data/block/zz_sess.sbl", HASH_B}, {"data/city.sbc", HASH_A},
        {"sound/rifle01.wav", HASH_MISSING}, {"config.txt", HASH_A}, {"texture/twitter01.png", "AAAAAAAA"},
        {"texture/mic.png", "short"}};
    static char names[ASSET_MAX_NAMES][ASSET_NAME_SIZE];
    const AssetSlot *blocks = asset_slot_of_folder("data/block");
    char out[ASSET_PATH_SIZE];
    unsigned before;

    disk_clear();
    asset_core_init(&fake_fs);
    add_mod("zz_a");
    add_mod_file("zz_a", "texture/desert01.png");
    add_mod_file("zz_a", "sound/rifle01.wav");
    add_mod_file("zz_a", "model/zzmod.csm");
    add_mod_file("zz_a", "data/block/zz_newblock.sbl");
    disk_add("overrosa/cache/" HASH_A, "x");
    disk_add("overrosa/cache/" HASH_B, "x");
    mods("zz_a", NULL);
    check("no session", !asset_core_session_active());
    check("add without a session", asset_core_session_add("zz_s", entries, 1) == 0);
    before = asset_core_generation();
    asset_core_session_begin();
    check("session on", asset_core_session_active() && asset_core_generation() != before);
    check("session add", asset_core_session_add("zz_s", entries, (int)(sizeof entries / sizeof entries[0])) == 1);
    check("session mod count", asset_core_session_mod_count() == 1);
    check("session same id", asset_core_session_add("ZZ_S", entries, 1) == 0);
    check("session bad id", asset_core_session_add("a/b", entries, 1) == 0 && asset_core_session_add("", entries, 1) == 0);
    check("session too many entries", asset_core_session_add("zz_big", entries, ASSET_MAX_ENTRIES + 1) == 0);
    path_check("session texture", "texture/desert01.png", 1, "overrosa/cache/" HASH_A);
    path_check("session block", "data/block/zz_sess.sbl", 1, "overrosa/cache/" HASH_B);
    path_check("session city", "data/city.sbc", 1, "overrosa/cache/" HASH_A);
    path_check("session file missing from the cache falls back", "sound/rifle01.wav", 1,
               "overrosa/mods/zz_a/sound/rifle01.wav");
    path_check("session path with no slot", "config.txt", 0, "config.txt");
    path_check("session upper case hash", "texture/twitter01.png", 0, "texture/twitter01.png");
    path_check("session short hash", "texture/mic.png", 0, "texture/mic.png");
    path_check("local world file is off in a session", "data/block/zz_newblock.sbl", 0, "data/block/zz_newblock.sbl");
    path_check("local cosmetic file stays on", "model/zzmod.csm", 1, "overrosa/mods/zz_a/model/zzmod.csm");
    strcpy(names[0], "alpha.sbl");
    check("names in a session", asset_core_add_names(blocks, names, 1, 100) == 2 && strcmp(names[1], "zz_sess.sbl") == 0);
    {
        static const char hash[] = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
        char path[ASSET_PATH_SIZE];
        const unsigned generation = asset_core_generation();

        check("session: no records at the start", !asset_core_records_file(path, sizeof path));
        check("session: a wrong hash of the records", !asset_core_session_records("../../x") && !asset_core_records_file(path, sizeof path));
        check("session: the records file is in the cache", asset_core_session_records(hash) && asset_core_records_file(path, sizeof path) &&
                                                               strcmp(path + strlen(path) - 64, hash) == 0 && asset_core_generation() != generation);
        check("session: a path that is too long", !asset_core_records_file(path, 20));
        asset_core_session_end();
        check("session: the records go with it", !asset_core_records_file(path, sizeof path) && !asset_core_session_records(hash));
    }
    check("session ended", !asset_core_session_active() && asset_core_session_mod_count() == 0);
    path_check("after the session: local texture", "texture/desert01.png", 1, "overrosa/mods/zz_a/texture/desert01.png");
    path_check("after the session: local world file", "data/block/zz_newblock.sbl", 1,
               "overrosa/mods/zz_a/data/block/zz_newblock.sbl");
    path_check("after the session: nothing from the cache", "data/city.sbc", 0, "data/city.sbc");
    (void)out;
}

static void test_world(void)
{
    disk_clear();
    asset_core_init(&fake_fs);
    disk_add("data/texture/redbricks.png", "x");
    check("city is world", asset_core_is_world_path("data/city.sbc"));
    check("building is world", asset_core_is_world_path("data/building/a.sbb"));
    check("block is world", asset_core_is_world_path("data/block/a.sbl"));
    check("a new material picture is world", asset_core_is_world_path("data/texture/new.png"));
    check("a game material picture is not world", !asset_core_is_world_path("data/texture/redbricks.png"));
    check("texture is not world", !asset_core_is_world_path("texture/desert01.png"));
    check("sound is not world", !asset_core_is_world_path("sound/a.wav"));
    check("model is not world", !asset_core_is_world_path("model/a.csm"));
    check("a picture next to a model is a slot, and not world", asset_path_is_slot("model/ds_0.png") && asset_path_is_slot("model/ds_0_skin1.png") &&
                                                                   !asset_core_is_world_path("model/ds_0.png"));
    check("another file next to a model is no slot", !asset_path_is_slot("model/ds.ini") && !asset_path_is_slot("model/ds_0.jpg"));
    check("no slot is not world", !asset_core_is_world_path("config.txt") && !asset_core_is_world_path(NULL));
}

static void test_big_mod(void)
{
    char path[ASSET_PATH_SIZE];
    char out[ASSET_PATH_SIZE];
    int i;

    disk_clear();
    asset_core_init(&fake_fs);
    add_mod("zz_big");
    for (i = 0; i < ASSET_MAX_ENTRIES + 500; i++) {
        snprintf(path, sizeof path, "texture/t%06d.png", i);
        add_mod_file("zz_big", path);
    }
    check("big mod", mods("zz_big", NULL) == 1);
    check("a file inside the limit", path_of("texture/t000001.png", out) == 1);
    /* The first ASSET_MAX_ENTRIES files that the disk lists are kept. */
    check("a file past the limit", path_of("texture/t065999.png", out) == 0);
}

/* The registries of new assets: the local mods give the numbers without a session, the whole offer gives
 * them in a session, and a number reads the file of its own mod. */
static void test_registries(void)
{
    typedef struct OfferedFile {
        char path[ASSET_PATH_SIZE];
    } OfferedFile;
    static const OfferedFile taken_files[] = {{"sound/zz_bell.wav"}, {"texture/zz_flag.png"}};
    static const OfferedFile left_files[] = {{"sound/zz_alarm.wav"}};
    static const AssetEntry taken_entries[] = {{"sound/zz_bell.wav", HASH_A}, {"texture/zz_flag.png", HASH_B}};
    AssetRegistryMod order[2];
    char out[ASSET_PATH_SIZE];
    const AssetRegistry *sounds;

    disk_clear();
    asset_core_init(&fake_fs);
    add_mod("zz_a");
    add_mod_file("zz_a", "sound/zz_siren.wav");
    add_mod_file("zz_a", "sound/rifle01.wav");
    add_mod_file("zz_a", "model/zz_crate.csm");
    add_mod("zz_b");
    add_mod_file("zz_b", "sound/zz_siren.wav");
    disk_add("overrosa/cache/" HASH_A, "x");
    disk_add("overrosa/cache/" HASH_B, "x");
    mods("zz_a", "zz_b");
    sounds = asset_core_registry(ASSET_KIND_SOUND);
    check("local: two new sounds, the base name is a slot", sounds != NULL && sounds->count == 2);
    check("local: the first mod first", asset_registry_find_key(sounds, "zz_a:zz_siren") == ASSET_SOUND_FIRST &&
                                            asset_registry_find_key(sounds, "zz_b:zz_siren") == ASSET_SOUND_FIRST + 1);
    check("local: a number reads the file of its own mod",
          asset_core_registry_file(ASSET_KIND_SOUND, ASSET_SOUND_FIRST, out, sizeof out) == 1 &&
              strcmp(out, "overrosa/mods/zz_a/sound/zz_siren.wav") == 0);
    check("local: the same name of the next mod",
          asset_core_registry_file(ASSET_KIND_SOUND, ASSET_SOUND_FIRST + 1, out, sizeof out) == 1 &&
              strcmp(out, "overrosa/mods/zz_b/sound/zz_siren.wav") == 0);
    check("local: a model gets a number", asset_core_registry_file(ASSET_KIND_MODEL, ASSET_MODEL_FIRST, out, sizeof out) == 1);
    check("local: a number with no entry", asset_core_registry_file(ASSET_KIND_SOUND, ASSET_SOUND_FIRST + 2, out, sizeof out) == 0 &&
                                               out[0] == 0);
    check("a bad kind", asset_core_registry(ASSET_KIND_COUNT) == NULL &&
                            asset_core_registry_file(ASSET_KIND_COUNT, 0, out, sizeof out) == 0);
    check("too small a buffer", asset_core_registry_file(ASSET_KIND_SOUND, ASSET_SOUND_FIRST, out, 8) == -1);
    check("no order without a session", asset_core_session_order(order, 0) == 0);

    asset_core_session_begin();
    check("session: no number before the order", asset_core_registry(ASSET_KIND_SOUND)->count == 0);
    /* The player leaves the first mod of the offer out. It still counts for the numbers. */
    order[0].id = "zz_left";
    order[0].paths = left_files;
    order[0].stride = sizeof left_files[0];
    order[0].count = 1;
    order[1].id = "zz_taken";
    order[1].paths = taken_files;
    order[1].stride = sizeof taken_files[0];
    order[1].count = 2;
    check("session: the order", asset_core_session_order(order, 2) == 1);
    check("session: the taken mod", asset_core_session_add("zz_taken", taken_entries, 2) == 1);
    check("session: a mod that the player left out keeps its number",
          asset_registry_find_key(sounds, "zz_left:zz_alarm") == ASSET_SOUND_FIRST &&
              asset_registry_find_key(sounds, "zz_taken:zz_bell") == ASSET_SOUND_FIRST + 1);
    check("session: the local mods add no number", asset_registry_find_key(sounds, "zz_a:zz_siren") == -1);
    check("session: no file for a mod that the player left out",
          asset_core_registry_file(ASSET_KIND_SOUND, ASSET_SOUND_FIRST, out, sizeof out) == 0);
    check("session: the file of a taken mod is in the cache",
          asset_core_registry_file(ASSET_KIND_SOUND, ASSET_SOUND_FIRST + 1, out, sizeof out) == 1 &&
              strcmp(out, "overrosa/cache/" HASH_A) == 0);
    check("session: a texture", asset_core_registry_file(ASSET_KIND_TEXTURE, ASSET_TEXTURE_FIRST, out, sizeof out) == 1 &&
                                    strcmp(out, "overrosa/cache/" HASH_B) == 0);
    asset_core_session_end();
    check("after the session: the local numbers come back",
          asset_registry_find_key(sounds, "zz_a:zz_siren") == ASSET_SOUND_FIRST && sounds->count == 2);
}

int main(void)
{
    test_validation();
    test_one_mod();
    test_lookups_do_not_touch_the_disk();
    test_two_mods();
    test_active_file();
    test_libraries();
    test_many_mods();
    test_names();
    test_session();
    test_world();
    test_big_mod();
    test_registries();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
