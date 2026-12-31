/* Test of the registries of new assets (src/common/asset_registry.c). It needs no game file and no
 * window. */
#include <stdio.h>
#include <string.h>

#include "asset_registry.h"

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

static AssetRegistry first_run, second_run;

/* A file of a mod as the offer gives it: the path is the first member. */
typedef struct File {
    char path[64];
    int size;
} File;

static void same_order_same_numbers(void)
{
    static const File a[] = {{"sound/siren.wav", 1}, {"sound/horn.wav", 1}, {"texture/flag.png", 1}};
    static const File b[] = {{"sound/bell.wav", 1}};
    /* The same files in another order inside the mod. */
    static const File a_shuffled[] = {{"texture/flag.png", 1}, {"sound/siren.wav", 1}, {"sound/horn.wav", 1}};
    AssetRegistryMod mods[2] = {{"mod.a", a, sizeof a[0], 3}, {"mod.b", b, sizeof b[0], 1}};

    check("build of the first run", asset_registry_build(&first_run, ASSET_KIND_SOUND, mods, 2) == 3);
    check("build of the second run", asset_registry_build(&second_run, ASSET_KIND_SOUND, mods, 2) == 3);
    check("same order gives the same number for mod.a:horn",
          asset_registry_find_key(&first_run, "mod.a:horn") == asset_registry_find_key(&second_run, "mod.a:horn"));
    check("same order gives the same number for mod.b:bell",
          asset_registry_find_key(&first_run, "mod.b:bell") == asset_registry_find_key(&second_run, "mod.b:bell"));
    check("the names of a mod go in order: horn is first",
          asset_registry_find_key(&first_run, "mod.a:horn") == ASSET_SOUND_FIRST);
    check("then siren", asset_registry_find_key(&first_run, "mod.a:siren") == ASSET_SOUND_FIRST + 1);
    check("then the next mod", asset_registry_find_key(&first_run, "mod.b:bell") == ASSET_SOUND_FIRST + 2);
    check("a texture is not a sound", asset_registry_find_key(&first_run, "mod.a:flag") == -1);
    check("the key has no case", asset_registry_find_key(&first_run, "MOD.A:Siren") == ASSET_SOUND_FIRST + 1);
    check("the entry of a number", strcmp(asset_registry_entry(&first_run, ASSET_SOUND_FIRST + 2)->name, "bell") == 0);
    check("no entry below the range", asset_registry_entry(&first_run, ASSET_SOUND_FIRST - 1) == NULL);
    check("no entry above the count", asset_registry_entry(&first_run, ASSET_SOUND_FIRST + 3) == NULL);
    mods[0].paths = a_shuffled;
    check("the order of the files in a mod does not change a number",
          asset_registry_build(&second_run, ASSET_KIND_SOUND, mods, 2) == 3 &&
              asset_registry_find_key(&second_run, "mod.a:siren") == asset_registry_find_key(&first_run, "mod.a:siren") &&
              asset_registry_find_key(&second_run, "mod.b:bell") == asset_registry_find_key(&first_run, "mod.b:bell"));
    check("the texture registry has the texture",
          asset_registry_build(&second_run, ASSET_KIND_TEXTURE, mods, 2) == 1 &&
              asset_registry_find_key(&second_run, "mod.a:flag") == ASSET_TEXTURE_FIRST);
}

static void other_order_other_numbers(void)
{
    static const File a[] = {{"sound/siren.wav", 1}};
    static const File b[] = {{"sound/bell.wav", 1}};
    AssetRegistryMod forward[2] = {{"mod.a", a, sizeof a[0], 1}, {"mod.b", b, sizeof b[0], 1}};
    AssetRegistryMod backward[2] = {{"mod.b", b, sizeof b[0], 1}, {"mod.a", a, sizeof a[0], 1}};

    asset_registry_build(&first_run, ASSET_KIND_SOUND, forward, 2);
    asset_registry_build(&second_run, ASSET_KIND_SOUND, backward, 2);
    check("another order gives another number for mod.a:siren",
          asset_registry_find_key(&first_run, "mod.a:siren") != asset_registry_find_key(&second_run, "mod.a:siren"));
    check("the first mod of the offer gets the first number",
          asset_registry_find_key(&second_run, "mod.b:bell") == ASSET_SOUND_FIRST);
}

static void full_table(void)
{
    static AssetRegistryName names[ASSET_REGISTRY_MAX + 1];
    static char texts[ASSET_REGISTRY_MAX + 1][16];
    const AssetKindInfo *sound = asset_kind_info(ASSET_KIND_SOUND);
    int i;

    for (i = 0; i <= ASSET_REGISTRY_MAX; i++) {
        snprintf(texts[i], sizeof texts[i], "s%d", i);
        names[i].mod = "mod.a";
        names[i].name = texts[i];
    }
    asset_registry_init(&first_run, sound->first, sound->capacity);
    check("the free range of the sounds is the table minus the base", sound->capacity == ASSET_SOUND_TABLE - ASSET_SOUND_FIRST);
    check("a registry that is just full takes the offer",
          asset_registry_offer(&first_run, names, sound->capacity) == sound->capacity);
    check("the last number is the last buffer", asset_registry_find(&first_run, "mod.a", texts[sound->capacity - 1]) ==
                                                    ASSET_SOUND_TABLE - 1);
    check("one name more refuses the whole offer", asset_registry_offer(&first_run, names, sound->capacity + 1) == -1);
    check("a refused offer leaves the registry empty",
          first_run.count == 0 && asset_registry_find(&first_run, "mod.a", "s0") == -1);
    asset_registry_init(&first_run, ASSET_TEXTURE_FIRST, ASSET_REGISTRY_MAX + 100);
    check("the capacity never passes the size of the registry", first_run.capacity == ASSET_REGISTRY_MAX);
    check("a texture registry takes 1024 names", asset_registry_offer(&first_run, names, ASSET_REGISTRY_MAX) == ASSET_REGISTRY_MAX);
    check("and refuses 1025", asset_registry_offer(&first_run, names, ASSET_REGISTRY_MAX + 1) == -1);
    asset_registry_init(&first_run, 0, -5);
    check("a capacity below 0 is 0", first_run.capacity == 0 && asset_registry_offer(&first_run, names, 1) == -1);
    check("an empty offer to an empty registry is no error", asset_registry_offer(&first_run, names, 0) == 0);
}

static void bad_names(void)
{
    static const AssetRegistryName names[] = {
        {"mod.a", "good"}, {"mod.a", "has space"}, {"mod.a", "../up"}, {"mod.a", "con"}, {"mod.a", ""},
        {"bad:id", "x"},   {"mod.a", "a:b"},       {NULL, "x"},        {"mod.a", NULL}, {"mod.a", ".hidden"},
        {"mod.a", "back\\slash"}, {"mod.a", "after"},
    };
    static const File files[] = {{"sound/x y.wav", 1}, {"sound/sub/deep.wav", 1}, {"sound/.wav", 1},
                                 {"sound/ok.WAV", 1},  {"sound/ok2.png", 1},      {"sounds/no.wav", 1},
                                 {"sound/nul.wav", 1}, {"sound/44magnum.wav", 1}, {"sound/RIFLE01.wav", 1}};
    AssetRegistryMod mod = {"mod.a", files, sizeof files[0], (int)(sizeof files / sizeof files[0])};
    char long_name[ASSET_REGISTRY_NAME_SIZE + 8];

    asset_registry_init(&first_run, ASSET_SOUND_FIRST, 209);
    check("bad names are left out", asset_registry_offer(&first_run, names, (int)(sizeof names / sizeof names[0])) == 2);
    check("and counted", first_run.refused == 10);
    check("the good names keep their order", asset_registry_find(&first_run, "mod.a", "good") == ASSET_SOUND_FIRST &&
                                                 asset_registry_find(&first_run, "mod.a", "after") == ASSET_SOUND_FIRST + 1);
    memset(long_name, 'a', sizeof long_name - 1);
    long_name[sizeof long_name - 1] = 0;
    check("a name of 64 characters or more is bad", !asset_registry_name_ok(long_name));
    long_name[ASSET_REGISTRY_NAME_SIZE - 1] = 0;
    check("a name of 63 characters is good", asset_registry_name_ok(long_name));
    check("a key with no separator finds nothing", asset_registry_find_key(&first_run, "mod.a.good") == -1);
    check("a key with an empty mod finds nothing", asset_registry_find_key(&first_run, ":good") == -1);
    check("a NULL key finds nothing", asset_registry_find_key(&first_run, NULL) == -1);
    check("only the good new file of the folder counts", asset_registry_build(&first_run, ASSET_KIND_SOUND, &mod, 1) == 1 &&
                                                            asset_registry_find_key(&first_run, "mod.a:ok") == ASSET_SOUND_FIRST);
    check("a base name replaces a slot and gets no number",
          asset_registry_find_key(&first_run, "mod.a:44magnum") == -1 && asset_registry_find_key(&first_run, "mod.a:rifle01") == -1);
    check("an unknown kind gives an empty registry", asset_registry_build(&first_run, ASSET_KIND_COUNT, &mod, 1) == 0 &&
                                                         first_run.count == 0 && asset_kind_info(ASSET_KIND_COUNT) == NULL);
}

/* A texture can be a PNG or a compressed picture (.dds). The same name in both files is one entry. */
static void compressed_pictures(void)
{
    static const File files[] = {{"texture/flag.png", 1}, {"texture/flag.dds", 1}, {"texture/sky.dds", 1}, {"texture/Sky.png", 1},
                                 {"texture/font01.dds", 1}, {"sound/horn.dds", 1}};
    AssetRegistryMod mod = {"mod.a", files, sizeof files[0], 6};
    char name[ASSET_REGISTRY_NAME_SIZE];

    check("a name in two extensions is one entry, and a base name has no number",
          asset_registry_build(&first_run, ASSET_KIND_TEXTURE, &mod, 1) >= 2 && asset_registry_find_key(&first_run, "mod.a:flag") >= 0 &&
              asset_registry_find_key(&first_run, "mod.a:sky") >= 0 && asset_registry_find_key(&first_run, "mod.a:font01") == -1);
    check("the two names count as two entries", first_run.count == 2);
    check("each folder has its own second extension", asset_kind_new_file(ASSET_KIND_SOUND, "sound/horn.ogg", name) && !asset_kind_new_file(ASSET_KIND_SOUND, "sound/horn.dds", name));
    check("a dds name is a new file of the texture kind", asset_kind_new_file(ASSET_KIND_TEXTURE, "texture/flag.dds", name) && strcmp(name, "flag") == 0);
    check("a base name in dds is not new", !asset_kind_new_file(ASSET_KIND_TEXTURE, "texture/mic.dds", name));
}

static void name_twice(void)
{
    static const AssetRegistryName names[] = {{"mod.a", "siren"}, {"mod.a", "SIREN"}, {"mod.a", "siren"}, {"mod.a", "bell"}};

    asset_registry_init(&first_run, ASSET_SOUND_FIRST, 209);
    check("a name twice is left out", asset_registry_offer(&first_run, names, 4) == 2);
    check("the second name is counted", first_run.refused == 2);
    check("the first one keeps its number", asset_registry_find(&first_run, "mod.a", "siren") == ASSET_SOUND_FIRST);
    check("the next name follows", asset_registry_find(&first_run, "mod.a", "bell") == ASSET_SOUND_FIRST + 1);
}

static void same_file_name_in_two_mods(void)
{
    static const File a[] = {{"model/crate.csm", 1}};
    static const File b[] = {{"model/crate.csm", 1}};
    AssetRegistryMod mods[2] = {{"mod.a", a, sizeof a[0], 1}, {"mod.b", b, sizeof b[0], 1}};
    const AssetRegistryEntry *entry;

    check("two mods with the same file name both get a number", asset_registry_build(&first_run, ASSET_KIND_MODEL, mods, 2) == 2);
    check("mod.a:crate is first", asset_registry_find_key(&first_run, "mod.a:crate") == ASSET_MODEL_FIRST);
    check("mod.b:crate is next", asset_registry_find_key(&first_run, "mod.b:crate") == ASSET_MODEL_FIRST + 1);
    entry = asset_registry_entry(&first_run, ASSET_MODEL_FIRST + 1);
    check("the entry names its own mod", entry != NULL && strcmp(entry->mod, "mod.b") == 0);
    check("the model range ends at the table", asset_kind_info(ASSET_KIND_MODEL)->first + asset_kind_info(ASSET_KIND_MODEL)->capacity ==
                                                   ASSET_MODEL_TABLE);
}

int main(void)
{
    same_order_same_numbers();
    other_order_other_numbers();
    full_table();
    bad_names();
    name_twice();
    compressed_pictures();
    same_file_name_in_two_mods();
    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
