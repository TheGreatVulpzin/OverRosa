/* The lights, the parts and the effects of the states of the things. See thing_looks.h.
 *
 * The effects work as the sounds of sound_loops.c: each tick makes the list of the effects that must go on, in the order of their keys, and the new
 * list and the old one go side by side. */
#include "render/thing_looks.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "asset_registry.h"
#include "attachments.h"
#include "audio/sound_mods.h"
#include "client.h"
#include "effect_mods.h"
#include "entity_states.h"
#include "item_mods.h"
#include "mod_files.h"
#include "prop_mods.h"
#include "render/effect_parts.h"
#include "render/frame_list.h"
#include "setup/location_places.h"
#include "setup/registry_reload.h"
#include "sr_runtime.h"
#include "textures/item_models.h"
#include "vectors.h"
#include "vehicle_mods.h"
#include "wire.h"

#define STATE_PLACES (ENTITY_STATE_COUNT + STATES_MAX)
#define EFFECTS_MAX 2048
#define DEGREE 0.017453292f
#define TURN 6.2831853f
#define BLINK_APART 0.37 /* seconds between the blinks of two things */

typedef struct StateEffects {
    int count;
    int effects[LOOK_LOOP_SOUNDS];
} StateEffects;

typedef struct PartLook {
    int model, texture;
    vec3 turn[3];
} PartLook;

/* What one type of thing can show. */
typedef struct TypeLook {
    const EntityLook *look;
    const ModStates *states; /* or NULL */
    StateEffects *effects;   /* one for each state, or NULL */
    Condition *conditions;   /* of the lights, and then of the parts */
    PartLook *parts;
} TypeLook;

/* An effect that goes on. */
typedef struct Loop {
    unsigned key; /* the kind, the number of the thing, the state and the place in its list. The list is in this order */
    int effect;
    unsigned loop; /* of effect_loop_start, or 0 while it waits for a free place */
} Loop;

/* In the order of the scan. */
typedef enum LoopKind { LOOP_OBJECT, LOOP_ITEM, LOOP_PLACE } LoopKind;

/* A thing in this tick. */
typedef struct Scanned {
    LoopKind kind;
    int entity, index;
    unsigned game;
    uint32_t own;
    const TypeLook *type;
    vec3 pos, rot[3];
} Scanned;

ThingLight thing_lights[THING_LIGHTS_MAX];
ThingPart thing_parts[THING_PARTS_MAX];
int thing_light_count, thing_part_count;

static TypeLook *item_looks[SR_ITEMTYPE_CAPACITY], *object_looks[SR_OBJECTTYPE_CAPACITY], **location_looks;
static int location_count;
static Loop lists[2][EFFECTS_MAX];
static Loop *loops = lists[0], *next_loops = lists[1];
static int loop_count, next_count, old_place;

/* ---- the records ---- */

static void free_look(TypeLook **look)
{
    if (*look != NULL) {
        free((*look)->effects);
        free((*look)->conditions);
        free((*look)->parts);
        free(*look);
    }
    *look = NULL;
}

static int file_number(int kind, const char *mod, const char *name)
{
    const int number = mod_file_number(kind, mod, name);

    return number >= 0 && registry_number_loaded(kind, number) ? number : -1;
}

/* The effects of a state. The sounds of the list are for sound_loops.c. */
static int read_effects(StateEffects *out, const char *mod, const char *names)
{
    char ref[MOD_REF_SIZE];

    while (names != NULL && out->count < LOOK_LOOP_SOUNDS && mod_list_next(&names, ref, sizeof ref)) {
        const int effect = sound_mods_find(mod, ref) < 0 ? effect_mods_find(mod, ref) : -1;

        if (effect >= 0)
            out->effects[out->count++] = effect;
    }
    return out->count;
}

static void read_part(PartLook *out, const char *mod, const ModPart *part)
{
    static const vec3 axes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    int i;

    out->model = game_model(part->model);
    if (out->model < 0)
        out->model = file_number(ASSET_KIND_MODEL, mod, part->model);
    out->texture = file_number(ASSET_KIND_TEXTURE, mod, part->texture);
    memcpy(out->turn, axes, sizeof out->turn);
    for (i = 0; i < 3; i++)
        if (part->rotation[i] != 0.0f)
            rotateorientation(out->turn, &axes[i], part->rotation[i] * DEGREE);
}

/* A type that shows nothing has no look. */
static TypeLook *read_look(const char *mod, const EntityLook *look, const LookLoops *names, const ModStates *states)
{
    TypeLook *t = calloc(1, sizeof *t);
    int i, used = states != NULL && states->light_count + states->part_count > 0;

    if (t == NULL)
        return NULL;
    t->look = look;
    t->states = states;
    if (names->count > 0 && (t->effects = calloc(STATE_PLACES, sizeof *t->effects)) != NULL)
        for (i = 0; i < STATE_PLACES; i++) {
            const int place = i - ENTITY_STATE_COUNT;

            if (place < 0)
                used |= read_effects(&t->effects[i], mod, entity_look_loop(names, i));
            else if (states != NULL && place < states->state_count)
                used |= read_effects(&t->effects[i], mod, entity_look_loop(names, entity_state_number(states->states[place].name)));
        }
    if (used && states != NULL && states->light_count + states->part_count > 0) {
        t->conditions = calloc((size_t)(states->light_count + states->part_count), sizeof *t->conditions);
        t->parts = calloc((size_t)states->part_count + 1, sizeof *t->parts);
        used = t->conditions != NULL && t->parts != NULL;
        for (i = 0; i < states->light_count && used; i++)
            condition_read(states->lights[i].condition, &t->conditions[i], NULL, 0);
        for (i = 0; i < states->part_count && used; i++) {
            condition_read(states->parts[i].condition, &t->conditions[states->light_count + i], NULL, 0);
            read_part(&t->parts[i], mod, &states->parts[i]);
        }
    }
    if (!used)
        free_look(&t);
    return t;
}

void thing_looks_reload(void)
{
    int i;

    thing_looks_clear();
    for (i = 0; i < SR_ITEMTYPE_CAPACITY; i++) {
        const ItemCatalogEntry *item = item_mods_entry(i);

        free_look(&item_looks[i]);
        if (item != NULL)
            item_looks[i] = read_look(item->mod, &item->record.look, &item->record.loops, &item->record.states);
    }
    for (i = 0; i < SR_OBJECTTYPE_CAPACITY; i++) {
        const VehicleCatalogEntry *vehicle = vehicle_mods_entry(i);
        const PropCatalogEntry *prop = prop_catalog_entry(prop_mods_catalog(), i);

        free_look(&object_looks[i]);
        if (vehicle != NULL)
            object_looks[i] = read_look(vehicle->mod, &vehicle->record.look, &vehicle->record.loops, &vehicle->record.states);
        else if (prop != NULL)
            object_looks[i] = read_look(prop->mod, &prop->record.look, &prop->record.loops, &prop->record.states);
    }
    for (i = 0; i < location_count; i++)
        free_look(&location_looks[i]);
    free(location_looks);
    location_looks = calloc((size_t)map_location_end() + 1, sizeof *location_looks);
    location_count = location_looks != NULL ? map_location_end() : 0;
    for (i = 0; i < location_count; i++) {
        const char *mod = "";
        const LocationRecord *r = map_location(i, &mod);

        if (r != NULL)
            location_looks[i] = read_look(mod, NULL, &r->loops, NULL);
    }
    location_places_read(1);
}

/* effect_play.c takes the effects themselves away. */
void thing_looks_clear(void)
{
    loop_count = thing_light_count = thing_part_count = 0;
}

int thing_looks_effects(void)
{
    return loop_count;
}

/* ---- the effects ---- */

static EffectSource source_of(const Scanned *s)
{
    EffectSource source = {0};

    source.pos = s->pos;
    memcpy(source.rot, s->rot, sizeof source.rot);
    source.entity = s->entity;
    source.index = s->index;
    source.look = s->type->look;
    source.strength = 1.0f;
    return source;
}

/* The look of the type of a thing, or NULL. */
static const TypeLook *item_look(int index)
{
    return (unsigned)sr_items[index].type < SR_ITEMTYPE_CAPACITY ? item_looks[sr_items[index].type] : NULL;
}

static const TypeLook *object_look(int index)
{
    return (unsigned)sr_objects[index].type < SR_OBJECTTYPE_CAPACITY ? object_looks[sr_objects[index].type] : NULL;
}

/* The state of an effect ended. When the thing is still there, the effect of the key stop_effect plays. */
static void stop(const Loop *l)
{
    const int kind = (int)(l->key >> 28), index = (int)(l->key >> 14 & 0x3fff);
    Scanned s = {0};

    s.kind = (LoopKind)kind;
    s.entity = kind == LOOP_ITEM ? WIRE_LOOK_ITEM : kind == LOOP_OBJECT ? WIRE_LOOK_OBJECT : 0;
    s.index = index;
    if (s.entity != 0 && effect_entity_axes(s.entity, index, &s.pos, s.rot)) {
        s.type = kind == LOOP_ITEM ? item_look(index) : object_look(index);
        if (s.type != NULL) {
            const EffectSource source = source_of(&s);

            effect_loop_stop(l->loop, l->effect, &source);
            return;
        }
    }
    effect_loop_stop(l->loop, l->effect, NULL);
}

static void want(const Scanned *s, int state, int place, int effect)
{
    const unsigned key = (unsigned)s->kind << 28 | (unsigned)s->index << 14 | (unsigned)state << 8 | (unsigned)place;
    Loop *out;

    for (; old_place < loop_count && loops[old_place].key < key; old_place++)
        stop(&loops[old_place]);
    if (next_count == EFFECTS_MAX)
        return;
    out = &next_loops[next_count++];
    if (old_place < loop_count && loops[old_place].key == key && loops[old_place].effect == effect) {
        *out = loops[old_place++];
    } else {
        /* The thing with this number is another one now. */
        if (old_place < loop_count && loops[old_place].key == key)
            stop(&loops[old_place++]);
        *out = (Loop){key, effect, 0};
    }
    if (out->loop == 0) {
        const EffectSource source = source_of(s);

        out->loop = effect_loop_start(effect, &source);
    }
}

/* ---- one thing ---- */

static int get_value(const void *user, ConditionWho who, ConditionValue value, int number, double *out)
{
    const Scanned *s = user;

    if (value == CONDITION_STATE && who == CONDITION_SELF) {
        const int place = number >= ENTITY_STATE_COUNT ? mod_states_find(s->type->states, number) : -1;

        *out = number < ENTITY_STATE_COUNT ? (s->game & STATE_BIT(number)) != 0 : place >= 0 && (s->own >> place & 1u) != 0;
        return 1;
    }
    return actions_game_value(value, out);
}

static vec3 point_of(const Scanned *s, const LookPlace *at)
{
    float room[3];
    const float *place = at->has_place ? at->place : NULL;

    /* The pieces of a gun move its points. */
    if (place == NULL && at->name[0] != 0)
        place = s->entity == WIRE_LOOK_ITEM ? item_look_point(s->index, at->name, room) : entity_look_point(s->type->look, at->name);
    return place != NULL ? (vec3){place[0], place[1], place[2]} : (vec3){0.0f, 0.0f, 0.0f};
}

static void show(const Scanned *s)
{
    const TypeLook *t = s->type;
    int i, k;

    for (i = 0; t->effects != NULL && i < STATE_PLACES; i++)
        if ((i < ENTITY_STATE_COUNT ? s->game >> i & 1u : s->own >> (i - ENTITY_STATE_COUNT) & 1u) != 0)
            for (k = 0; k < t->effects[i].count; k++)
                want(s, i, k, t->effects[i].effects[k]);
    if (t->conditions == NULL)
        return;
    for (i = 0; i < t->states->light_count && thing_light_count < THING_LIGHTS_MAX; i++)
        if (condition_true(&t->conditions[i], get_value, s)) {
            const ModLight *light = &t->states->lights[i];

            thing_lights[thing_light_count++] = (ThingLight){s->entity, s->index, light, point_of(s, &light->attach_point)};
        }
    for (i = 0; i < t->states->part_count && thing_part_count < THING_PARTS_MAX; i++)
        if (t->parts[i].model >= 0 && condition_true(&t->conditions[t->states->light_count + i], get_value, s)) {
            ThingPart *out = &thing_parts[thing_part_count++];

            out->entity = s->entity;
            out->index = s->index;
            out->part = &t->states->parts[i];
            out->model = t->parts[i].model;
            out->texture = t->parts[i].texture;
            out->point = point_of(s, &out->part->attach_point);
            memcpy(out->turn, t->parts[i].turn, sizeof out->turn);
        }
}

/* ---- the tick ---- */

static void scan(Scanned *s, StatesOf kind, const TypeLook *type)
{
    s->type = type;
    if (type == NULL || !effect_entity_axes(s->entity, s->index, &s->pos, s->rot))
        return;
    s->game = entity_states_game(kind, s->index);
    s->own = entity_states_own(kind, s->index);
    show(s);
}

static void scan_places(void)
{
    int i;

    location_places_read(0);
    for (i = 0; i < location_place_count; i++) {
        const LocationPlace *p = &location_places[i];
        Scanned s = {LOOP_PLACE, 0, i};

        s.type = p->location < location_count ? location_looks[p->location] : NULL;
        /* A prop that is a place has its own keys. */
        if (s.type == NULL || p->place.kind == MAP_PLACE_PROP)
            continue;
        s.game = STATE_BIT(ENTITY_ALWAYS) | (map_place_has(&p->place, &cl_data_audio_camera.pos) ? STATE_BIT(ENTITY_INSIDE) : 0);
        s.pos = p->place.pos;
        s.rot[0].x = s.rot[1].y = s.rot[2].z = 1.0f;
        show(&s);
    }
}

void thing_looks_tick(void)
{
    Loop *swap = loops;
    int i;

    thing_light_count = thing_part_count = next_count = old_place = 0;
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        if (sr_objects[i].active && object_look(i) != NULL) {
            Scanned s = {LOOP_OBJECT, WIRE_LOOK_OBJECT, i};

            scan(&s, STATES_OBJECT, object_look(i));
        }
    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active && item_look(i) != NULL && frame_item_shows(i)) {
            Scanned s = {LOOP_ITEM, WIRE_LOOK_ITEM, i};

            scan(&s, STATES_ITEM, item_look(i));
        }
    scan_places();
    for (; old_place < loop_count; old_place++)
        stop(&loops[old_place]);
    loops = next_loops;
    next_loops = swap;
    loop_count = next_count;
}

/* ---- the draw ---- */

float thing_light_strength(const ThingLight *light, double seconds)
{
    return light->light->brightness * mod_light_pattern(light->light, seconds + light->index * BLINK_APART);
}

void thing_part_place(const ThingPart *part, double seconds, const vec3 *thing, const vec3 thing_rot[3], vec3 *pos, vec3 rot[3])
{
    vec3 turn[3], way;
    int i;

    memcpy(turn, part->turn, sizeof turn);
    if (part->part->spin != 0.0f) {
        const vec3 spin_axis = {part->part->spin_axis[0], part->part->spin_axis[1], part->part->spin_axis[2]};
        vec3 axis = effect_turned(part->turn, &spin_axis);

        normalizevector(&axis, &axis);
        rotateorientation(turn, &axis, (float)fmod(seconds * part->part->spin, 1.0) * TURN);
    }
    for (i = 0; i < 3; i++)
        rot[i] = effect_turned(thing_rot, &turn[i]);
    way = effect_turned(thing_rot, &part->point);
    addvectors(pos, thing, &way);
}
