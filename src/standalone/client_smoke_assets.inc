/* The assets scenario: the asset layer and the mods. It makes mod folders in overrosa/mods, turns
 * them on and off, and checks which file each slot gives, how the name lists grow and which mods
 * the layer refuses. The loaders then read a file of a mod. Included after client_smoke_files.inc
 * (it uses bad_check, bad_failed and bad_load). */
#include <direct.h>
#include "sr_os.h"
#include "textures/loaders.h"

/* Game functions of other files (src/common/assets.h). */
#define ASSET_PATH_SIZE 192
int asset_path(const char *path, char *out, size_t size);
void *asset_open(const char *path);
int asset_list(const char *folder, int list);
int asset_mods_set(const char *const *ids, int count);
int asset_mods_load(void);
int asset_mod_count(void);
const char *asset_mod_id(int index);

enum { AS_NAMES = 1024, AS_NAME_SIZE = 64 };

static void as_mkdirs(const char *path)
{
    char part[ASSET_PATH_SIZE];
    size_t i;

    for (i = 0; path[i] && i + 1 < sizeof part; i++) {
        part[i] = path[i];
        if (path[i] == '/') {
            part[i] = 0;
            _mkdir(part);
            part[i] = '/';
        }
    }
    part[i] = 0;
    _mkdir(part);
}

/* Copy a file. The folder of the target is made first. Return 1 when the copy is complete. */
static int as_copy(const char *from, const char *to)
{
    char folder[ASSET_PATH_SIZE];
    unsigned char buffer[4096];
    FILE *in, *out;
    size_t got, slash;

    snprintf(folder, sizeof folder, "%s", to);
    for (slash = strlen(folder); slash > 0 && folder[slash - 1] != '/'; slash--)
        ;
    if (slash > 0) {
        folder[slash - 1] = 0;
        as_mkdirs(folder);
    }
    in = fopen(from, "rb");
    out = in ? fopen(to, "wb") : NULL;
    if (!in || !out) {
        if (in) fclose(in);
        return 0;
    }
    while ((got = fread(buffer, 1, sizeof buffer, in)) > 0)
        fwrite(buffer, 1, got, out);
    fclose(in);
    fclose(out);
    return 1;
}

static int as_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");

    if (!file)
        return 0;
    fputs(text, file);
    fclose(file);
    return 1;
}

/* A mod folder with a manifest. The id of the manifest can differ from the folder name. */
static void as_manifest(const char *folder, const char *id, int api)
{
    char path[ASSET_PATH_SIZE], text[128];

    snprintf(path, sizeof path, "overrosa/mods/%s", folder);
    as_mkdirs(path);
    snprintf(path, sizeof path, "overrosa/mods/%s/mod.ini", folder);
    snprintf(text, sizeof text, "id=%s\r\nname=Test mod\r\nversion=1\r\nmin_api=%d\r\n", id, api);
    as_text(path, text);
}

/* The path that the layer gives, and the answer of asset_path. */
static int as_path(const char *game_path, char *out)
{
    return asset_path(game_path, out, ASSET_PATH_SIZE);
}

static void as_path_check(const char *label, const char *game_path, int expected_mod, const char *expected_start)
{
    char path[ASSET_PATH_SIZE], name[96];
    int result = as_path(game_path, path);

    snprintf(name, sizeof name, "asset-%s-answer", label);
    bad_check(name, expected_mod, result);
    snprintf(name, sizeof name, "asset-%s-path", label);
    bad_check(name, 1, strncmp(path, expected_start, strlen(expected_start)) == 0);
}

static unsigned as_first_word(const char *game_path)
{
    unsigned word = 0;
    void *file = asset_open(game_path);

    if (file) {
        os_fread(&word, 4, 1, file);
        os_fclose(file);
    }
    return word;
}

static void as_mods(const char *a, const char *b)
{
    const char *ids[2];
    int count = 0;

    if (a) ids[count++] = a;
    if (b) ids[count++] = b;
    asset_mods_set(ids, count);
}

static int assetfiles(void)
{
    static char base_names[AS_NAMES][AS_NAME_SIZE];
    static uint32_t mic_pixels[4096 * 4096 / 16];
    const char *none[1] = {0};
    const char *bad_ids[] = {"zz_badid", "zz_scripts", "zz_future", "zz_noini", "..", "a/b", "zz_missing", ""};
    char path[ASSET_PATH_SIZE], source[ASSET_PATH_SIZE], first_block[AS_NAME_SIZE];
    int base_count, count, i, mic_width, mic_height, ok_pixels;

    _mkdir("model");
    remove("overrosa/mods/active.txt");
    asset_mods_set(none, 0);
    base_count = asset_list("data/block", 0);
    bad_check("asset-base-blocks", 1, base_count > 0 && base_count < AS_NAMES - 2);
    memcpy(base_names, sr_data_filelist.list[0].name, (size_t)(base_count + 1) * AS_NAME_SIZE);
    snprintf(first_block, sizeof first_block, "%s", base_names[0]);

    /* The mods. zz_a holds one file of each slot, zz_b changes one texture. */
    as_manifest("zz_a", "zz_a", 1);
    as_manifest("zz_b", "zz_b", 1);
    snprintf(source, sizeof source, "data/block/%s.sbl", first_block);
    as_copy("texture/mic.png", "overrosa/mods/zz_a/texture/desert01.png");
    as_copy("texture/mic.png", "overrosa/mods/zz_a/data/texture/zzmat.png");
    as_copy("sound/rifle01.wav", "overrosa/mods/zz_a/sound/rifle01.wav");
    as_copy(source, "overrosa/mods/zz_a/data/block/zz_newblock.sbl");
    snprintf(path, sizeof path, "overrosa/mods/zz_a/data/block/%s.sbl", first_block);
    as_copy(source, path);
    as_copy("data/building/apartment1.sbb", "overrosa/mods/zz_a/data/building/zzmod.sbb");
    as_copy("data/city.sbc", "overrosa/mods/zz_a/data/city.sbc");
    bad_model("ok.csm", "CSMo", 1, 4, 2, 4, 2, BAD_PLAIN);
    as_copy("model/ok.csm", "overrosa/mods/zz_a/model/zzmod.csm");
    as_copy("texture/twitter01.png", "overrosa/mods/zz_b/texture/desert01.png");
    /* Mods that the layer refuses. */
    as_manifest("zz_badid", "zz_other", 1);
    as_manifest("zz_scripts", "zz_scripts", 1);
    as_mkdirs("overrosa/mods/zz_scripts/scripts");
    as_manifest("zz_future", "zz_future", 99);
    as_mkdirs("overrosa/mods/zz_noini/texture");
    as_copy("texture/mic.png", "overrosa/mods/zz_noini/texture/desert01.png");
    as_copy("texture/mic.png", "overrosa/mods/zz_badid/texture/desert01.png");
    as_copy("texture/mic.png", "overrosa/mods/zz_scripts/texture/desert01.png");
    as_copy("texture/mic.png", "overrosa/mods/zz_future/texture/desert01.png");

    /* No mod: every slot gives its game file. */
    as_path_check("off-texture", "texture/desert01.png", 0, "texture/desert01.png");
    bad_check("asset-off-count", 0, asset_mod_count());

    /* Refused mods, alone and in a row. */
    for (i = 0; i < (int)(sizeof bad_ids / sizeof bad_ids[0]); i++) {
        char label[64];

        as_mods(bad_ids[i], NULL);
        snprintf(label, sizeof label, "asset-refuse-%d", i);
        bad_check(label, 0, asset_mod_count());
        as_path_check("refused", "texture/desert01.png", 0, "texture/desert01.png");
    }
    asset_mods_set(bad_ids, (int)(sizeof bad_ids / sizeof bad_ids[0]));
    bad_check("asset-refuse-all", 0, asset_mod_count());

    /* One mod: each slot gives the file of the mod, and a slot without a file gives the game file. */
    as_mods("zz_a", NULL);
    bad_check("asset-one-count", 1, asset_mod_count());
    as_path_check("texture", "texture/desert01.png", 1, "overrosa/mods/zz_a/texture/desert01.png");
    as_path_check("material", "data/texture/zzmat.png", 1, "overrosa/mods/zz_a/data/texture/zzmat.png");
    as_path_check("sound", "sound/rifle01.wav", 1, "overrosa/mods/zz_a/sound/rifle01.wav");
    as_path_check("model", "model/zzmod.csm", 1, "overrosa/mods/zz_a/model/zzmod.csm");
    as_path_check("building", "data/building/zzmod.sbb", 1, "overrosa/mods/zz_a/data/building/zzmod.sbb");
    as_path_check("block", "data/block/zz_newblock.sbl", 1, "overrosa/mods/zz_a/data/block/zz_newblock.sbl");
    as_path_check("city", "data/city.sbc", 1, "overrosa/mods/zz_a/data/city.sbc");
    as_path_check("not-in-mod", "texture/twitter01.png", 0, "texture/twitter01.png");
    /* A path that names no slot is never replaced, even when the mod has the file. */
    as_copy("texture/mic.png", "overrosa/mods/zz_a/config.txt");
    as_copy("texture/mic.png", "overrosa/mods/zz_a/shader/main.glvs");
    as_copy("texture/mic.png", "overrosa/mods/zz_a/texture/sub/x.png");
    as_path_check("config", "config.txt", 0, "config.txt");
    as_path_check("shader", "shader/main.glvs", 0, "shader/main.glvs");
    as_path_check("subfolder", "texture/sub/x.png", 0, "texture/sub/x.png");
    as_path_check("dots", "texture/../config.txt", 0, "texture/../config.txt");
    as_path_check("extension", "texture/desert01.txt", 0, "texture/desert01.txt");
    as_path_check("other-city", "data/zzcity.sbc", 0, "data/zzcity.sbc");
    /* A path that is too long for the buffer is an error. */
    {
        char tiny[8];

        bad_check("asset-too-long", -1, asset_path("texture/desert01.png", tiny, sizeof tiny));
    }
    bad_check("asset-open-mod", 1, as_first_word("texture/desert01.png") == as_first_word("texture/mic.png"));

    /* The name lists: the game names keep their places and the new names follow. */
    count = asset_list("data/block", 0);
    bad_check("asset-list-count", base_count + 1, count);
    for (i = 0; i < base_count; i++)
        if (strcmp(sr_data_filelist.list[0].name[i], base_names[i]) != 0)
            break;
    bad_check("asset-list-order", base_count, i);
    bad_check("asset-list-new", 0, strcmp(sr_data_filelist.list[0].name[base_count], "zz_newblock"));
    count = asset_list("data/texture", 1);
    bad_check("asset-list-material", 1, count > 0 && strcmp(sr_data_filelist.list[1].name[count - 1], "zzmat") == 0);
    bad_check("asset-list-bad-folder", -1, asset_list("data", 0));
    bad_check("asset-list-city-folder", -1, asset_list("shader", 0));
    bad_check("asset-list-bad-number", -1, asset_list("data/block", 99));

    /* The loaders read the files of the mod. */
    bad_load("zzmod.csm", 1);
    mic_width = 0;
    as_mods(NULL, NULL);
    loadimage("texture/mic.png");
    mic_width = cl_data_image.width;
    mic_height = cl_data_image.height;
    ok_pixels = mic_width > 0 && (size_t)mic_width * mic_height <= sizeof mic_pixels / sizeof mic_pixels[0];
    bad_check("asset-mic-size", 1, ok_pixels);
    if (ok_pixels)
        memcpy(mic_pixels, cl_data_image.pixels, (size_t)mic_width * mic_height * 4);
    loadimage("texture/desert01.png");
    bad_check("asset-image-base-differs", 1, cl_data_image.width != mic_width || cl_data_image.height != mic_height);
    as_mods("zz_a", NULL);
    bad_check("asset-image-mod", 1, loadimage("texture/desert01.png") && cl_data_image.width == mic_width &&
                                         cl_data_image.height == mic_height && ok_pixels &&
                                         memcmp(mic_pixels, cl_data_image.pixels, (size_t)mic_width * mic_height * 4) == 0);
    sr_data_blocktemp.num_surfaces = -1;
    loadblock(first_block);
    count = sr_data_blocktemp.num_surfaces;
    sr_data_blocktemp.num_surfaces = -1;
    loadblock("zz_newblock");
    bad_check("asset-block-mod", 1, count >= 0 && sr_data_blocktemp.num_surfaces == count);

    /* Back to the game: the loaders do not find the files of the mod. */
    as_mods(NULL, NULL);
    bad_check("asset-clear-count", 0, asset_mod_count());
    bad_load("zzmod.csm", 0);
    sr_data_blocktemp.num_surfaces = -1;
    loadblock("zz_newblock");
    bad_check("asset-block-gone", -1, sr_data_blocktemp.num_surfaces);
    as_path_check("clear", "texture/desert01.png", 0, "texture/desert01.png");
    bad_check("asset-clear-list", base_count, asset_list("data/block", 0));

    /* Two mods: the later one wins, and the order of the ids decides. */
    as_mods("zz_a", "zz_b");
    bad_check("asset-two-count", 2, asset_mod_count());
    as_path_check("two", "texture/desert01.png", 1, "overrosa/mods/zz_b/texture/desert01.png");
    as_path_check("two-fallback", "sound/rifle01.wav", 1, "overrosa/mods/zz_a/sound/rifle01.wav");
    as_mods("zz_b", "zz_a");
    as_path_check("two-reverse", "texture/desert01.png", 1, "overrosa/mods/zz_a/texture/desert01.png");
    as_mods("zz_a", "zz_a");
    bad_check("asset-duplicate", 1, asset_mod_count());
    {
        const char *many[12] = {"zz_a", "zz_b", "zz_a", "zz_b", "zz_a", "zz_b", "zz_a", "zz_b", "zz_a", "zz_b", "zz_a", "zz_b"};

        asset_mods_set(many, 12);
        bad_check("asset-many", 2, asset_mod_count());
    }

    /* The list file. */
    as_text("overrosa/mods/active.txt", "# the mods\r\nzz_a\r\n\r\n  zz_b  \r\nzz_badid\r\n");
    bad_check("asset-active-file", 2, asset_mods_load());
    bad_check("asset-active-first", 0, strcmp(asset_mod_id(0), "zz_a"));
    bad_check("asset-active-second", 0, strcmp(asset_mod_id(1), "zz_b"));
    bad_check("asset-active-range", 1, asset_mod_id(2) == NULL && asset_mod_id(-1) == NULL);
    remove("overrosa/mods/active.txt");
    bad_check("asset-active-missing", 0, asset_mods_load());

    asset_mods_set(none, 0);
    fprintf(stderr, "SMOKE ASSERT assets-all %s\n", bad_failed == 0 ? "PASS" : "FAIL");
    if (bad_failed)
        return fail("the asset layer gave a wrong file or list");
    return shot("assets");
}
