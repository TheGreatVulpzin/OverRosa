/* The own states, the lights and the parts of a thing of a mod. See mod_states.h. */
#include "mod_states.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define STATE(f) offsetof(ModState, f), sizeof(((ModState *)0)->f)
#define LIGHT(f) offsetof(ModLight, f), sizeof(((ModLight *)0)->f)
#define PART(f) offsetof(ModPart, f), sizeof(((ModPart *)0)->f)
#define TICKS_PER_SECOND 60.0
#define FLASH_LEAST 0.1f /* a smaller change of the brightness is no flash */

static const char *const on_words[] = {"off", "on", NULL};

static void start_light(void *thing)
{
    ModLight *light = thing;

    light->color[0] = light->color[1] = light->color[2] = 1.0f;
    light->range = 10.0f;
    light->brightness = 1.0f;
    light->direction[2] = -1.0f;
    light->pattern_step = 30;
}

static void start_part(void *thing)
{
    ((ModPart *)thing)->spin_axis[1] = 1.0f;
}

static const ModList states = {offsetof(ModStates, state_count), offsetof(ModStates, states), sizeof(ModState), STATES_MAX, "states", NULL};
static const ModList lights = {offsetof(ModStates, light_count), offsetof(ModStates, lights), sizeof(ModLight), LIGHTS_MAX, "lights", start_light};
static const ModList parts = {offsetof(ModStates, part_count), offsetof(ModStates, parts), sizeof(ModPart), PARTS_MAX, "parts", start_part};

/* One brightness for each step. */
static int read_pattern(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    ModLight *light = (ModLight *)(void *)((char *)field - offsetof(ModLight, pattern));
    char one[MOD_REF_SIZE];
    double level;
    int count = 0;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    while (mod_list_next(&value, one, sizeof one)) {
        if (count == LIGHT_PATTERN_MAX || !mod_read_number(one, MOD_UNIT_NONE, 0, 1, &level))
            return 0;
        light->pattern[count++] = (float)level;
    }
    light->pattern_count = count;
    return count > 0;
}

#define CONDITION_EXPECTED "a condition such as state.siren or !state.open"

/* The keys of a light. A light of a thing has them as light.<name>.<key>, and type=light has them with no start. */
#define LIGHT_ROWS(START, LIST) \
    {START "color", MOD_KEY_COLOR, MOD_UNIT_NONE, LIGHT(color), .standard = "1, 1, 1", .list = LIST, .help = "The color"}, \
    {START "range", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, LIGHT(range), .min = 0.1, .max = 4096, .standard = "10m", .list = LIST, .help = "Where the light ends"}, \
    {START "brightness", MOD_KEY_NUMBER, MOD_UNIT_NONE, LIGHT(brightness), .min = 0, .max = 4, .standard = "1", .list = LIST, \
     .help = "How strong it is. 1 makes a white wall next to it two times as bright in full day"}, \
    {START "cone_angle", MOD_KEY_NUMBER, MOD_UNIT_ANGLE, LIGHT(cone_angle), .min = 1, .max = 179, .list = LIST, \
     .help = "The width of the beam from side to side. With no key the light goes to all sides"}, \
    {START "direction", MOD_KEY_VEC3, MOD_UNIT_NONE, LIGHT(direction), .min = -1, .max = 1, .standard = "0, 0, -1", .list = LIST, \
     .help = "Where the beam points: right, up, back. With no key it is the front"}, \
    {START "pattern", MOD_KEY_CUSTOM, MOD_UNIT_NONE, LIGHT(pattern), .read = read_pattern, .expected = "1 to 32 numbers from 0 to 1 with commas between them, such as 1, 0", .list = LIST, \
     .help = "How the light blinks: a part of the brightness for each step, and then it starts again"}, \
    {START "pattern_step", MOD_KEY_TIME, MOD_UNIT_TIME, LIGHT(pattern_step), .min = 1, .max = 60 * 60, .standard = "500ms", .list = LIST, \
     .help = "The time of one step of the pattern"}, \
    {START "flare_size", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, LIGHT(flare_size), .min = 0, .max = 64, .list = LIST, \
     .help = "The size of the glow of the lamp itself, so a player sees a siren by day. With no key there is no glow"},

const ModKey mod_part_light[9] = {
    LIGHT_ROWS("", NULL)
    {"condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, LIGHT(condition), .read = condition_read_key, .expected = "a condition such as night or hour>=18",
     .help = "The light is on only when this is true. With no key it is always on"},
};

const ModKey mod_part_states[18] = {
    {"state.<name>", MOD_KEY_CHOICE, MOD_UNIT_NONE, STATE(on), .words = on_words, .list = &states,
     .help = "Makes a state of the mod, and says if a new thing has it. action=set_state changes it"},
    {"light.<name>.attach_point", MOD_KEY_CUSTOM, MOD_UNIT_LENGTH, LIGHT(attach_point), .read = look_place_read, .expected = LOOK_PLACE_EXPECTED, .list = &lights,
     .help = "Where the light is: the name of a point of the thing, or a place from its center (right, up, back). With no key it is the center"},
    {"light.<name>.condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, LIGHT(condition), .read = condition_read_key, .expected = CONDITION_EXPECTED, .list = &lights,
     .help = "The light is on only when this is true. With no key it is always on"},
    LIGHT_ROWS("light.<name>.", &lights)
    {"part.<name>.model", MOD_KEY_FILE, MOD_UNIT_NONE, PART(model), .target = MOD_TARGET_MODEL, .list = &parts, .help = "The model"},
    {"part.<name>.texture", MOD_KEY_FILE, MOD_UNIT_NONE, PART(texture), .target = MOD_TARGET_TEXTURE, .list = &parts,
     .help = "The picture of the model. With no key it is the one of the thing"},
    {"part.<name>.attach_point", MOD_KEY_CUSTOM, MOD_UNIT_LENGTH, PART(attach_point), .read = look_place_read, .expected = LOOK_PLACE_EXPECTED, .list = &parts,
     .help = "Where the part is: the name of a point of the thing, or a place from its center (right, up, back). With no key it is the center"},
    {"part.<name>.condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, PART(condition), .read = condition_read_key, .expected = CONDITION_EXPECTED, .list = &parts,
     .help = "The part shows only when this is true. With no key it always shows"},
    {"part.<name>.rotation", MOD_KEY_VEC3, MOD_UNIT_ANGLE, PART(rotation), .min = -360, .max = 360, .list = &parts,
     .help = "How the part turns, in degrees around the right, up and back axes, in this order"},
    {"part.<name>.spin", MOD_KEY_NUMBER, MOD_UNIT_NONE, PART(spin), .min = -100, .max = 100, .list = &parts, .help = "How many times it turns in a second. A number below 0 turns the other way"},
    {"part.<name>.spin_axis", MOD_KEY_VEC3, MOD_UNIT_NONE, PART(spin_axis), .min = -1, .max = 1, .standard = "0, 1, 0", .list = &parts,
     .help = "The line that it spins on, before the rotation: right, up, back"},
};

int mod_states_find(const ModStates *all, int number)
{
    int i;

    for (i = 0; i < all->state_count; i++)
        if (entity_state_number(all->states[i].name) == number)
            return i;
    return -1;
}

uint32_t mod_states_start(const ModStates *all)
{
    uint32_t bits = 0;
    int i;

    for (i = 0; i < all->state_count; i++)
        bits |= (uint32_t)(all->states[i].on != 0) << i;
    return bits;
}

/* The states that the thing knows, for a message. */
static void state_unknown(const ModStates *all, unsigned game_states, const char *key, const char *name, char *why, size_t why_size)
{
    MessageMatch match;
    int i;

    message_match_start(&match, name);
    for (i = 0; i < all->state_count; i++)
        message_match_add(&match, all->states[i].name);
    for (i = 0; i < ENTITY_STATE_COUNT; i++)
        if ((game_states & STATE_BIT(i)) != 0)
            message_match_add(&match, entity_state_name((EntityState)i));
    snprintf(why, why_size, "%s: ", key);
    message_not_found(why + strlen(why), why_size - strlen(why), "state", name, &match, "a key state.<name>");
}

static int state_known(const ModStates *all, unsigned game_states, const char *name)
{
    const int number = entity_state_number(name);

    return number < ENTITY_STATE_COUNT ? (game_states & STATE_BIT(number)) != 0 : mod_states_find(all, number) >= 0;
}

/* A light and a part have no user, so a condition can ask for the states of the thing and for the time only. "all" is NULL for a light of the map. */
static int condition_good(const ModStates *all, unsigned game_states, const char *key, const char *text, char *why, size_t why_size)
{
    Condition condition;
    int i;

    if (!condition_read(text, &condition, why, why_size))
        return 0;
    for (i = 0; i < condition.count; i++) {
        const ConditionTerm *term = &condition.terms[i];

        if (all != NULL && term->value == CONDITION_STATE && term->who == CONDITION_SELF) {
            if (state_known(all, game_states, condition.names + term->name))
                continue;
            state_unknown(all, game_states, key, condition.names + term->name, why, why_size);
            return 0;
        }
        if ((term->value == CONDITION_HOUR || term->value == CONDITION_ROUND_TIME || term->value == CONDITION_NIGHT) && term->who == CONDITION_USER)
            continue;
        message_value(why, why_size, key, text, all != NULL ? "a condition with state.<name>, night, hour or round_time" : "a condition with night, hour or round_time");
        return 0;
    }
    return 1;
}

/* The point of a light or a part must be on the thing. */
static int place_good(const LookPlace *place, const EntityLook *look, const char *key, char *why, size_t why_size)
{
    MessageMatch match;
    int i;

    if (place->name[0] == 0 || entity_look_point(look, place->name) != NULL)
        return 1;
    message_match_start(&match, place->name);
    for (i = 0; i < look->point_count; i++)
        message_match_add(&match, look->points[i].name);
    snprintf(why, why_size, "%s: ", key);
    message_not_found(why + strlen(why), why_size - strlen(why), "point", place->name, &match, "a key point.<name>");
    return 0;
}

static int is_zero(const float v[3])
{
    return v[0] * v[0] + v[1] * v[1] + v[2] * v[2] < 0.0001f;
}

static int light_good(const ModStates *all, const ModLight *l, const EntityLook *look, unsigned game_states, char *why, size_t why_size)
{
    char key[MOD_WORD_SIZE + 32];

    snprintf(key, sizeof key, "light.%s.attach_point", l->name);
    if (!place_good(&l->attach_point, look, key, why, why_size))
        return 0;
    snprintf(key, sizeof key, "light.%s.condition", l->name);
    if (!condition_good(all, game_states, key, l->condition, why, why_size))
        return 0;
    if (l->cone_angle > 0.0f && is_zero(l->direction)) {
        snprintf(why, why_size, "light.%s.direction: invalid value \"0, 0, 0\", expected a direction such as 0, 0, -1", l->name);
        return 0;
    }
    return 1;
}

int mod_light_check(const ModLight *l, char *why, size_t why_size)
{
    if (!condition_good(NULL, 0, "condition", l->condition, why, why_size))
        return 0;
    if (l->cone_angle > 0.0f && is_zero(l->direction)) {
        snprintf(why, why_size, "direction: invalid value \"0, 0, 0\", expected a direction such as 0, -1, 0");
        return 0;
    }
    return 1;
}

static int part_good(const ModStates *all, const ModPart *p, const EntityLook *look, unsigned game_states, char *why, size_t why_size)
{
    char key[MOD_WORD_SIZE + 32];

    if (p->model[0] == 0) {
        snprintf(why, why_size, "missing key \"part.%s.model\"", p->name);
        return 0;
    }
    snprintf(key, sizeof key, "part.%s.attach_point", p->name);
    if (!place_good(&p->attach_point, look, key, why, why_size))
        return 0;
    snprintf(key, sizeof key, "part.%s.condition", p->name);
    if (!condition_good(all, game_states, key, p->condition, why, why_size))
        return 0;
    if (p->spin != 0.0f && is_zero(p->spin_axis)) {
        snprintf(why, why_size, "part.%s.spin_axis: invalid value \"0, 0, 0\", expected a direction such as 0, 1, 0", p->name);
        return 0;
    }
    return 1;
}

int mod_states_check(const ModStates *all, const EntityLook *look, const LookLoops *loops, unsigned game_states, char *why, size_t why_size)
{
    char key[MOD_WORD_SIZE + 8];
    int i;

    for (i = 0; i < all->state_count; i++) {
        const int number = entity_state_number(all->states[i].name);

        if (number < ENTITY_STATE_COUNT) {
            snprintf(why, why_size, "state.%s: the game has a state with this name", all->states[i].name);
            return 0;
        }
        /* Two names with one number are almost never there. */
        if (mod_states_find(all, number) != i) {
            message_name(why, why_size, "duplicate key", all->states[i].name, NULL);
            return 0;
        }
    }
    for (i = 0; i < loops->count; i++)
        if (!state_known(all, game_states, loops->list[i].name)) {
            snprintf(key, sizeof key, "loop.%s", loops->list[i].name);
            state_unknown(all, game_states, key, loops->list[i].name, why, why_size);
            return 0;
        }
    for (i = 0; i < all->light_count; i++)
        if (!light_good(all, &all->lights[i], look, game_states, why, why_size))
            return 0;
    for (i = 0; i < all->part_count; i++)
        if (!part_good(all, &all->parts[i], look, game_states, why, why_size))
            return 0;
    return 1;
}

float mod_light_pattern(const ModLight *light, double seconds)
{
    if (light->pattern_count == 0)
        return 1.0f;
    return light->pattern[(int)fmod(floor(seconds * TICKS_PER_SECOND / light->pattern_step), light->pattern_count)];
}

float mod_light_flashes(const ModLight *light)
{
    int i, rises = 0;

    for (i = 0; i < light->pattern_count; i++)
        rises += light->pattern[i] > light->pattern[(i + light->pattern_count - 1) % light->pattern_count] + FLASH_LEAST;
    return light->pattern_count > 0 ? (float)(rises * TICKS_PER_SECOND / (light->pattern_count * light->pattern_step)) : 0.0f;
}
