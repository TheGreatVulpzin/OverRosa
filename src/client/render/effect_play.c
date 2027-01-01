/* The start of the effects: the parts, the sounds, the shake of the camera and the effects of the game.
 *
 * A tick starts and moves the parts, and the draw reads them, so both take the lock of the sprites. The tables have a fixed size. An effect can
 * start other effects, so a chain has a limit, and a tick has a limit too: a mod can then not stop the game.
 */
#include "mod_files.h"
#include "render/effect_parts.h"

#include <math.h>
#include <string.h>

#include "asset_core.h"
#include "asset_registry.h"
#include "attachments.h"
#include "audio/sound.h"
#include "audio/sound_create.h"
#include "audio/sound_mods.h"
#include "audio/ui_sounds.h"
#include "client.h"
#include "collide.h"
#include "effect_mods.h"
#include "random.h"
#include "render/sprite_models.h"
#include "render/sprite_pool.h"
#include "render/sprites.h"
#include "render/map_lights.h"
#include "render/night_sky.h"
#include "render/thing_looks.h"
#include "setup/combat_view.h"
#include "setup/events.h"
#include "setup/registry_reload.h"
#include "setup/scene_packets.h"
#include "setup/world_lock.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "textures/item_models.h"
#include "vectors.h"

enum {
    CHAIN_MAX = 8,
    PLAYS_PER_TICK = 1024,
    STARTS_PER_TICK = 2048,
    RUNS_MAX = 2048,
    NO_END = -1, /* the rate of an effect that goes on until effect_loop_stop */
    MUZZLE_TICKS = 4,
    MODEL_CASING = 0,
    MODEL_DEBRIS = 1,
    TICKS_MAX = 60 * 60 * 60 * 100,
    SHAKES_MAX = 64,
    PARTICLES = 6 /* how many particles smoke, sparks, blood and dust have when nobody says a number */
};

/* The numbers of a casing and of the particles of a hit (events.c). */
#define CASING_SPEED 0.01666666753590107f
#define CASING_AXIS_SPEED 0.02500000037252903f
#define PARTICLE_SPEED 0.03333333507180214f
#define PARTICLE_MIN_SPEED 0.008333333767950535f
#define PARTICLE_SIZE 0.015625f
#define STAIN_SCALE 4.0f
#define FLASH_SCALE 4.0f
#define DEBRIS_SLOWER 0.5f
#define HEIGHT_MOST 1024.0f
#define TICKS_PER_SECOND 60.0

/* An effect that waits for its delay, or that starts parts for a time. */
typedef struct Run {
    int effect;
    int wait; /* ticks before the start */
    int left; /* ticks of the rate, or NO_END */
    float due;
    char point[LOOK_NAME_SIZE];
    EffectSource source;
} Run;

/* A shake on its way to the camera. It counts ticks, as the sound and the blast of an explosion do, so the three come together when the game is slow. */
typedef struct ShakeWait {
    int ticks;
    float strength, frequency;
    double seconds;
} ShakeWait;

static Run runs[RUNS_MAX];
static int run_count;
static ShakeWait shakes[SHAKES_MAX];
static int shake_count;
static int plays_left, starts_left;
static unsigned particles_made;
static unsigned loops_made;

const EffectRecord *effect_record(int effect)
{
    return &effect_mods_catalog()->entries[effect].record;
}

/* The number of a file of a mod, or -1 when the name is empty, the registry does not hold it, or the file did not load. */
static int file_number(int kind, const char *mod, const char *name)
{
    const int number = mod_file_number(kind, mod, name);

    return number >= 0 && registry_number_loaded(kind, number) ? number : -1;
}

void effects_clear(void)
{
    world_lock_enter(WORLD_LOCK_FX);
    effect_part_count = run_count = shake_count = 0;
    /* The next tick starts the effects of the states again. */
    thing_looks_clear();
    sound_mods_clear();
    world_lock_leave(WORLD_LOCK_FX);
}

/* The size of a model, for the key "size". */
static void measure(EffectPiece *l)
{
    const Model *model = &cl_data_model[l->model];
    vec3 low = {0.0f, 0.0f, 0.0f}, high = {0.0f, 0.0f, 0.0f};
    int i;

    for (i = 0; model->render_verts != NULL && i < model->num_tris * 3; i++) {
        const vec3 *pos = (const vec3 *)((const char *)model->render_verts + (size_t)i * (size_t)model->vertex_floats * sizeof(float));

        low = i == 0 ? *pos : (vec3){fminf(low.x, pos->x), fminf(low.y, pos->y), fminf(low.z, pos->z)};
        high = i == 0 ? *pos : (vec3){fmaxf(high.x, pos->x), fmaxf(high.y, pos->y), fmaxf(high.z, pos->z)};
    }
    l->side = fmaxf(high.x - low.x, fmaxf(high.y - low.y, high.z - low.z));
    addvectors(&l->middle, &low, &high);
    scalevector(&l->middle, &l->middle, 0.5f);
}

static int always_full(const ModCurve *alpha)
{
    int i;

    for (i = 0; i < alpha->count; i++)
        if (alpha->values[i].low < 1.0f)
            return 0;
    return 1;
}

/* No key alpha_by_<input>. */
static int same_alpha(const EffectRecord *e)
{
    int i, keys = 0;

    for (i = 0; i < MOD_INPUT_COUNT; i++)
        keys += e->alpha_by.by[i].count;
    return keys == 0;
}

static void load_effect(EffectLoaded *l, const EffectCatalogEntry *entry)
{
    int i;
    const EffectRecord *e = &entry->record;
    const char *at;
    char ref[MOD_REF_SIZE];

    memset(l, 0, sizeof *l);
    l->sound = sound_mods_find(entry->mod, e->sound);
    sound_mods_expect(l->sound, e->sound_volume.high);
    l->texture = file_number(ASSET_KIND_TEXTURE, entry->mod, e->texture);
    for (at = e->model; l->piece_count < EFFECT_MODEL_MAX && mod_list_next(&at, ref, sizeof ref);) {
        EffectPiece *piece = &l->pieces[l->piece_count];

        piece->model = game_model(ref);
        if (piece->model < 0)
            piece->model = file_number(ASSET_KIND_MODEL, entry->mod, ref);
        if (piece->model < 0)
            continue;
        measure(piece);
        l->piece_count++;
    }
    condition_read(e->condition, &l->condition, NULL, 0);
    at = e->sub_effects;
    l->see_through = e->glow || e->shading != EFFECT_SHADE_SMOOTH || e->outline > 0.0f || e->soft_edge > 0.0f || !always_full(&e->alpha);
    while (l->sub_count < EFFECT_SUB_MAX && mod_list_next(&at, ref, sizeof ref))
        l->sub[l->sub_count++] = effect_mods_find(entry->mod, ref);
    for (at = e->random_effects; l->random_count < EFFECT_SUB_MAX && mod_list_next(&at, ref, sizeof ref); l->random_count++) {
        l->weight[l->random_count] = mod_name_weight(ref);
        l->weight_sum += l->weight[l->random_count];
        l->random[l->random_count] = effect_mods_find(entry->mod, ref);
    }
    l->trail = effect_mods_find(entry->mod, e->trail_effect);
    l->land = effect_mods_find(entry->mod, e->land_effect);
    l->end = effect_mods_find(entry->mod, e->end_effect);
    l->stop = effect_mods_find(entry->mod, e->stop_effect);
    for (i = 0; i < MOD_INPUT_COUNT; i++)
        l->has_inputs |= e->rate_by.by[i].count + e->size_by.by[i].count + e->alpha_by.by[i].count > 0;
    l->see_through |= l->has_inputs && !same_alpha(e);
}

void effects_reload(void)
{
    const EffectCatalog *catalog;
    int i;

    effects_clear();
    effect_mods_reload();
    sound_mods_reload();
    catalog = effect_mods_catalog();
    for (i = 0; i < catalog->count; i++)
        if (catalog->entries[i].mod[0] != 0)
            load_effect(&effect_loaded[i], &catalog->entries[i]);
    sound_mods_load_louder();
    ui_sounds_reload();
}

int effect_entity_axes(int entity, int index, vec3 *pos, vec3 rot[3])
{
    return effect_axes_of(sr_humans, sr_items, sr_objects, entity, index, pos, rot);
}

int effects_part_count(void)
{
    return effect_part_count;
}

unsigned effects_particles(void)
{
    return particles_made;
}

/* The point where an effect starts, in the axes of the thing. */
static vec3 start_point(const EffectSource *source, const LookPlace *at)
{
    const char *name = at != NULL && at->name[0] != 0 ? at->name : source->point;
    const float *place = NULL;
    float room[3];
    vec3 out = {0.0f, 0.0f, 0.0f};

    if (at != NULL && at->has_place) {
        scalevector(&out, (const vec3 *)at->place, source->scale > 0.0f ? source->scale : 1.0f);
        return out;
    }
    /* The pieces of a gun move its points. */
    if (name != NULL && source->entity == WIRE_LOOK_ITEM && (unsigned)source->index < SR_ITEM_CAPACITY)
        place = item_look_point(source->index, name, room);
    if (name != NULL && place == NULL)
        place = entity_look_point(source->look, name);
    if (place != NULL)
        out = (vec3){place[0], place[1], place[2]};
    return out;
}

/* The particles of the game: smoke and dust are pieces of debris that fly less far, and a flash with no gun is a few large sparks. */
static void base_particles(int which, const EffectSource *source, const vec3 *place)
{
    const float scale = source->scale > 0.0f ? source->scale : 1.0f;
    const int count = source->count > 0 ? source->count : PARTICLES;
    int i;

    for (i = 0; i < count; i++) {
        const float size = (float)(((unsigned)os_rand() & 31u) / 4096.0 + PARTICLE_SIZE) * scale;
        vec3 velocity;
        int made;

        getrandomvector3d((float *)&velocity, PARTICLE_SPEED * scale, PARTICLE_MIN_SPEED);
        scaleaddvectors(&velocity, &velocity, &source->dir, PARTICLE_SPEED * scale);
        if (which == BASE_SPARKS || which == BASE_FLASH) {
            made = createsprite(SPRITE_SPARK, place, &velocity, which == BASE_FLASH ? size * FLASH_SCALE : size);
        } else if (which == BASE_BLOOD) {
            made = createsprite(SPRITE_STAIN, place, &velocity, size * STAIN_SCALE);
        } else {
            vec3 rot[3];

            resetorientation(rot);
            scalevector(&velocity, &velocity, DEBRIS_SLOWER);
            made = createsprite_model(MODEL_DEBRIS, place, &velocity, rot);
        }
        particles_made += made >= 0;
    }
}

/* An effect of the base game. */
static void play_base(int which, const EffectSource *source)
{
    static const LookPlace eject = {.name = "eject"};
    vec3 place = start_point(source, which == BASE_CASING ? &eject : NULL), speed;
    int sound = -1;

    place = effect_turned(source->rot, &place);
    addvectors(&place, &place, &source->pos);
    switch (which) {
    case BASE_FLASH:
        if (source->entity == WIRE_LOOK_ITEM)
            sr_items[source->index].countdown = MUZZLE_TICKS;
        else
            base_particles(which, source, &place);
        break;
    case BASE_SMOKE:
    case BASE_SPARKS:
    case BASE_BLOOD:
    case BASE_DUST:
        base_particles(which, source, &place);
        break;
    case BASE_CASING:
        getrandomvector3d((float *)&speed, CASING_SPEED, 0.0f);
        scaleaddvectors(&speed, &speed, &source->rot[0], CASING_AXIS_SPEED);
        scaleaddvectors(&speed, &speed, &source->rot[1], CASING_AXIS_SPEED);
        createsprite_model(MODEL_CASING, &place, &speed, source->rot);
        break;
    case BASE_HIT_WALL:
    case BASE_HIT_BODY:
    case BASE_HIT_METAL:
        event_hit_look(which - BASE_HIT_WALL, &source->pos, &source->rot[1], source->strength > 0.0f);
        break;
    case BASE_FIRE_RIFLE:
    case BASE_FIRE_SMG:
    case BASE_FIRE_MAGNUM:
        play_base(BASE_FLASH, source);
        play_base(BASE_CASING, source);
        play_base(which - BASE_FIRE_RIFLE + BASE_SHOT_RIFLE, source);
        break;
    default: sound = base_sound(which); break;
    }
    if (sound >= 0 && source->strength > 0.0f)
        createsound(sound, &place, NULL, source->strength, 1.0f);
}

static int is_record(int effect)
{
    return effect >= 0 && effect < effect_mods_catalog()->count;
}

/* Keep an effect for the next ticks. A full table drops it. */
static void add_run(int effect, const EffectSource *source, int wait, int left)
{
    Run *run = &runs[run_count];

    if (run_count == RUNS_MAX)
        return;
    run_count++;
    run->effect = effect;
    run->wait = wait;
    run->left = left;
    run->due = 0.0f;
    run->source = *source;
    run->point[0] = 0;
    if (source->point != NULL)
        strncpy(run->point, source->point, sizeof run->point - 1);
    run->point[sizeof run->point - 1] = 0;
}

/* The value of an input of a thing. Return 0 when the thing does not have it. */
static int input_of(const EffectSource *source, ModInput input, float *out)
{
    const vec3 *vel = NULL;

    if (input == MOD_INPUT_DISTANCE) {
        *out = (float)vectordistance(&source->pos, &cl_data_audio_camera.pos);
        return 1;
    }
    if (source->entity == WIRE_LOOK_OBJECT) {
        const Object *o = &sr_objects[source->index];

        if (input == MOD_INPUT_RPM)
            *out = (float)o->rpm_net;
        if (input == MOD_INPUT_SLIP)
            *out = fminf(fmaxf(vehicle_slip(o), 0.0f), 1.0f);
        if (input != MOD_INPUT_SPEED)
            return 1;
        vel = &o->vel;
    } else if (source->entity == WIRE_LOOK_ITEM) {
        vel = &sr_items[source->index].vel;
    } else if (source->entity == WIRE_LOOK_HUMAN) {
        vel = &sr_humans[source->index].vel;
    }
    if (vel == NULL || input != MOD_INPUT_SPEED)
        return 0;
    *out = vectorlength(vel);
    return 1;
}

/* What the pairs of a key <key>_by_<input> give now for all the inputs together. */
static float factor_by(const ModInputs *by, const EffectSource *source)
{
    float factor = 1.0f, value;
    int i;

    for (i = 0; i < MOD_INPUT_COUNT; i++)
        if (by->by[i].count > 0 && input_of(source, (ModInput)i, &value))
            factor *= mod_pairs_at(&by->by[i], value, 1.0f);
    return factor;
}

static void start_parts(int effect, const EffectSource *source, int count)
{
    EffectSource own;
    const EffectLoaded *l = &effect_loaded[effect];
    const vec3 point = start_point(source, &effect_record(effect)->attach_point);

    /* A part with no model that loaded shows nothing. */
    if (effect_record(effect)->model[0] != 0 ? l->piece_count == 0 : l->texture < 0 && effect_record(effect)->light.count == 0)
        return;
    if (l->has_inputs && count > 0) {
        own = *source;
        own.size_by = factor_by(&effect_record(effect)->size_by, source);
        own.alpha_by = factor_by(&effect_record(effect)->alpha_by, source);
        if (!(own.size_by > 0.0f) || !(own.alpha_by > 0.0f))
            return;
        source = &own;
    }
    for (; count > 0 && starts_left > 0; count--, starts_left--)
        effect_part_start(effect, source, &point);
}

static void play_locked(int effect, const EffectSource *source);

/* A height counts in the size of the effect: an effect with a scale of 2 reaches the ground from two times as high. */
static int get_height(const void *user, ConditionWho who, ConditionValue value, int number, double *out)
{
    const EffectSource *source = user;

    (void)who;
    (void)number;
    *out = height_over_level(&source->pos, HEIGHT_MOST) / source->scale;
    return value == CONDITION_HEIGHT;
}

/* The size and the speed of an effect, on top of the ones of the effect that started it. */
static EffectSource scaled(const EffectSource *source, const EffectRecord *e)
{
    EffectSource own = *source;

    own.scale = (source->scale > 0.0f ? source->scale : 1.0f) * e->scale;
    own.time_scale = (source->time_scale > 0.0f ? source->time_scale : 1.0f) * e->time_scale;
    return own;
}

/* The ticks of the game for the ticks of an effect. */
static int game_ticks(float ticks, float time_scale)
{
    ticks /= time_scale;
    return ticks < (float)TICKS_MAX ? (int)(ticks + 0.5f) : TICKS_MAX;
}

static void shake_camera(const EffectRecord *e, const vec3 *place, float scale, float time_scale)
{
    const float distance = (float)vectordistance(place, &cl_data_audio_camera.pos), far = distance / (e->shake_range * scale);
    /* The scale changes the size of the effect only. A wave has the same speed for all sizes, as a sound. */
    const float ticks = e->shake_wave_speed > 0.0f ? distance / e->shake_wave_speed : 0.0f;
    ShakeWait shake;

    if (!(e->shake > 0.0f))
        return;
    combat_view_blast(place, e->shake_range * scale);
    if (!(far < 1.0f))
        return;
    shake.ticks = ticks < (float)TICKS_MAX ? (int)ticks : TICKS_MAX;
    shake.strength = e->shake * (1.0f - far);
    shake.seconds = game_ticks((float)e->shake_duration, time_scale) / TICKS_PER_SECOND;
    shake.frequency = e->shake_frequency;
    if (shake.ticks < 1)
        scene_shake(shake.strength, shake.seconds, shake.frequency);
    else if (shake_count < SHAKES_MAX)
        shakes[shake_count++] = shake;
}

/* Start an effect whose delay is over. */
static void start_effect(int effect, const EffectSource *source)
{
    const EffectRecord *e = effect_record(effect);
    const EffectLoaded *l = &effect_loaded[effect];
    EffectSource own = scaled(source, e), next;
    vec3 point, place;
    int i, pick;

    point = start_point(&own, &e->attach_point);
    place = effect_turned(source->rot, &point);
    addvectors(&place, &place, &source->pos);
    if (l->sound >= 0 && source->strength > 0.0f)
        sound_mods_play(l->sound, &place, mod_range_at(&e->sound_volume, effect_chance()) * source->strength, mod_range_at(&e->sound_pitch, effect_chance()));
    shake_camera(e, &place, own.scale, own.time_scale);
    start_parts(effect, &own, source->count > 0 ? source->count : e->count);
    if (e->rate > 0.0f)
        add_run(effect, &own, 0, own.loop != 0 ? NO_END : game_ticks((float)e->duration, own.time_scale));
    next = own;
    next.depth++;
    /* Each effect of the list has a count of its own. */
    next.count = 0;
    for (i = 0; i < l->sub_count; i++)
        play_locked(l->sub[i], &next);
    if (l->weight_sum > 0) {
        pick = (int)(effect_chance() * (float)l->weight_sum);
        for (i = 0; i < l->random_count - 1 && pick >= l->weight[i]; i++)
            pick -= l->weight[i];
        play_locked(l->random[i], &next);
    }
}

/* A sound that plays where an effect can. */
static void play_sound(int sound, const EffectSource *source)
{
    vec3 place = start_point(source, NULL);

    if (!(source->strength > 0.0f))
        return;
    place = effect_turned(source->rot, &place);
    addvectors(&place, &place, &source->pos);
    sound_mods_play(sound, &place, source->strength, 1.0f);
}

static void play_locked(int effect, const EffectSource *source)
{
    EffectSource own;
    int wait;

    if (effect < 0 || source->depth >= CHAIN_MAX || plays_left <= 0)
        return;
    plays_left--;
    if (!is_record(effect)) {
        if (effect >= EFFECT_SOUND_FIRST)
            play_sound(effect - EFFECT_SOUND_FIRST, source);
        else if (effect >= EFFECT_BASE_FIRST)
            play_base(effect - EFFECT_BASE_FIRST, source);
        return;
    }
    own = scaled(source, effect_record(effect));
    if (effect_loaded[effect].condition.count > 0 && !condition_true(&effect_loaded[effect].condition, get_height, &own))
        return;
    if (source->trail && effect_record(effect)->rate > 0.0f) {
        start_parts(effect, &own, 1);
        return;
    }
    wait = game_ticks(mod_range_at(&effect_record(effect)->delay, effect_chance()), own.time_scale);
    if (wait > 0)
        add_run(effect, source, wait, 0);
    else
        start_effect(effect, source);
}

void effect_play(int effect, const EffectSource *source)
{
    world_lock_enter(WORLD_LOCK_FX);
    play_locked(effect, source);
    world_lock_leave(WORLD_LOCK_FX);
}

unsigned effect_loop_start(int effect, const EffectSource *source)
{
    EffectSource own = *source;

    /* Each effect of a chain can need a place. */
    if (plays_left <= 0 || run_count + CHAIN_MAX > RUNS_MAX)
        return 0;
    if (++loops_made == 0)
        loops_made = 1;
    own.loop = loops_made;
    play_locked(effect, &own);
    return own.loop;
}

void effect_loop_stop(unsigned loop, int effect, const EffectSource *source)
{
    int i = 0;

    if (loop == 0)
        return;
    while (i < run_count)
        if (runs[i].source.loop == loop)
            runs[i] = runs[--run_count];
        else
            i++;
    if (source != NULL && is_record(effect))
        play_locked(effect_loaded[effect].stop, source);
}

/* The sound of the game that an effect of the game plays, or -1. */
static int base_sound(int which)
{
    switch (which) {
    case BASE_SHOT_RIFLE: return sr_data_soundlist.shot_rifle;
    case BASE_SHOT_SMG: return sr_data_soundlist.shot_smg;
    case BASE_SHOT_MAGNUM: return sr_data_soundlist.shot_magnum;
    case BASE_MAGAZINE: return sr_data_soundlist.magazine;
    case BASE_CASING_LAND: return sr_data_soundlist.shell_hit;
    default: return -1;
    }
}

/* "is_music": the sound takes the place of the music for its time. */
static void sounds_locked(int effect, int depth, int is_music)
{
    const EffectLoaded *l;
    int i, sound;

    if (effect < 0 || depth >= CHAIN_MAX || plays_left <= 0)
        return;
    plays_left--;
    if (effect >= EFFECT_SOUND_FIRST) {
        sound_mods_play_ui(effect - EFFECT_SOUND_FIRST, 1.0f, 1.0f, is_music);
        return;
    }
    if (!is_record(effect)) {
        sound = base_sound(effect - EFFECT_BASE_FIRST);
        if (sound >= 0)
            sound_mods_play_ui(SOUND_MODS_FILES + sound, 1.0f, 1.0f, is_music);
        return;
    }
    l = &effect_loaded[effect];
    if (l->sound >= 0)
        sound_mods_play_ui(l->sound, mod_range_at(&effect_record(effect)->sound_volume, effect_chance()), mod_range_at(&effect_record(effect)->sound_pitch, effect_chance()),
                           is_music);
    for (i = 0; i < l->sub_count; i++)
        sounds_locked(l->sub[i], depth + 1, is_music);
    if (l->random_count > 0)
        sounds_locked(l->random[(int)(effect_chance() * (float)l->random_count)], depth + 1, is_music);
}

void effect_play_sounds(int effect, int is_music)
{
    world_lock_enter(WORLD_LOCK_FX);
    /* The main menu has no ticks, so the limit of a tick starts again here. */
    plays_left = PLAYS_PER_TICK;
    sounds_locked(effect, 0, is_music);
    world_lock_leave(WORLD_LOCK_FX);
}

/* The effects that wait or run on. A thing that is gone leaves its effect at the last place. */
static void tick_runs(void)
{
    int i = 0;

    while (i < run_count) {
        /* A start can add a run and move no other one, so the copy is safe. */
        Run run = runs[i];
        int stays = 1;

        if (run.source.entity != 0 && !effect_entity_axes(run.source.entity, run.source.index, &run.source.pos, run.source.rot))
            run.source.entity = 0;
        run.source.point = run.point[0] != 0 ? run.point : NULL;
        if (run.wait > 0) {
            if (--run.wait == 0) {
                start_effect(run.effect, &run.source);
                stays = 0;
            }
        } else {
            run.due += effect_record(run.effect)->rate / 60.0f * run.source.time_scale *
                       (effect_loaded[run.effect].has_inputs ? factor_by(&effect_record(run.effect)->rate_by, &run.source) : 1.0f);
            start_parts(run.effect, &run.source, (int)run.due);
            run.due -= floorf(run.due);
            stays = run.left == NO_END || --run.left > 0;
        }
        if (stays)
            runs[i++] = run;
        else
            runs[i] = runs[--run_count];
    }
}

static void tick_shakes(void)
{
    int i = 0;

    while (i < shake_count) {
        const ShakeWait shake = shakes[i];

        if (shake.ticks > 1) {
            shakes[i++].ticks--;
            continue;
        }
        shakes[i] = shakes[--shake_count];
        scene_shake(shake.strength, shake.seconds, shake.frequency);
    }
}

void effects_tick(void)
{
    world_lock_enter(WORLD_LOCK_FX);
    plays_left = PLAYS_PER_TICK;
    starts_left = STARTS_PER_TICK;
    thing_looks_tick();
    map_lights_tick();
    night_sky_tick();
    tick_runs();
    tick_shakes();
    sound_mods_tick();
    effect_parts_tick(play_locked);
    world_lock_leave(WORLD_LOCK_FX);
}
