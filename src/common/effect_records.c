/* The keys of an effect. See effect_records.h. */
#include "effect_records.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define FIELD(f) offsetof(EffectRecord, f), sizeof(((EffectRecord *)0)->f)
#define SIZE_MAX_M 1024
#define FRAMES_MAX 64
#define FACTOR_MAX 100      /* of rate_by and size_by */
#define USUAL_DURATION 60   /* of a rate with no duration, in ticks */

static const char *const shape_words[] = {"point", "box", "sphere", "disc", NULL};
static const char *const facing_words[] = {"camera", "velocity", "surface", "up", NULL};
static const char *const collision_words[] = {"none", "expire", "bounce", "stick", NULL};
static const char *const shading_words[] = {"none", "smooth", "cartoon", "flat", NULL};

/* One length for the three sides, or three lengths. */
static int read_shape_size(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    float *size = field;
    double side;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    if (strchr(value, ',') != NULL)
        return mod_read_vec3(value, MOD_UNIT_LENGTH, 0, SIZE_MAX_M, size);
    if (!mod_read_number(value, MOD_UNIT_LENGTH, 0, SIZE_MAX_M, &side))
        return 0;
    size[0] = size[1] = size[2] = (float)side;
    return 1;
}

static int read_factor_by(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)name;
    return mod_inputs_read(field, part, value, 0, FACTOR_MAX, why, why_size);
}

static int read_part_by(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)name;
    return mod_inputs_read(field, part, value, 0, 1, why, why_size);
}

/* The columns and the rows of a texture with more than one picture. */
static int read_frames(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    char one[MOD_REF_SIZE];
    int sides[2], count = 0;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    while (mod_list_next(&value, one, sizeof one)) {
        double side;

        if (count == 2 || !mod_read_number(one, MOD_UNIT_NONE, 1, FRAMES_MAX, &side) || side != floor(side))
            return 0;
        sides[count++] = (int)side;
    }
    if (count != 2)
        return 0;
    memcpy(field, sides, sizeof sides);
    return 1;
}

/* The limits keep an effect inside what a screen and a speaker can take. A server chooses these numbers. */
static const ModKey own[] = {
    {"sound", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(sound), .flags = MOD_KEY_RECORD, .target = MOD_TARGET_SOUND, .help = "What the player hears: a sound or a file"},
    {"sound_volume", MOD_KEY_RANGE, MOD_UNIT_NONE, FIELD(sound_volume), .min = 0, .max = 4, .standard = "1", .help = "The volume"},
    {"sound_pitch", MOD_KEY_RANGE, MOD_UNIT_NONE, FIELD(sound_pitch), .min = 0.25, .max = 4, .standard = "1", .help = "The pitch. A range such as 0.9..1.1 keeps a sound that comes often from being boring"},
    {"texture", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(texture), .target = MOD_TARGET_TEXTURE, .help = "A flat picture, or the paint of the model"},
    {"model", MOD_KEY_FILES, MOD_UNIT_NONE, FIELD(model), .max = EFFECT_MODEL_MAX, .flags = MOD_KEY_GAME, .target = MOD_TARGET_MODEL,
     .help = "A piece that flies and stays on the ground. With more than one model each piece takes one of them by chance"},
    {"delay", MOD_KEY_RANGE, MOD_UNIT_TIME, FIELD(delay), .min = 0, .max = EFFECT_LIFETIME_MAX, .help = "The time before the start"},
    {"count", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(count), .min = 0, .max = EFFECT_COUNT_MAX, .standard = "1", .help = "How many start at the same time. With rate and no count it is 0"},
    {"rate", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(rate), .min = 0.01, .max = EFFECT_RATE_MAX, .help = "How many start in each second"},
    {"duration", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(duration), .min = 1, .max = EFFECT_LIFETIME_MAX, .help = "How long the rate runs. With no key it is one second. In loop.<state> it runs until the state ends"},
    {"lifetime", MOD_KEY_RANGE, MOD_UNIT_TIME, FIELD(lifetime), .min = 1, .max = EFFECT_LIFETIME_MAX,
     .help = "How long each picture or piece stays. With no key a picture has 4 ticks, and a piece or a mark on a surface stays until the game needs its place"},
    {"scale", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(scale), .min = 0.01, .max = 100, .standard = "1", .help = "The size of the whole effect, with its sub_effects"},
    {"time_scale", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(time_scale), .min = 0.01, .max = 100, .standard = "1",
     .help = "How fast the whole effect runs, with its sub_effects: 0.5 is slow motion, and 2 is two times as fast. A large explosion looks right when it is slow"},
    {"condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(condition), .read = condition_read_key, .expected = "a condition such as height<3m",
     .help = "The effect plays only when this is true. height is how far its place is over the ground, and the scale of the effect counts"},
    {"attach_point", MOD_KEY_CUSTOM, MOD_UNIT_LENGTH, FIELD(attach_point), .read = look_place_read,
     .expected = LOOK_PLACE_EXPECTED, .help = "Where it starts: a point of the thing, or a place in its axes"},
    {"shape", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(shape), .words = shape_words, .standard = "point", .help = "The form that the parts start in"},
    {"shape_size", MOD_KEY_CUSTOM, MOD_UNIT_LENGTH, FIELD(shape_size), .min = 0, .max = SIZE_MAX_M, .read = read_shape_size,
     .expected = "a length from 0m to 1024m, or three of them: width, height, length", .help = "The width, the height and the length of the shape"},
    {"follow", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(follow), .help = "It moves with the thing. With no key a picture does and a piece does not"},
    {"velocity", MOD_KEY_VEC3, MOD_UNIT_SPEED, FIELD(velocity), .min = -4, .max = 4, .help = "The speed at the start: right, up, back"},
    {"speed", MOD_KEY_RANGE, MOD_UNIT_SPEED, FIELD(speed), .min = -4, .max = 4, .help = "The speed away from the middle of the shape. Below 0 it goes to the middle"},
    {"spread", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(spread), .min = 0, .max = 4, .help = "A random speed in every direction"},
    {"gravity", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(gravity), .min = -8, .max = 8, .help = "1 is the gravity of the game. A picture has 0 with no key, and a piece has 1. Below 0 it goes up"},
    {"drag", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(drag), .min = 0, .max = 1, .help = "The part of the speed that the air takes in each second. A piece has 0.14 with no key"},
    {"turbulence", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(turbulence), .min = 0, .max = 4, .help = "How fast moving air pushes it around"},
    {"vortex", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(vortex), .min = -4, .max = 4,
     .help = "The parts roll around a ring in the shape, as in the cap of a mushroom cloud: up in the middle, out, and down on the outside. Below 0 it rolls the other way"},
    {"angle", MOD_KEY_RANGE, MOD_UNIT_ANGLE, FIELD(angle), .min = -360, .max = 360, .help = "How it is turned at the start"},
    {"spin", MOD_KEY_RANGE, MOD_UNIT_NONE, FIELD(spin), .min = -60, .max = 60, .help = "The turns in each second. With no key a piece turns like a casing"},
    {"collision", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(collision), .words = collision_words,
     .help = "What it does when it hits the world. With no key a picture goes through (none) and a piece has bounce"},
    {"bounce", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(bounce), .min = 0, .max = 1, .standard = "0.375", .help = "The part of the speed that comes back from a surface"},
    {"friction", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(friction), .min = 0, .max = 1, .standard = "0.7", .help = "How a surface slows it"},
    {"size", MOD_KEY_CURVE, MOD_UNIT_LENGTH, FIELD(size), .min = 0, .max = SIZE_MAX_M, .standard = "0.25", .help = "The largest side. With no key a piece has the size of its model"},
    {"color", MOD_KEY_COLORS, MOD_UNIT_NONE, FIELD(color), .standard = "1, 1, 1", .help = "The color over the life"},
    {"alpha", MOD_KEY_CURVE, MOD_UNIT_NONE, FIELD(alpha), .min = 0, .max = 1, .standard = "1", .help = "0 shows nothing, and 1 hides what is behind. 1 > 0 goes away slowly"},
    {"glow", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(glow), .help = "Its light adds to the scene. Black then shows nothing. With no key a picture has it and a piece does not"},
    {"facing", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(facing), .words = facing_words,
     .help = "The direction that it looks in: at the camera, along its way, flat on the nearest surface, or up. With no key a picture looks at the camera"},
    {"stretch", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(stretch), .min = 0, .max = 10, .help = "Makes it longer with its speed: the seconds of its way that it covers"},
    {"frames", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(frames), .read = read_frames, .expected = "two whole numbers from 1 to 64: columns, rows",
     .help = "The texture holds more than one picture, and they show one after the other"},
    {"frame_rate", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(frame_rate), .min = 0.1, .max = 60, .help = "The frames in each second. With no key all of them show in one life"},
    {"frame_blend", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(frame_blend), .standard = "false", .help = "A frame goes over into the next one"},
    {"shading", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(shading), .words = shading_words,
     .help = "The light of the world on it: none, smooth, a few steps (cartoon), or one light for the whole picture (flat). With no key a picture has none and a piece has smooth"},
    {"outline", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(outline), .min = 0, .max = 4, .help = "The width of a line around it"},
    {"outline_color", MOD_KEY_COLOR, MOD_UNIT_NONE, FIELD(outline_color), .standard = "0, 0, 0", .help = "The color of the line"},
    {"soft_edge", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(soft_edge), .min = 0, .max = 16, .help = "How far from a wall it starts to go away, so the wall does not cut it"},
    {"cast_shadow", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(cast_shadow), .standard = "false", .help = "It has a shadow in the sun. A picture has the shadow of a ball"},
    {"light", MOD_KEY_CURVE, MOD_UNIT_NONE, FIELD(light), .min = 0, .max = 4,
     .help = "How much light it gives to the ground, the walls and the things around. The light goes through walls. An effect with this key alone is a light that nobody sees"},
    {"light_color", MOD_KEY_COLORS, MOD_UNIT_NONE, FIELD(light_color), .standard = "1, 1, 1", .help = "The color of the light over the life"},
    {"light_range", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(light_range), .min = 0.1, .max = 4096, .standard = "8", .help = "How far away the light ends"},
    {"shake", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(shake), .min = 0, .max = 4, .help = "How much the camera shakes near it. 1 is strong, and above 1 is too much on purpose"},
    {"shake_range", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(shake_range), .min = 0.1, .max = 4096, .standard = "32", .help = "How far away the camera still shakes"},
    {"shake_duration", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(shake_duration), .min = 1, .max = EFFECT_LIFETIME_MAX, .standard = "0.5s",
     .help = "How long the camera shakes. The shake gets weaker until the end"},
    {"shake_frequency", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(shake_frequency), .min = 0.1, .max = 60, .standard = "20",
     .help = "How many times in a second the camera changes its direction. A low number is slow and heavy, and a high number is hard and fast"},
    {"shake_wave_speed", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(shake_wave_speed), .min = 0, .max = 10000.0 / 60.0, .standard = "343m/s",
     .help = "How fast the shake goes out, so a far camera shakes later. The usual speed is the one of sound. With 0 every camera shakes at once"},
    {"sub_effects", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(sub_effects), .max = EFFECT_SUB_MAX, .target = MOD_TARGET_EFFECT, .help = "More effects that start with it"},
    {"random_effects", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(random_effects), .max = EFFECT_SUB_MAX, .flags = MOD_KEY_WEIGHT, .target = MOD_TARGET_EFFECT,
     .help = "One of these effects starts with it, by chance"},
    {"trail_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(trail_effect), .target = MOD_TARGET_EFFECT,
     .help = "The effect that each picture or piece leaves on its way. The rate of that effect says how often, and it is 20 with no key"},
    {"land_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(land_effect), .target = MOD_TARGET_EFFECT, .help = "The effect of a hit on the world"},
    {"end_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(end_effect), .target = MOD_TARGET_EFFECT, .help = "The effect at the end of the life"},
    {"stop_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(stop_effect), .target = MOD_TARGET_EFFECT, .help = "In loop.<state>: the effect at the end of the state"},
    {"rate_by_<input>", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(rate_by), .read = read_factor_by, .expected = MOD_PAIRS_EXPECTED,
     .help = "A factor for the rate for each value of the input, such as more smoke from a fast engine"},
    {"size_by_<input>", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(size_by), .read = read_factor_by, .expected = MOD_PAIRS_EXPECTED,
     .help = "A factor for the size of a new picture or piece for each value of the input"},
    {"alpha_by_<input>", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(alpha_by), .read = read_part_by, .expected = MOD_PAIRS_EXPECTED,
     .help = "A factor for the alpha of a new picture or piece for each value of the input"},
};

static const ModKeyGroup groups[] = {MOD_OWN(own)};

/* A key that means nothing without another one. */
typedef struct Needs {
    const char *key, *other;
} Needs;

static int needs_ok(const ModSeen *seen, char *why, size_t why_size)
{
    static const Needs needs[] = {
        {"duration", "rate"}, {"shape_size", "shape"}, {"frames", "texture"}, {"frame_rate", "frames"}, {"frame_blend", "frames"},
        {"outline_color", "outline"}, {"shake_range", "shake"}, {"shake_duration", "shake"}, {"shake_frequency", "shake"}, {"shake_wave_speed", "shake"},
        {"light_color", "light"}, {"light_range", "light"}, {"vortex", "shape_size"},
    };
    int i;

    for (i = 0; i < MOD_COUNT(needs); i++)
        if (mod_seen(seen, needs[i].key) && !mod_seen(seen, needs[i].other)) {
            snprintf(why, why_size, "%s: requires %s", needs[i].key, needs[i].other);
            return 0;
        }
    return 1;
}

/* A client plays an effect and does not know the values of the game, so a condition can ask for the place only. */
static int condition_ok(const EffectRecord *e, char *why, size_t why_size)
{
    Condition condition;
    int i;

    if (!condition_read(e->condition, &condition, why, why_size))
        return 0;
    for (i = 0; i < condition.count; i++)
        if (condition.terms[i].value != CONDITION_HEIGHT || condition.terms[i].who != CONDITION_USER) {
            message_invalid(why, why_size, "condition", e->condition, "a condition with height, such as height<3m");
            return 0;
        }
    return 1;
}

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    EffectRecord *e = data;
    const int piece = e->model[0] != 0, part = piece || e->texture[0] != 0 || e->light.count > 0;

    if (e->sound[0] == 0 && !part && e->sub_effects[0] == 0 && e->random_effects[0] == 0 && e->shake == 0.0f) {
        snprintf(why, why_size, "missing key, expected sound, texture, model, light, sub_effects, random_effects or shake");
        return 0;
    }
    if (!needs_ok(seen, why, why_size) || !condition_ok(e, why, why_size))
        return 0;
    if (piece && mod_seen(seen, "frames")) {
        snprintf(why, why_size, "frames: cannot be used with model");
        return 0;
    }
    /* A thing that hits the world has a place of its own. */
    if (!mod_seen(seen, "collision"))
        e->collision = piece && !e->follow && e->vortex == 0.0f ? EFFECT_HIT_BOUNCE : EFFECT_HIT_NONE;
    if (e->vortex != 0.0f && e->collision != EFFECT_HIT_NONE) {
        snprintf(why, why_size, "collision: cannot be used with vortex");
        return 0;
    }
    if (!mod_seen(seen, "follow"))
        e->follow = !piece && e->collision == EFFECT_HIT_NONE && e->facing != EFFECT_FACE_SURFACE;
    if (e->follow && e->collision != EFFECT_HIT_NONE) {
        snprintf(why, why_size, "collision: cannot be used with follow=true");
        return 0;
    }
    if (e->follow && e->facing == EFFECT_FACE_SURFACE) {
        snprintf(why, why_size, "facing: surface cannot be used with follow=true");
        return 0;
    }
    if (e->land_effect[0] != 0 && e->collision == EFFECT_HIT_NONE) {
        snprintf(why, why_size, "land_effect: requires model or collision");
        return 0;
    }
    if (!mod_seen(seen, "lifetime") && (piece || e->facing == EFFECT_FACE_SURFACE) && (e->size.count > 1 || e->alpha.count > 1 || e->color.count > 1)) {
        snprintf(why, why_size, "%s: more than one value requires lifetime", e->size.count > 1 ? "size" : e->alpha.count > 1 ? "alpha" : "color");
        return 0;
    }
    if (!mod_seen(seen, "count") && e->rate > 0.0f)
        e->count = 0;
    if (!mod_seen(seen, "duration") && e->rate > 0.0f)
        e->duration = USUAL_DURATION;
    if (!mod_seen(seen, "facing"))
        e->facing = e->stretch > 0.0f ? EFFECT_FACE_VELOCITY : piece ? EFFECT_FACE_NONE : EFFECT_FACE_CAMERA;
    if (!mod_seen(seen, "gravity"))
        e->gravity = piece ? 1.0f : 0.0f;
    if (!mod_seen(seen, "drag"))
        e->drag = piece ? 0.14f : 0.0f;
    if (!mod_seen(seen, "glow"))
        e->glow = !piece;
    if (!mod_seen(seen, "shading"))
        e->shading = piece ? EFFECT_SHADE_SMOOTH : EFFECT_SHADE_NONE;
    if (piece && !mod_seen(seen, "spin"))
        e->tumble = 1;
    if (piece && !mod_seen(seen, "size"))
        e->size.count = 0;
    return 1;
}

const ModType mod_type_effect = {
    .name = "effect", .record_size = sizeof(EffectRecord), .max_sections = 512, .max_records = EFFECT_CATALOG_MAX, .first_number = EFFECT_WIRE_MODS,
    .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish,
    .help = "A thing that shows, sounds or flies",
};
