/* The keys of an effect. See effect_records.h. */
#include "effect_records.h"

#include <stdio.h>

#include "mod_parts.h"

#define FIELD(f) offsetof(EffectRecord, f), sizeof(((EffectRecord *)0)->f)

/* The limits keep an effect inside what a screen and a speaker can take. A server chooses these numbers. */
static const ModKey own[] = {
    {"sound", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(sound), .target = MOD_TARGET_SOUND, .help = "What the player hears"},
    {"sound_volume", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(sound_volume), .min = 0, .max = 4, .standard = "1", .help = "The volume"},
    {"sound_pitch", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(sound_pitch), .min = 0.25, .max = 4, .standard = "1", .help = "The pitch"},
    {"sound_pitch_spread", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(sound_pitch_spread), .min = 0, .max = 1, .help = "A random part of the pitch"},
    {"texture", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(texture), .target = MOD_TARGET_TEXTURE, .help = "A flat picture that looks at the camera"},
    {"model", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(model), .flags = MOD_KEY_GAME, .target = MOD_TARGET_MODEL, .help = "A piece that flies and stays on the ground"},
    {"count", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(count), .min = 1, .max = EFFECT_COUNT_MAX, .standard = "1", .help = "How many start at the same time"},
    {"lifetime", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(lifetime), .min = 1, .max = EFFECT_LIFETIME_MAX, .help = "How long each part stays"},
    {"size", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(size), .min = 0.01, .max = 16, .standard = "0.25", .help = "The size of a picture"},
    {"end_size", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(end_size), .min = 0, .max = 16, .help = "The size of a picture at the end of its life"},
    {"fade", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(fade), .help = "A picture goes away slowly"},
    {"glow", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(glow), .standard = "yes", .help = "The light of a picture adds to the scene. Black then shows nothing"},
    {"follow", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(follow), .standard = "yes", .help = "A picture moves with the thing"},
    {"color", MOD_KEY_VEC3, MOD_UNIT_NONE, FIELD(color), .min = 0, .max = 1, .standard = "1, 1, 1", .help = "The color of a picture: red, green, blue"},
    {"velocity", MOD_KEY_VEC3, MOD_UNIT_SPEED, FIELD(velocity), .min = -4, .max = 4, .help = "The speed at the start: right, up, back"},
    {"spread", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(spread), .min = 0, .max = 4, .help = "A random speed in every direction"},
    {"gravity", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(gravity), .min = -8, .max = 8, .help = "1 is the gravity of the game. A picture has 0 with no key, and a piece has 1"},
    {"attach_point", MOD_KEY_POINT, MOD_UNIT_NONE, FIELD(attach_point), .help = "The point of the thing where it starts"},
    {"sub_effects", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(sub_effects), .max = EFFECT_SUB_MAX, .target = MOD_TARGET_EFFECT, .help = "More effects that start with it"},
    {"land_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(land_effect), .target = MOD_TARGET_EFFECT, .help = "The effect of a piece that hits the ground"},
    {"end_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(end_effect), .target = MOD_TARGET_EFFECT, .help = "The effect at the end of the life"},
};

static const ModKeyGroup groups[] = {MOD_OWN(own)};

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    static const char *const picture_only[] = {"size", "end_size", "color", "fade", "glow", "follow"};
    EffectRecord *e = data;
    int i;

    if (e->sound[0] == 0 && e->texture[0] == 0 && e->model[0] == 0 && e->sub_effects[0] == 0) {
        snprintf(why, why_size, "missing key, expected sound, texture, model or sub_effects");
        return 0;
    }
    for (i = 0; e->model[0] != 0 && i < MOD_COUNT(picture_only); i++)
        if (mod_seen(seen, picture_only[i])) {
            snprintf(why, why_size, "%s: cannot be used with model", picture_only[i]);
            return 0;
        }
    if (e->model[0] == 0 && e->land_effect[0] != 0) {
        snprintf(why, why_size, "land_effect: requires model");
        return 0;
    }
    if (!mod_seen(seen, "end_size"))
        e->end_size = e->size;
    if (!mod_seen(seen, "gravity"))
        e->gravity = e->model[0] != 0 ? 1.0f : 0.0f;
    return 1;
}

const ModType mod_type_effect = {
    .name = "effect", .record_size = sizeof(EffectRecord), .max_sections = 256, .max_records = EFFECT_CATALOG_MAX, .groups = groups,
    .group_count = MOD_COUNT(groups), .finish = finish, .help = "A thing that shows, sounds or flies",
};
