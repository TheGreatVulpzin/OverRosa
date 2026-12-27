/* The assets scenario: the asset layer and the mods. It makes mod folders in overrosa/mods, turns
 * them on and off, and checks which file each slot gives, how the name lists grow and which mods
 * the layer refuses. The loaders then read a file of a mod. Included after client_smoke_files.inc
 * (it uses bad_check, bad_failed and bad_load). */
#include <direct.h>
#include "../common/asset_registry.h"
#include "../common/mod_keys.h"
#include "sr_os.h"
#include "textures/loaders.h"
#include "textures/textures.h"
/* game/asset_ids.h: the slot of the model and of the texture of a human. */
int human_model_id(int human);
int human_texture_id(int human);

/* Game functions of other files (src/common/assets.h). */
#define ASSET_PATH_SIZE 192
int asset_path(const char *path, char *out, size_t size);
void *asset_open(const char *path);
int asset_list(const char *folder, int list);
int asset_mods_set(const char *const *ids, int count);
int asset_mods_load(void);
int asset_mod_count(void);
const char *asset_mod_id(int index);
typedef struct AssetEntry {
    const char *path;
    const char *hash;
} AssetEntry;
void asset_session_begin(void);
int asset_session_add(const char *id, const AssetEntry *entries, int count);
void asset_session_end(void);
int asset_session_active(void);
int asset_is_world_path(const char *path);
unsigned asset_generation(void);
int asset_reload_changed(void);
unsigned asset_names_signature(const char *folder);
int world_reload_changed(void);
const AssetRegistry *asset_core_registry(int kind);

static int as_world_result;

static int as_mods_off(void)
{
    const char *none[1] = {0};

    asset_mods_set(none, 0);
    return 0;
}

static void as_world_task(void)
{
    as_world_result = world_reload_changed();
}


/* The texture of the last human: it must come out of the slots above the registries, not out of the list of the base. */
static int hs_texture, hs_width;

static void hs_task(void)
{
    int top = SR_HUMAN_CAPACITY - 1;
    Human *human = &sr_data_human[top];
    int was_active = human->active, was_team = human->team;

    human->active = 1;
    human->team = -1;
    cl_data_texture_human[top].team = 12345;
    generatehumantexture(top);
    hs_texture = human_texture_id(top);
    hs_width = cl_data_texture[hs_texture].width;
    human->active = was_active;
    human->team = was_team;
}

static int as_reloaded;

static void as_reload_task(void)
{
    as_reloaded = asset_reload_changed();
}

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

/* A small valid city: 2 intersections, some streets between them, no buildings. */
static int as_make_city(const char *path, int streets)
{
    static unsigned char tiles[1024 * 1024];
    FILE *file;
    int version = 6, count, i;
    int intersections[6] = {0, 5, 0, 8, 5, 0};
    int street[5] = {0, 1, 0, 1, 1};
    char name[32] = {0};
    char folder[ASSET_PATH_SIZE];
    size_t slash;

    snprintf(folder, sizeof folder, "%s", path);
    for (slash = strlen(folder); slash > 0 && folder[slash - 1] != '/'; slash--)
        ;
    if (slash > 0) {
        folder[slash - 1] = 0;
        as_mkdirs(folder);
    }
    file = fopen(path, "wb");
    if (!file)
        return 0;
    fwrite(&version, 4, 1, file);
    count = 2;
    fwrite(&count, 4, 1, file);
    fwrite(intersections, 4, 6, file);
    fwrite(&streets, 4, 1, file);
    for (i = 0; i < streets; i++) {
        fwrite(street, 4, 5, file);
        fwrite(name, 1, sizeof name, file);
    }
    fwrite(tiles, 1, sizeof tiles, file);
    count = 0;
    fwrite(&count, 4, 1, file);
    fclose(file);
    return 1;
}

/* A mod folder with a manifest. The id of the manifest can differ from the folder name. */
static void as_manifest(const char *folder, const char *id, int format)
{
    char path[ASSET_PATH_SIZE], text[128];

    snprintf(path, sizeof path, "overrosa/mods/%s", folder);
    as_mkdirs(path);
    snprintf(path, sizeof path, "overrosa/mods/%s/mod.ini", folder);
    snprintf(text, sizeof text, "id=%s\r\nname=Test mod\r\nversion=1\r\nformat=%d\r\n", id, format);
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

    int desert_width = cl_data_texture[sr_data_texturelist.desert].width;
    int ak_model = sr_data_modellist.item[0];
    int default_ak_tris = cl_data_model[ak_model].num_tris;
    int half_brown_width = cl_data_texture[sr_data_texturelist.half_brown].width;

    _mkdir("model");
    remove("overrosa/mods/active.txt");
    asset_mods_set(none, 0);
    base_count = asset_list("data/block", 0);
    bad_check("asset-base-blocks", 1, base_count > 0 && base_count < AS_NAMES - 2);
    memcpy(base_names, sr_data_filelist.list[0].name, (size_t)(base_count + 1) * AS_NAME_SIZE);
    snprintf(first_block, sizeof first_block, "%s", base_names[0]);

    /* The mods. zz_a holds one file of each slot, zz_b changes one texture. */
    as_manifest("zz_a", "zz_a", MOD_FORMAT);
    as_manifest("zz_b", "zz_b", MOD_FORMAT);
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
    as_copy("model/ok.csm", "overrosa/mods/zz_a/model/item_ak47.csm");
    as_copy("texture/twitter01.png", "overrosa/mods/zz_b/texture/desert01.png");
    /* Mods that the layer refuses. */
    as_manifest("zz_badid", "zz_other", MOD_FORMAT);
    as_manifest("zz_scripts", "zz_scripts", MOD_FORMAT);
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

    /* A texture that came from a file loads again when the mod starts, and again when it stops. */
    bad_check("asset-reload-run", 1, run_on_main(as_reload_task));
    bad_check("asset-reload-count", 1, as_reloaded >= 1);
    bad_check("asset-reload-mod-size", 1, cl_data_texture[sr_data_texturelist.desert].width == mic_width);
    as_mods(NULL, NULL);
    bad_check("asset-reload-back-run", 1, run_on_main(as_reload_task));
    bad_check("asset-reload-back-size", desert_width, cl_data_texture[sr_data_texturelist.desert].width);
    bad_check("asset-reload-idle", 0, (run_on_main(as_reload_task), as_reloaded));

    /* A model slot: the file of the mod replaces the default model, and the default comes back. */
    bad_check("asset-model-default", 1, default_ak_tris > 2);
    as_mods("zz_a", NULL);
    bad_check("asset-model-run", 1, run_on_main(as_reload_task));
    bad_check("asset-model-mod", 2, cl_data_model[ak_model].num_tris);
    bad_check("asset-model-idle", 0, (run_on_main(as_reload_task), as_reloaded));
    as_mods(NULL, NULL);
    bad_check("asset-model-back-run", 1, run_on_main(as_reload_task));
    bad_check("asset-model-back", default_ak_tris, cl_data_model[ak_model].num_tris);

    /* A generated texture: the picture of a mod replaces it, and the generated one comes back. */
    bad_check("asset-generated-default", 128, half_brown_width);
    as_copy("texture/mic.png", "overrosa/mods/zz_a/texture/gen_half_brown.png");
    as_mods("zz_a", NULL);
    bad_check("asset-generated-run", 1, run_on_main(as_reload_task));
    bad_check("asset-generated-mod", mic_width, cl_data_texture[sr_data_texturelist.half_brown].width);
    as_mods(NULL, NULL);
    bad_check("asset-generated-back-run", 1, run_on_main(as_reload_task));
    bad_check("asset-generated-back", half_brown_width, cl_data_texture[sr_data_texturelist.half_brown].width);
    as_mods("zz_a", NULL);

    /* A new sound of a mod gets a number of the sound registry, loads, and goes away with the mod. The base
     * sounds below the free range do not change. */
    {
        int number, base_loaded = cl_data_sound_buffers[sr_data_soundlist.shot_rifle].loaded;

        bad_check("asset-registry-audio", 1, cl_data_audio_enabled != 0);
        as_copy("sound/rifle01.wav", "overrosa/mods/zz_a/sound/zz_siren.wav");
        as_mods("zz_a", NULL);
        bad_check("asset-registry-sound-run", 1, run_on_main(as_reload_task));
        number = asset_registry_find_key(asset_core_registry(ASSET_KIND_SOUND), "zz_a:zz_siren");
        bad_check("asset-registry-sound-number", ASSET_SOUND_FIRST, number);
        bad_check("asset-registry-sound-first-free", 1, sr_data_soundlist.num_sounds <= ASSET_SOUND_FIRST);
        bad_check("asset-registry-sound-loaded", 1, number >= 0 && cl_data_sound_buffers[number].loaded != 0);
        bad_check("asset-registry-base-name", -1,
                  asset_registry_find_key(asset_core_registry(ASSET_KIND_SOUND), "zz_a:rifle01"));
        bad_check("asset-registry-sound-idle", 0, (run_on_main(as_reload_task), as_reloaded));
        as_mods(NULL, NULL);
        bad_check("asset-registry-sound-gone-run", 1, run_on_main(as_reload_task));
        bad_check("asset-registry-sound-gone", 0, cl_data_sound_buffers[ASSET_SOUND_FIRST].loaded);
        bad_check("asset-registry-sound-base", base_loaded, cl_data_sound_buffers[sr_data_soundlist.shot_rifle].loaded);
        remove("overrosa/mods/zz_a/sound/zz_siren.wav");
        as_mods("zz_a", NULL);
    }

    /* A new picture of a mod gets a number of the texture registry above the textures of the base, and
     * becomes one clear pixel when the mod stops. */
    {
        int number;

        as_copy("texture/mic.png", "overrosa/mods/zz_a/texture/zz_flag.png");
        as_mods("zz_a", NULL);
        bad_check("asset-registry-texture-run", 1, run_on_main(as_reload_task));
        number = asset_registry_find_key(asset_core_registry(ASSET_KIND_TEXTURE), "zz_a:zz_flag");
        bad_check("asset-registry-texture-number", ASSET_TEXTURE_FIRST, number);
        bad_check("asset-registry-texture-above-base", 1, sr_data_texturelist.count <= ASSET_TEXTURE_FIRST);
        bad_check("asset-registry-texture-loaded", mic_width, number >= 0 ? cl_data_texture[number].width : -1);
        bad_check("asset-registry-texture-idle", 0, (run_on_main(as_reload_task), as_reloaded));
        as_mods(NULL, NULL);
        bad_check("asset-registry-texture-gone-run", 1, run_on_main(as_reload_task));
        bad_check("asset-registry-texture-gone", 1, cl_data_texture[ASSET_TEXTURE_FIRST].width);
        bad_check("asset-registry-texture-base", desert_width, cl_data_texture[sr_data_texturelist.desert].width);
        remove("overrosa/mods/zz_a/texture/zz_flag.png");
        as_mods("zz_a", NULL);
    }

    /* A model that comes from a file only gets a number of the model registry above the models of the
     * base, and becomes empty when the mod stops. The model slots do not change. */
    {
        int number;

        as_copy("model/ok.csm", "overrosa/mods/zz_a/model/zz_crate.csm");
        as_mods("zz_a", NULL);
        bad_check("asset-registry-model-run", 1, run_on_main(as_reload_task));
        number = asset_registry_find_key(asset_core_registry(ASSET_KIND_MODEL), "zz_a:zz_crate");
        /* zzmod.csm of the same mod comes after zz_crate.csm in the order of the names. */
        bad_check("asset-registry-model-number", ASSET_MODEL_FIRST, number);
        bad_check("asset-registry-model-second", ASSET_MODEL_FIRST + 1,
                  asset_registry_find_key(asset_core_registry(ASSET_KIND_MODEL), "zz_a:zzmod"));
        bad_check("asset-registry-model-slot", -1,
                  asset_registry_find_key(asset_core_registry(ASSET_KIND_MODEL), "zz_a:item_ak47"));
        bad_check("asset-registry-model-above-base", 1, sr_data_modellist.count <= ASSET_MODEL_FIRST);
        bad_check("asset-registry-model-loaded", 2, number >= 0 ? cl_data_model[number].num_tris : -1);
        bad_check("asset-registry-model-slot-mod", 2, cl_data_model[ak_model].num_tris);
        bad_check("asset-registry-model-idle", 0, (run_on_main(as_reload_task), as_reloaded));
        as_mods(NULL, NULL);
        bad_check("asset-registry-model-gone-run", 1, run_on_main(as_reload_task));
        bad_check("asset-registry-model-gone", 0, cl_data_model[ASSET_MODEL_FIRST].num_tris);
        bad_check("asset-registry-model-slot-back", default_ak_tris, cl_data_model[ak_model].num_tris);
        remove("overrosa/mods/zz_a/model/zz_crate.csm");
        as_mods("zz_a", NULL);
    }

    /* The humans above the slots of the base (256 models, 512 textures) have a model and a texture of their own in the
     * part of the tables above the registries. The ids do not meet the registries or each other. */
    {
        int top = SR_HUMAN_CAPACITY - 1;

        bad_check("human-model-base", sr_data_modellist.human[5], human_model_id(5));
        bad_check("human-texture-base", sr_data_texturelist.human_textures[5], human_texture_id(5));
        bad_check("human-model-first-extra", CONTENT_MODEL_HUMAN_FIRST, human_model_id(CONTENT_HUMAN_MODELS_BASE));
        bad_check("human-model-last", CONTENT_MODEL_HUMAN_FIRST + CONTENT_HUMAN_MODELS_EXTRA - 1, human_model_id(top));
        bad_check("human-model-inside-table", 1, human_model_id(top) < SR_MODEL_SLOTS);
        bad_check("human-model-above-registry", 1, human_model_id(CONTENT_HUMAN_MODELS_BASE) >= ASSET_MODEL_TABLE);
        bad_check("human-texture-first-extra", CONTENT_TEXTURE_HUMAN_FIRST,
                  human_texture_id(CONTENT_HUMAN_TEXTURES_BASE));
        bad_check("human-texture-inside-table", 1, human_texture_id(top) < SR_GL_TEXTURES);
        bad_check("human-texture-above-registry", 1, human_texture_id(top) >= ASSET_TEXTURE_END);
        bad_check("human-model-made", 1, cl_data_model[human_model_id(0)].num_tris > 0);
        bad_check("human-model-copy", cl_data_model[human_model_id(0)].num_tris, cl_data_model[human_model_id(top)].num_tris);
        bad_check("human-texture-run", 1, run_on_main(hs_task));
        bad_check("human-texture-made", 1, hs_texture == CONTENT_TEXTURE_END - 1 && hs_width > 0);
    }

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

    /* The world files: the city loads again when its file changes, and a change of the block list
     * is reported and not applied. */
    {
        int base_streets, mod_state = as_mods_off();
        unsigned base_signature;

        (void)mod_state;
        base_streets = sr_data_level_editor.num_streets;
        base_signature = asset_names_signature("data/block");

        as_manifest("zz_w", "zz_w", MOD_FORMAT);
        bad_check("asset-city-file", 1, as_make_city("overrosa/mods/zz_w/data/city.sbc", 1));
        bad_check("asset-signature-folder", 0, (int)asset_names_signature("data"));
        as_mods("zz_w", NULL);
        bad_check("asset-world-run", 1, run_on_main(as_world_task));
        bad_check("asset-world-changed", 1, as_world_result);
        bad_check("asset-world-city", 1, sr_data_level_editor.num_streets);
        bad_check("asset-world-idle", 0, (run_on_main(as_world_task), as_world_result));
        as_mods(NULL, NULL);
        bad_check("asset-world-back-run", 1, run_on_main(as_world_task));
        bad_check("asset-world-back", base_streets, sr_data_level_editor.num_streets);
        as_mods("zz_a", NULL);
        bad_check("asset-signature-mod", 1, asset_names_signature("data/block") != base_signature);
        bad_check("asset-world-blocks-run", 1, run_on_main(as_world_task));
        bad_check("asset-world-blocks", -1, as_world_result);
        bad_check("asset-world-blocks-kept", base_streets, sr_data_level_editor.num_streets);
        as_mods(NULL, NULL);
        bad_check("asset-signature-back", 1, asset_names_signature("data/block") == base_signature);
        bad_check("asset-world-ok-run", 1, run_on_main(as_world_task));
        bad_check("asset-world-ok", 0, as_world_result);
    }

    /* The session layer: files in the cache, by hash. */
    {
        static const char hash_a[] = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
        static const char hash_b[] = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
        static const char hash_c[] = "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc";
        static const char hash_missing[] = "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd";
        static const char hash_upper[] = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
        const AssetEntry entries[] = {
            {"texture/desert01.png", hash_a},
            {"data/block/zz_sess.sbl", hash_b},
            {"data/city.sbc", hash_c},
            {"sound/rifle01.wav", hash_missing},
            {"config.txt", hash_a},
            {"texture/twitter01.png", hash_upper},
            {"texture/mic.png", "short"},
        };

        as_copy("texture/mic.png", "overrosa/cache/" "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
        as_copy(source, "overrosa/cache/" "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
        as_copy("data/city.sbc", "overrosa/cache/" "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc");
        as_mods("zz_a", NULL);
        bad_check("asset-session-off", 0, asset_session_active());
        asset_session_begin();
        bad_check("asset-session-on", 1, asset_session_active());
        bad_check("asset-session-add", 1, asset_session_add("zz_s", entries, (int)(sizeof entries / sizeof entries[0])));
        bad_check("asset-session-duplicate", 0, asset_session_add("zz_s", entries, 1));
        bad_check("asset-session-bad-id", 0, asset_session_add("a/b", entries, 1));
        as_path_check("session-texture", "texture/desert01.png", 1, "overrosa/cache/aaaaaaaa");
        as_path_check("session-block", "data/block/zz_sess.sbl", 1, "overrosa/cache/bbbbbbbb");
        as_path_check("session-city", "data/city.sbc", 1, "overrosa/cache/cccccccc");
        /* A file that is not in the cache, a path with no slot and a bad hash give the layer below. */
        as_path_check("session-missing-file", "sound/rifle01.wav", 1, "overrosa/mods/zz_a/sound/rifle01.wav");
        as_path_check("session-no-slot", "config.txt", 0, "config.txt");
        as_path_check("session-bad-hash", "texture/twitter01.png", 0, "texture/twitter01.png");
        as_path_check("session-short-hash", "texture/mic.png", 0, "texture/mic.png");
        /* The world files of the local mod are off while the session is on. */
        as_path_check("session-local-world", "data/block/zz_newblock.sbl", 0, "data/block/zz_newblock.sbl");
        as_path_check("session-local-model", "model/zzmod.csm", 1, "overrosa/mods/zz_a/model/zzmod.csm");
        count = asset_list("data/block", 0);
        bad_check("asset-session-list-count", base_count + 1, count);
        bad_check("asset-session-list-new", 0, strcmp(sr_data_filelist.list[0].name[base_count], "zz_sess"));
        bad_check("asset-session-world-class", 1, asset_is_world_path("data/block/zz_newblock.sbl") &&
                                                 asset_is_world_path("data/city.sbc") &&
                                                 asset_is_world_path("data/texture/zzmat.png") &&
                                                 !asset_is_world_path("texture/desert01.png") &&
                                                 !asset_is_world_path("sound/rifle01.wav") &&
                                                 !asset_is_world_path("data/texture/redbricks.png") &&
                                                 !asset_is_world_path("config.txt"));
        asset_session_end();
        bad_check("asset-session-ended", 0, asset_session_active());
        as_path_check("session-gone-texture", "texture/desert01.png", 1, "overrosa/mods/zz_a/texture/desert01.png");
        as_path_check("session-gone-world", "data/block/zz_newblock.sbl", 1, "overrosa/mods/zz_a/data/block/zz_newblock.sbl");
        bad_check("asset-session-gone-list", base_count + 1, asset_list("data/block", 0));
        {
            unsigned before = asset_generation();

            as_mods(NULL, NULL);
            bad_check("asset-generation", 1, asset_generation() != before);
        }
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
