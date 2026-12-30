/* The names of the things of a mod and of the game. See mod_names.h. */
#include "mod_names.h"

#include <string.h>

#include "files.h"

/* The order is the order of the numbers in the game (items.h, bullets.c). A test compares the items with the table of the game. */
static const char *const items[] = {
    "ak47",       "ak47_magazine",  "m16",  "m16_magazine", "magnum",     "45_bullets", "mp5",        "mp5_magazine", "uzi",
    "uzi_magazine", "9mm",          "9mm_magazine", "bandage", "briefcase", "open_briefcase", "cash", "cash_2",     "black_disk",
    "green_disk", "blue_disk",      "white_disk", "gold_disk", "red_disk", "cell_phone", "key",       "door",         "newspaper",
};
static const char *const bullets[] = {"ak47_bullet", "m16_bullet", "9mm_bullet", "magnum_bullet"};
/* The order of vehicle_base_size (vehicle_records.c). */
static const char *const vehicles[] = {"town", "town2", "metro", "limo", "turbo", "turbo_s", "beamer", "van", "minivan", "truck", "trailer", "custom"};
/* The order of BaseEffect (effect_catalog.h). */
static const char *const effects[] = {
    "flash", "casing", "shot_rifle", "shot_smg", "shot_magnum", "magazine", "casing_land", "hit_wall", "hit_body", "hit_metal",
    "fire_rifle", "fire_smg", "fire_magnum", "smoke", "sparks", "blood", "dust",
    "explosion", "explosion_flash", "explosion_ring", "explosion_fire", "explosion_smoke", "explosion_debris", "explosion_mark",
    "explosion_light", "explosion_burst", "explosion_burst_2", "explosion_soot", "explosion_dust", "explosion_streaks", "explosion_scorch",
};
static const char *const shops[] = {"guns", "cars", "clothes"};
/* The places of the map of the game (game_records.c). */
static const char *const locations[] = {"guns", "cars", "clothes", "bank", "hospital", "office", "bar"};
static const char *const spawn_points[] = {"world_start"};
/* The companies, in the order of their numbers. */
static const char *const teams[] = {"goldmen", "monsota", "oxs", "nexaco", "pentacom"};
/* The order of MissionOfGame (mission_records.h). */
static const char *const missions[] = {"acquisition", "limo_acquisition", "transaction", "three_way_deal"};
/* The building files of the game that a map can use. */
static const char *const buildings[] = {
    "aapartment1", "aoffice1", "apartment1", "bank1",   "bar1",    "base1",   "base2",          "base3",           "base4",       "base5",       "conveniencestore1", "dealership1",
    "dealership2", "factory",  "gunshop",    "hospital0", "office1", "office2", "parkinggarage", "parkinggarage2", "skyscraper1", "skyscraper2", "skyscrapera1",
};
/* The pieces of the effects (item_models.c), then the models of the items, with the names of the items and in their order. */
static const char *const models[] = {
    "casing",     "debris",         "ball",  "ring",          "splat",         "streaks",
    "ak47",  "ak47_magazine", "m16",      "m16_magazine", "magnum",    "45_bullets", "mp5",        "mp5_magazine",
    "uzi",        "uzi_magazine",   "9mm",   "9mm_magazine",  "bandage",  "briefcase",    "open_briefcase", "cash", "cash_2",    "black_disk",
    "green_disk", "blue_disk",      "white_disk", "gold_disk", "red_disk", "cell_phone",  "key",       "door",       "newspaper",
};

typedef struct Target {
    const char *name;
    const char *const *base;
    int count;
} Target;

#define LIST(names) names, (int)(sizeof(names) / sizeof(names)[0])

static const Target targets[MOD_TARGET_COUNT] = {
    [MOD_TARGET_NONE] = {"name", NULL, 0},
    [MOD_TARGET_MODEL] = {"model", LIST(models)},
    [MOD_TARGET_TEXTURE] = {"texture", NULL, 0},
    [MOD_TARGET_SOUND] = {"sound", NULL, 0},
    [MOD_TARGET_BUILDING] = {"building", LIST(buildings)},
    [MOD_TARGET_ITEM] = {"item", LIST(items)},
    [MOD_TARGET_BULLET] = {"bullet", LIST(bullets)},
    [MOD_TARGET_VEHICLE] = {"vehicle", LIST(vehicles)},
    [MOD_TARGET_EFFECT] = {"effect", LIST(effects)},
    [MOD_TARGET_SHOP] = {"shop", LIST(shops)},
    [MOD_TARGET_ACTION] = {"action", NULL, 0},
    [MOD_TARGET_PROP] = {"prop", NULL, 0},
    [MOD_TARGET_STATUS] = {"status", NULL, 0},
    [MOD_TARGET_LOCATION] = {"location", LIST(locations)},
    [MOD_TARGET_SPAWN_POINT] = {"spawn_point", LIST(spawn_points)},
    [MOD_TARGET_TEAM] = {"team", LIST(teams)},
    [MOD_TARGET_MISSION] = {"mission", LIST(missions)},
    [MOD_TARGET_ENTITY] = {"entity", NULL, 0},
    [MOD_TARGET_PRODUCT] = {"product", NULL, 0},
};

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

const char *mod_target_name(ModTarget target)
{
    return targets[target].name;
}

ModTarget mod_target_kind(ModTarget target, int number)
{
    /* The kinds of an entity come first. */
    static const ModTarget kinds[] = {MOD_TARGET_ITEM, MOD_TARGET_VEHICLE, MOD_TARGET_PROP, MOD_TARGET_ACTION};
    const int count = target == MOD_TARGET_ENTITY ? 3 : target == MOD_TARGET_PRODUCT ? 4 : 0;

    if (count > 0)
        return number >= 0 && number < count ? kinds[number] : MOD_TARGET_NONE;
    return number == 0 ? target : MOD_TARGET_NONE;
}

int mod_game_count(ModTarget target)
{
    return targets[target].count;
}

const char *mod_game_name(ModTarget target, int number)
{
    return number >= 0 && number < targets[target].count ? targets[target].base[number] : NULL;
}

int mod_game_find(ModTarget target, const char *name)
{
    int i;

    /* No item has the name of a vehicle, and the number is only good for a test. */
    if (mod_target_kind(target, 1) != MOD_TARGET_NONE) {
        ModTarget kind;
        int found = -1;

        for (i = 0; found < 0 && (kind = mod_target_kind(target, i)) != MOD_TARGET_NONE; i++)
            found = mod_game_find(kind, name);
        return found;
    }
    for (i = 0; i < targets[target].count; i++)
        if (mod_name_equal(targets[target].base[i], name))
            return i;
    return -1;
}

int mod_name_equal(const char *a, const char *b)
{
    for (; *a != 0 && lower((unsigned char)*a) == lower((unsigned char)*b); a++, b++)
        ;
    return lower((unsigned char)*a) == lower((unsigned char)*b);
}

int mod_name_ok(const char *name)
{
    return sr_name_ok(name) && strchr(name, ' ') == NULL && strchr(name, ':') == NULL;
}

int mod_word_ok(const char *name, size_t size)
{
    size_t i, n = strlen(name);

    if (n == 0 || n >= size)
        return 0;
    for (i = 0; i < n; i++) {
        const int c = lower((unsigned char)name[i]);

        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
            return 0;
    }
    return 1;
}

int mod_ref_ok(const char *ref)
{
    char mod[MOD_REF_SIZE], name[MOD_REF_SIZE];

    return mod_ref_split(ref, MOD_GAME, mod, name, sizeof mod) && mod_name_ok(mod) && mod_name_ok(name);
}

int mod_ref_split(const char *ref, const char *mod, char *out_mod, char *out_name, size_t size)
{
    const char *colon = strchr(ref, ':');
    const char *name = colon != NULL ? colon + 1 : ref;
    const size_t mod_length = colon != NULL ? (size_t)(colon - ref) : strlen(mod);

    if (mod_length >= size || strlen(name) >= size || strlen(ref) >= MOD_REF_SIZE)
        return 0;
    memcpy(out_mod, colon != NULL ? ref : mod, mod_length);
    out_mod[mod_length] = 0;
    strcpy(out_name, name);
    return 1;
}

int mod_name_weight(char *name)
{
    char *star = strchr(name, '*');
    int weight = 0, digits = 0;

    if (star == NULL)
        return 1;
    *star = 0;
    for (star++; *star >= '0' && *star <= '9' && digits < 4; star++, digits++)
        weight = weight * 10 + (*star - '0');
    return digits > 0 && *star == 0 && weight <= MOD_WEIGHT_MAX ? weight : 0;
}

int mod_list_next(const char **at, char *out, size_t size)
{
    const char *start = *at, *end;
    size_t n;

    if (start == NULL || *start == 0)
        return 0;
    end = start + strcspn(start, ",");
    *at = *end == ',' ? end + 1 : end;
    while (start < end && (*start == ' ' || *start == '\t'))
        start++;
    while (end > start && (end[-1] == ' ' || end[-1] == '\t'))
        end--;
    n = (size_t)(end - start);
    /* A name that does not fit becomes an empty one, and no thing has an empty name. */
    if (n >= size)
        n = 0;
    memcpy(out, start, n);
    out[n] = 0;
    return 1;
}
