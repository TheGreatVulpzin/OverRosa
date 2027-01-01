/* The scene packets of OverRosa slice S2b on the client. The state here is only for the draw. The game code never
 * reads it, and a server cannot change the collision, the physics or any rule with it. Each state goes away when its
 * time is over, when the session of mods ends, or when the server clears it. */
#include "setup/scene_packets.h"

#include <math.h>
#include <string.h>

#include "asset_core.h"
#include "audio/sound_create.h"
#include "audio/sound_mods.h"
#include "client.h"
#include "entity_states.h"
#include "effect_mods.h"
#include "input/keyboard.h"
#include "item_mods.h"
#include "vehicle_mods.h"
#include "prop_mods.h"
#include "random.h"
#include "render/camera_shake.h"
#include "sr_os.h"
#include "render/draw2d.h"
#include "render/effect_play.h"
#include "render/font_letters.h"
#include "render/sprite_models.h"
#include "render/sprite_pool.h"
#include "render/sprites.h"
#include "menu/shop.h"
#include "render/status_view.h"
#include "render/text.h"
#include "render/view.h"
#include "textures/opengl.h"
#include "textures/prop_clips.h"
#include "setup/registry_reload.h"
#include "setup/scene_text.h"
#include "setup/world_lock.h"
#include "sr_math.h"
#include "sr_runtime.h"
#include "system_libs.h"
#include "mission_mods.h"
#include "teams.h"
#include "vectors.h"

#define TENTH_MS 100u
#define LOOK_TABLE 64
/* The speed of a particle, in the units of the game for one tick (the values of a hit of a bullet). */
#define EFFECT_SPEED 0.03333333507180214f
#define EFFECT_MIN_SPEED 0.008333333767950535f
#define EFFECT_PARTICLES 6 /* the same number as in effect_play.c */
#define SERVER_SHAKE_FREQUENCY 20.0f
#define SCREEN_WIDTH 1024.0f
#define SCREEN_HEIGHT 640.0f
#define MARKER_TEXT_SIZE 16.0f
#define MARKER_SQUARE 12.0f
#define MARKER_EDGE 24.0f
#define NO_TEXTURE (-1)
#define DRAW_CENTER_X 1
#define DRAW_CENTER_Y 4
#define DRAW_CENTER_BOTH (DRAW_CENTER_X | DRAW_CENTER_Y)
#define COLOR_SCALE (1.0f / 255.0f)
#define HOUR_RADIANS 0.2617993877991494f
#define NEAR_Z 0.0625f
#define HOURS_NOON 12.0f

typedef struct Timed {
    int used;
    int forever; /* a part of the world with 0 tenths: no end */
    uint32_t start_ms;
    uint32_t until_ms;
} Timed;

/* The point of the game of a state (WireGamePoint). "at" is the event of the point in the count of event_clock, from the moment that the client
 * plays the round of the point ("placed"). */
typedef struct Point {
    int known;
    int placed;
    WireGamePoint point;
    uint32_t at;
} Point;

typedef struct AppearanceEntry {
    int used;
    WireAppearance appearance;
    Point point;
} AppearanceEntry;

/* What the server told about the states of a thing. */
typedef struct StateEntry {
    int used;
    ToldStates states;
    Point point;
} StateEntry;

typedef struct TagEntry {
    Timed time;
    uint32_t sequence;
    Point point;
    WireTag tag;
} TagEntry;

/* The last tag show of a slot. */
typedef struct TagShown {
    int known;
    uint32_t sequence;
    uint8_t hidden;
} TagShown;

/* A particle of an effect with a texture of a mod. Its time is in milliseconds. */
typedef struct SceneParticle {
    int used;
    int texture;
    int effect; /* BaseEffect */
    vec3 pos, vel;
    float size;
    uint32_t start_ms, life_ms, last_ms;
} SceneParticle;

#define PARTICLE_TABLE 128
#define PARTICLE_LIFE_MIN_MS 600u
#define PARTICLE_LIFE_RANGE_MS 600u
#define TICK_MS 16.6666f
#define SMOKE_RISE 0.0004f
#define PARTICLE_GRAVITY 0.0027222223579883575f
#define PARTICLE_GROWTH 1.5f
#define PARTICLE_SIZE 0.25f
#define TAG_TEXT_SIZE 0.5f
#define TAG_NEAR_STEP 1.0f
#define TAG_FAR_STEP 2.0f
#define TAG_EDGE_FADE 4.0f
#define DEGREES_RADIANS 0.017453292519943295f
#define TAG_HEIGHT_HUMAN 1.5f
#define TAG_HEIGHT_ITEM 0.4f
#define TAG_HEIGHT_OBJECT 1.5f
#define BILLBOARD_FLAGS 5

typedef struct MarkerEntry {
    Timed time;
    WireMarker marker;
} MarkerEntry;

static SceneStats stats;
static AppearanceEntry appearances[LOOK_TABLE];
static AppearanceEntry forced_appearances[LOOK_TABLE];
static MarkerEntry markers[WIRE_MARKER_SLOTS];
/* The states now, and the ones of a packet that came before the events of its point. */
static StateEntry states_now[STATES_KINDS][WIRE_LOOK_INDEX_MAX], states_next[STATES_KINDS][WIRE_LOOK_INDEX_MAX];
static TagEntry tags[WIRE_TAG_SLOTS];
static TagShown tag_shown[WIRE_TAG_SLOTS];
static SceneParticle particles[PARTICLE_TABLE];
static Timed shake_time, fade_time, hold_time, tint_time, fog_time, hour_time, color_time;
static WireCamera shake, fade, hold;
static uint8_t tint_rgba[4];
static float fog_distance, hour_value;
static uint8_t ambient_rgb[3];
/* The audio camera before scene_camera_begin changed it. */
static vec3 saved_pos, saved_rot[3];
static int camera_changed;

static uint32_t event_clock(void);

static uint32_t now_ms(void)
{
    return SDL_GetTicks();
}

static void start(Timed *time, int tenths)
{
    time->used = 1;
    time->forever = 0;
    time->start_ms = now_ms();
    time->until_ms = time->start_ms + (uint32_t)tenths * TENTH_MS;
}

/* The part of the time that is left, from 1 at the start to 0 at the end. */
static float left(const Timed *time)
{
    uint32_t now = now_ms(), length = time->until_ms - time->start_ms;

    if (time->used && time->forever)
        return 1.0f;
    if (!time->used || length == 0 || (int32_t)(now - time->until_ms) >= 0)
        return 0.0f;
    return (float)(time->until_ms - now) / (float)length;
}

static void drop_if_over(Timed *time)
{
    if (time->used && !time->forever && (int32_t)(now_ms() - time->until_ms) >= 0)
        time->used = 0;
}

/* Take the states away that are over. The end of a session of mods ends them all: a server that left cannot leave a camera or a
 * color on the screen. A local game has no session, and its actions show texts too (action_view.c). */
static void expire(void)
{
    static int had_session;
    const int session = asset_core_session_active();
    int i;

    if (had_session && !session)
        scene_clear_all();
    had_session = session;
    event_clock();
    drop_if_over(&shake_time);
    drop_if_over(&fade_time);
    drop_if_over(&hold_time);
    drop_if_over(&tint_time);
    drop_if_over(&fog_time);
    drop_if_over(&hour_time);
    drop_if_over(&color_time);
    for (i = 0; i < WIRE_MARKER_SLOTS; i++)
        drop_if_over(&markers[i].time);
    stats.markers_active = 0;
    for (i = 0; i < WIRE_MARKER_SLOTS; i++)
        stats.markers_active += markers[i].time.used;
    stats.statuses_active = status_view_count();
    for (i = 0; i < WIRE_TAG_SLOTS; i++)
        drop_if_over(&tags[i].time);
    stats.tags_active = 0;
    for (i = 0; i < WIRE_TAG_SLOTS; i++)
        stats.tags_active += tags[i].time.used;
    stats.shake_active = shake_time.used;
    stats.fade_active = fade_time.used;
    stats.hold_active = hold_time.used;
    stats.tint_active = tint_time.used;
    stats.fog_active = fog_time.used;
    stats.hour_active = hour_time.used;
    stats.sky_color_active = color_time.used;
}

void scene_clear_all(void)
{
    memset(appearances, 0, sizeof appearances);
    stats.appearances_active = 0;
    memset(states_now, 0, sizeof states_now);
    memset(states_next, 0, sizeof states_next);
    memset(markers, 0, sizeof markers);
    status_view_clear();
    shop_menu_clear();
    teams_told_clear();
    missions_told_clear();
    memset(tags, 0, sizeof tags);
    memset(tag_shown, 0, sizeof tag_shown);
    scene_text_clear();
    memset(particles, 0, sizeof particles);
    memset(&shake_time, 0, sizeof shake_time);
    camera_shake_clear();
    memset(&fade_time, 0, sizeof fade_time);
    memset(&hold_time, 0, sizeof hold_time);
    memset(&tint_time, 0, sizeof tint_time);
    memset(&fog_time, 0, sizeof fog_time);
    memset(&hour_time, 0, sizeof hour_time);
    memset(&color_time, 0, sizeof color_time);
    stats.looks_active = 0;
}

/* ---- the life of an entity ---- */

typedef enum Life {
    LIFE_NOW,   /* the state is for the entity that has the index now */
    LIFE_LATER, /* the client has not read the events before the point yet, so the entity may not be there */
    LIFE_OVER   /* the entity of the state is gone */
} Life;

/* The count of the events after the last event that made or removed the entity of an index. */
static uint32_t lives[WIRE_LOOK_ENTITY_COUNT][WIRE_LOOK_INDEX_MAX];
/* The count at the start of the round. */
static uint32_t round_start;

static uint32_t events_read;

/* The number of the next event that the client reads, as a count that never goes back. The game counts 16 bits and starts at 0 in each round. */
static uint32_t event_clock(void)
{
    events_read += (uint16_t)((uint16_t)sr_data_blocktemp.last_event - (uint16_t)events_read);
    return events_read;
}

/* Find the place of a point again. A client that joins the same round again starts at event 0, so a place from before the start is wrong. */
static void place_again(Point *point)
{
    if (point->point.round == (uint16_t)sr_game.round_number)
        point->placed = 0;
}

void scene_round_started(void)
{
    int kind, i;

    effects_clear();
    events_read = (events_read | 0xffffu) + 1u;
    round_start = events_read;
    for (i = 0; i < LOOK_TABLE; i++)
        place_again(&appearances[i].point);
    for (i = 0; i < WIRE_TAG_SLOTS; i++)
        place_again(&tags[i].point);
    for (kind = 0; kind < STATES_KINDS; kind++)
        for (i = 0; i < WIRE_LOOK_INDEX_MAX; i++) {
            place_again(&states_now[kind][i].point);
            place_again(&states_next[kind][i].point);
        }
}

static Point point_of(const SceneStamp *stamp)
{
    Point point;

    memset(&point, 0, sizeof point);
    if (stamp != NULL) {
        point.known = stamp->has_point;
        point.point = stamp->point;
    }
    return point;
}

/* The life of the entity that a state is for. A packet comes by itself, and the events come in order, so a packet can be here before the event that
 * makes its entity, or after the event that removes it. */
static Life life_of(int entity, int index, Point *point)
{
    const uint32_t now = event_clock();

    if (!point->known || entity <= 0 || entity >= WIRE_LOOK_ENTITY_COUNT || index < 0 || index >= WIRE_LOOK_INDEX_MAX)
        return LIFE_NOW;
    if (!point->placed) {
        if ((uint16_t)sr_game.round_number != point->point.round)
            return LIFE_LATER;
        point->at = now + (uint32_t)(int32_t)(int16_t)(uint16_t)(point->point.event - (uint16_t)now);
        point->placed = 1;
    }
    if ((int32_t)(point->at - round_start) < 0 || (int32_t)(point->at - lives[entity][index]) < 0)
        return LIFE_OVER;
    return (int32_t)(point->at - now) > 0 ? LIFE_LATER : LIFE_NOW;
}

static int told_states(StatesOf kind, int index, ToldStates *out)
{
    const int entity = kind == STATES_ITEM ? WIRE_LOOK_ITEM : WIRE_LOOK_OBJECT;
    StateEntry *at, *next;

    if ((unsigned)index >= WIRE_LOOK_INDEX_MAX)
        return 0;
    at = &states_now[kind][index];
    next = &states_next[kind][index];
    if (next->used) {
        const Life life = life_of(entity, index, &next->point);

        if (life == LIFE_NOW)
            *at = *next;
        if (life != LIFE_LATER)
            next->used = 0;
    }
    if (at->used && life_of(entity, index, &at->point) == LIFE_OVER)
        at->used = 0;
    *out = at->states;
    return at->used;
}

void scene_entity_state(const WireEntityState *state, const SceneStamp *stamp)
{
    StateEntry *next = &states_next[state->entity == WIRE_LOOK_ITEM ? STATES_ITEM : STATES_OBJECT][state->index];

    stats.entity_states++;
    entity_states_set_told(told_states);
    next->used = 1;
    next->states.own = state->own;
    next->states.game = ((state->game & WIRE_ENTITY_STATE_BRAKE) != 0 ? STATE_BIT(ENTITY_BRAKE) : 0) |
                        ((state->game & WIRE_ENTITY_STATE_BROKEN) != 0 ? STATE_BIT(ENTITY_BROKEN) : 0);
    next->point = point_of(stamp);
}

/* The points of an item type or of a vehicle type, or NULL. */
static const EntityLook *entity_look_of(int entity, int index)
{
    if (entity == WIRE_LOOK_ITEM) {
        const ItemCatalogEntry *entry = item_mods_entry(sr_data_item[index].type);

        return entry != NULL ? &entry->record.look : NULL;
    }
    if (entity == WIRE_LOOK_OBJECT) {
        const VehicleCatalogEntry *vehicle = vehicle_mods_entry(sr_data_object[index].type);
        const PropCatalogEntry *prop = prop_catalog_entry(prop_mods_catalog(), sr_data_object[index].type);

        return vehicle != NULL ? &vehicle->record.look : prop != NULL ? &prop->record.look : NULL;
    }
    return NULL;
}

/* ---- the effect ---- */

/* The particles of an effect that has a texture of a mod. A full table drops the new particles. */
static void spawn_particles(const WireEffect *effect)
{
    const float scale = effect->scale > 0.0f ? effect->scale : 1.0f;
    const int count = effect->count > 0 ? effect->count : EFFECT_PARTICLES;
    int i, p = 0;

    for (i = 0; i < count; i++) {
        SceneParticle *particle = NULL;
        vec3 velocity;

        for (; p < PARTICLE_TABLE; p++)
            if (!particles[p].used) {
                particle = &particles[p++];
                break;
            }
        if (particle == NULL)
            return;
        getrandomvector3d((float *)&velocity, EFFECT_SPEED * scale, EFFECT_MIN_SPEED);
        velocity.x += effect->dir[0] * EFFECT_SPEED * scale;
        velocity.y += effect->dir[1] * EFFECT_SPEED * scale;
        velocity.z += effect->dir[2] * EFFECT_SPEED * scale;
        particle->used = 1;
        particle->texture = effect->texture;
        particle->effect = effect->effect;
        particle->pos = (vec3){effect->place[0], effect->place[1], effect->place[2]};
        particle->vel = velocity;
        particle->size = PARTICLE_SIZE * scale;
        particle->start_ms = particle->last_ms = now_ms();
        particle->life_ms = PARTICLE_LIFE_MIN_MS + (unsigned)os_rand() % PARTICLE_LIFE_RANGE_MS;
        stats.textured_particles++;
    }
}

/* The up axis points along a direction, as at the hit of a bullet. */
static void axes_along(const float dir[3], vec3 rot[3])
{
    rot[1] = (vec3){dir[0], dir[1], dir[2]};
    if (vectorlength(&rot[1]) < 0.001f) {
        resetorientation(rot);
        return;
    }
    normalizevector(&rot[1], &rot[1]);
    crossproduct(&rot[0], &rot[1], fabsf(rot[1].y) < 0.7f ? &sr_data_yaxis : &sr_data_xaxis);
    normalizevector(&rot[0], &rot[0]);
    crossproduct(&rot[2], &rot[0], &rot[1]);
}

void scene_effect(const WireEffect *effect, const SceneStamp *stamp)
{
    const int number = effect_catalog_from_wire(effect_mods_catalog(), effect->effect);
    const unsigned before = effects_particles();
    EffectSource source = {0};
    Point point = point_of(stamp);

    stats.effects++;
    if (effect->texture != 0 && effect->effect >= BASE_SMOKE && effect->effect <= BASE_DUST) {
        spawn_particles(effect);
        return;
    }
    source.pos = (vec3){effect->place[0], effect->place[1], effect->place[2]};
    source.dir = (vec3){effect->dir[0], effect->dir[1], effect->dir[2]};
    axes_along(effect->dir, source.rot);
    /* The client can have the entity later than the packet, or have lost it. The effect then shows at the place of the packet. */
    if (effect->entity != 0 && life_of(effect->entity, effect->index, &point) == LIFE_NOW &&
        effect_entity_axes(effect->entity, effect->index, &source.pos, source.rot)) {
        source.entity = effect->entity;
        source.index = effect->index;
        source.look = entity_look_of(effect->entity, effect->index);
    }
    source.count = effect->count;
    source.scale = effect->scale;
    source.strength = 1.0f;
    /* An action of the own game has no packet, so no stamp. */
    if (stamp != NULL && stamp->has_point)
        sound_mods_seed((unsigned)stamp->point.round << 16 | stamp->point.event);
    effect_play(number, &source);
    sound_mods_seed(0);
    stats.effect_sprites += effects_particles() - before;
}

static int same_entity(const AppearanceEntry *entry, int entity, int index)
{
    return entry->used && entry->appearance.entity == entity && entry->appearance.index == index;
}

void scene_entity_changed(int entity, int index, int active)
{
    int i;

    if (entity <= 0 || entity >= WIRE_LOOK_ENTITY_COUNT || index < 0 || index >= WIRE_LOOK_INDEX_MAX)
        return;
    lives[entity][index] = event_clock() + 1u;
    if (active)
        return;
    /* A server that gives no point: the state goes with the entity that the client sees go. */
    if (entity != WIRE_LOOK_HUMAN && !states_now[entity == WIRE_LOOK_ITEM ? STATES_ITEM : STATES_OBJECT][index].point.known)
        states_now[entity == WIRE_LOOK_ITEM ? STATES_ITEM : STATES_OBJECT][index].used = 0;
    for (i = 0; i < LOOK_TABLE; i++)
        if (!appearances[i].point.known && same_entity(&appearances[i], entity, index))
            appearances[i].used = 0;
}

/* ---- the appearance ---- */

static int has_look(const WireAppearance *a)
{
    return a->model != 0 || a->texture != 0;
}

static int has_body(const WireAppearance *a)
{
    return a->body != 0 || a->skin != 0 || a->has_parts || a->scale != 0;
}

static void count_appearances(void)
{
    int i;

    stats.looks_active = 0;
    stats.appearances_active = 0;
    for (i = 0; i < LOOK_TABLE; i++) {
        stats.looks_active += appearances[i].used && has_look(&appearances[i].appearance);
        stats.appearances_active += appearances[i].used && has_body(&appearances[i].appearance);
    }
}

/* A free place of the table. A full table gives the place of a state that is over, or of one that waits for another round. */
static AppearanceEntry *free_appearance(void)
{
    AppearanceEntry *waits = NULL;
    int i;

    for (i = 0; i < LOOK_TABLE; i++)
        if (!appearances[i].used)
            return &appearances[i];
    for (i = 0; i < LOOK_TABLE; i++) {
        AppearanceEntry *entry = &appearances[i];

        if (life_of(entry->appearance.entity, entry->appearance.index, &entry->point) == LIFE_OVER)
            return entry;
        if (waits == NULL && entry->point.known && !entry->point.placed)
            waits = entry;
    }
    return waits;
}

void scene_appearance(const WireAppearance *a, const SceneStamp *stamp)
{
    AppearanceEntry *entry = NULL;
    int i;

    stats.looks++;
    stats.appearances++;
    for (i = 0; i < LOOK_TABLE && entry == NULL; i++)
        if (same_entity(&appearances[i], a->entity, a->index))
            entry = &appearances[i];
    /* A packet with only the entity takes the appearance away. A full table ignores the packet. */
    if (!has_look(a) && !has_body(a)) {
        if (entry != NULL)
            entry->used = 0;
    } else if (entry != NULL || (entry = free_appearance()) != NULL) {
        entry->used = 1;
        entry->appearance = *a;
        entry->point = point_of(stamp);
    }
    count_appearances();
}

int scene_appearance_find(int entity, int index, WireAppearance *out)
{
    int i;

    for (i = 0; i < LOOK_TABLE; i++)
        if (same_entity(&forced_appearances[i], entity, index)) {
            *out = forced_appearances[i].appearance;
            return 1;
        }
    if (!asset_core_session_active())
        return 0;
    for (i = 0; i < LOOK_TABLE; i++) {
        Life life;

        if (!same_entity(&appearances[i], entity, index))
            continue;
        life = life_of(entity, index, &appearances[i].point);
        if (life == LIFE_OVER) {
            appearances[i].used = 0;
            count_appearances();
        }
        if (life != LIFE_NOW)
            return 0;
        *out = appearances[i].appearance;
        return 1;
    }
    return 0;
}

int scene_look_find(int entity, int index, int *model, int *texture)
{
    WireAppearance look;

    *model = 0;
    *texture = 0;
    if (!scene_appearance_find(entity, index, &look))
        return 0;
    /* The file can go with its mod while the look is on: then the base file stays. */
    if (look.model != 0 && registry_number_loaded(ASSET_KIND_MODEL, look.model))
        *model = look.model;
    if (look.texture != 0 && registry_number_loaded(ASSET_KIND_TEXTURE, look.texture))
        *texture = look.texture;
    return *model != 0 || *texture != 0;
}

void scene_appearance_force(const WireAppearance *a)
{
    int i;

    for (i = 0; i < LOOK_TABLE; i++)
        if (!forced_appearances[i].used || (forced_appearances[i].appearance.entity == a->entity && forced_appearances[i].appearance.index == a->index)) {
            forced_appearances[i].used = 1;
            forced_appearances[i].appearance = *a;
            return;
        }
}

/* ---- the camera ---- */

void scene_camera(const WireCamera *camera)
{
    stats.cameras++;
    switch (camera->kind) {
    case WIRE_CAMERA_CLEAR:
        memset(&shake_time, 0, sizeof shake_time);
        memset(&fade_time, 0, sizeof fade_time);
        memset(&hold_time, 0, sizeof hold_time);
        break;
    case WIRE_CAMERA_SHAKE:
        shake = *camera;
        start(&shake_time, camera->tenths);
        break;
    case WIRE_CAMERA_FADE:
        fade = *camera;
        start(&fade_time, camera->tenths);
        break;
    default:
        hold = *camera;
        start(&hold_time, camera->tenths);
        break;
    }
}

/* The turn of a camera that looks from "pos" at "target": the rows are the right, the up and the back of the view. The
 * view looks along the minus z axis when the turn is the identity. Return 0 when the two places are the same. */
static int look_at(vec3 rot[3], const float pos[3], const float target[3])
{
    vec3 forward = {target[0] - pos[0], target[1] - pos[1], target[2] - pos[2]};
    vec3 up = {0.0f, 1.0f, 0.0f};
    vec3 right;

    if (vectorlength(&forward) < NEAR_Z)
        return 0;
    normalizevector(&forward, &forward);
    /* A view straight up or down has no right: the x axis is used. */
    if (fabsf(forward.y) > 0.999f)
        up = (vec3){0.0f, 0.0f, -1.0f};
    crossproduct(&right, &forward, &up);
    normalizevector(&right, &right);
    rot[0] = right;
    crossproduct(&rot[1], &right, &forward);
    normalizevector(&rot[1], &rot[1]);
    rot[2].x = -forward.x;
    rot[2].y = -forward.y;
    rot[2].z = -forward.z;
    return 1;
}

void scene_shake(float strength, double seconds, float frequency)
{
    camera_shake_start(prop_clips_clock(), strength, seconds, frequency);
}

void scene_camera_begin(void)
{
    const double now = prop_clips_clock();
    CameraShake sum = {0};
    int shakes;
    vec3 rot[3];

    camera_changed = 0;
    expire();
    /* The menu key ends a hold: a server can never keep the player in a view. */
    if (hold_time.used && cl_data_keyboard[KEY_ESCAPE])
        hold_time.used = 0;
    world_lock_enter(WORLD_LOCK_FX);
    shakes = camera_shake_now(&sum, now);
    world_lock_leave(WORLD_LOCK_FX);
    /* The server has a shake of its own (scene_camera), and it adds up with the ones of the effects. */
    if (shake_time.used) {
        camera_shake_add(&sum, now, shake.strength * left(&shake_time), SERVER_SHAKE_FREQUENCY);
        shakes = 1;
    }
    if (!hold_time.used && !shakes)
        return;
    saved_pos = cl_data_audio_camera.pos;
    memcpy(saved_rot, cl_data_audio_camera.rot, sizeof saved_rot);
    camera_changed = 1;
    if (hold_time.used && look_at(rot, hold.pos, hold.target)) {
        cl_data_audio_camera.pos = (vec3){hold.pos[0], hold.pos[1], hold.pos[2]};
        memcpy(cl_data_audio_camera.rot, rot, sizeof rot);
    }
    if (shakes)
        camera_shake_apply(&sum, &cl_data_audio_camera.pos, cl_data_audio_camera.rot);
}

void scene_camera_end(void)
{
    if (!camera_changed)
        return;
    cl_data_audio_camera.pos = saved_pos;
    memcpy(cl_data_audio_camera.rot, saved_rot, sizeof saved_rot);
    camera_changed = 0;
}

/* ---- the world ---- */

/* A part with no value goes away. A part with a time of 0 stays until the server changes or clears it. */
static void world_time(Timed *time, const WireWorld *world)
{
    if (!world->has_value) {
        memset(time, 0, sizeof *time);
        return;
    }
    start(time, world->tenths);
    time->forever = world->tenths == 0;
}

void scene_world(const WireWorld *world)
{
    int i;

    switch (world->part) {
    case WIRE_WORLD_TINT:
        stats.tints++;
        memcpy(tint_rgba, world->color, 4);
        world_time(&tint_time, world);
        break;
    case WIRE_WORLD_FOG:
        stats.skies++;
        fog_distance = (float)world->number;
        world_time(&fog_time, world);
        break;
    case WIRE_WORLD_AMBIENT:
        stats.skies++;
        for (i = 0; i < 3; i++)
            ambient_rgb[i] = world->color[i];
        world_time(&color_time, world);
        break;
    default:
        stats.skies++;
        hour_value = (float)world->number / 100.0f;
        world_time(&hour_time, world);
        break;
    }
}

int scene_sky_tilt(float *tilt)
{
    drop_if_over(&hour_time);
    if (!hour_time.used || !asset_core_session_active())
        return 0;
    /* The sun is straight up at noon and under the ground at midnight. It goes down on the other side of the sky. */
    *tilt = (hour_value - HOURS_NOON) * HOUR_RADIANS;
    return 1;
}

int scene_sky_ambient(float color[3])
{
    int i;

    drop_if_over(&color_time);
    if (!color_time.used || !asset_core_session_active())
        return 0;
    for (i = 0; i < 3; i++)
        color[i] = (float)ambient_rgb[i] * COLOR_SCALE;
    return 1;
}

int scene_sky_far(float *distance)
{
    drop_if_over(&fog_time);
    if (!fog_time.used || !asset_core_session_active())
        return 0;
    *distance = fog_distance;
    return 1;
}

/* ---- the marker ---- */

void scene_marker(const WireMarker *marker)
{
    MarkerEntry *entry = &markers[marker->slot];

    stats.markers++;
    if (marker->kind == WIRE_MARKER_CLEAR) {
        memset(entry, 0, sizeof *entry);
        return;
    }
    entry->marker = *marker;
    font_letters(marker->text, entry->marker.text, sizeof entry->marker.text);
    start(&entry->time, marker->tenths);
}

/* ---- the shop, the team and the status ---- */

void scene_shop(const WireShop *shop)
{
    stats.shops++;
    shop_menu_set(shop);
}

void scene_team(const WireTeam *team)
{
    stats.teams++;
    teams_told(team);
}

void scene_mission(const WireMission *mission)
{
    stats.missions++;
    missions_told(mission);
}

void scene_status(const WireStatus *status)
{
    stats.statuses++;
    status_view_set(status);
}

/* The place of a point of the world on the 2D layer. Return 1 when the point is in front of the camera. "x" and "y" can
 * be outside the screen. */
static int project(const float world[3], float *x, float *y)
{
    const vec3 *right = &cl_data_audio_camera.rot[0], *up = &cl_data_audio_camera.rot[1], *back = &cl_data_audio_camera.rot[2];
    vec3 d = {world[0] - cl_data_audio_camera.pos.x, world[1] - cl_data_audio_camera.pos.y,
              world[2] - cl_data_audio_camera.pos.z};
    float scale = cl_data_audio_camera.projection, depth = -dotproduct(&d, back);

    if (!(scale > 0.0f))
        return 0;
    /* A point behind the camera still gets a place: the arrow uses it to find the side. */
    if (depth < NEAR_Z) {
        float flip = depth < 0.0f ? -1.0f : 1.0f;

        *x = SCREEN_WIDTH * 0.5f - flip * dotproduct(&d, right) * SCREEN_WIDTH;
        *y = SCREEN_HEIGHT * 0.5f + flip * dotproduct(&d, up) * SCREEN_WIDTH;
        return 0;
    }
    *x = SCREEN_WIDTH * 0.5f + SCREEN_WIDTH * 0.5f * (dotproduct(&d, right) / depth) / scale;
    *y = SCREEN_HEIGHT * 0.5f - SCREEN_WIDTH * 0.5f * (dotproduct(&d, up) / depth) / scale;
    return 1;
}

static float clampf(float value, float low, float high)
{
    return value < low ? low : value > high ? high : value;
}

static void draw_marker(const MarkerEntry *entry)
{
    const WireMarker *marker = &entry->marker;
    float x, y, red = marker->color[0] * COLOR_SCALE, green = marker->color[1] * COLOR_SCALE,
                blue = marker->color[2] * COLOR_SCALE;
    int in_front = project(marker->place, &x, &y);

    if (marker->kind == WIRE_MARKER_PLACE) {
        if (!in_front || x < 0.0f || x > SCREEN_WIDTH || y < 0.0f || y > SCREEN_HEIGHT)
            return;
        drawbitmap(NO_TEXTURE, x, y, MARKER_SQUARE, MARKER_SQUARE, DRAW_CENTER_BOTH, red, green, blue, 0.9f);
        if (marker->text[0] != 0)
            drawtext("/s", x, y - MARKER_SQUARE - MARKER_TEXT_SIZE * 0.5f, MARKER_TEXT_SIZE, DRAW_CENTER_X, red, green, blue,
                     1.0f, marker->text);
        return;
    }
    /* An arrow on the edge of the screen points to the place. A place on the screen gets an arrow above it. */
    {
        const char *glyph = "v";
        float edge_x = clampf(x, MARKER_EDGE, SCREEN_WIDTH - MARKER_EDGE), edge_y = clampf(y, MARKER_EDGE, SCREEN_HEIGHT - MARKER_EDGE);

        if (!in_front || edge_x != x || edge_y != y) {
            float dx = x - SCREEN_WIDTH * 0.5f, dy = y - SCREEN_HEIGHT * 0.5f;

            if (fabsf(dx) * SCREEN_HEIGHT > fabsf(dy) * SCREEN_WIDTH)
                glyph = dx < 0.0f ? "<" : ">";
            else
                glyph = dy < 0.0f ? "^" : "v";
            x = edge_x;
            y = edge_y;
        } else {
            y -= MARKER_SQUARE * 2.0f;
        }
        drawtext("/s", x, y, MARKER_TEXT_SIZE * 2.0f, DRAW_CENTER_BOTH, red, green, blue, 1.0f, glyph);
        if (marker->text[0] != 0)
            drawtext("/s", x, y + MARKER_TEXT_SIZE * 1.5f, MARKER_TEXT_SIZE, DRAW_CENTER_X, red, green, blue, 1.0f, marker->text);
    }
}

void scene_draw(void)
{
    int i;

    expire();
    status_view_draw_colors();
    status_view_draw();
    scene_text_draw();
    if (tint_time.used)
        drawbitmap(NO_TEXTURE, 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 0, tint_rgba[0] * COLOR_SCALE, tint_rgba[1] * COLOR_SCALE,
                   tint_rgba[2] * COLOR_SCALE, tint_rgba[3] * COLOR_SCALE);
    if (fade_time.used)
        drawbitmap(NO_TEXTURE, 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 0, fade.color[0] * COLOR_SCALE,
                   fade.color[1] * COLOR_SCALE, fade.color[2] * COLOR_SCALE, fade.strength * left(&fade_time));
    for (i = 0; i < WIRE_MARKER_SLOTS; i++)
        if (markers[i].time.used)
            draw_marker(&markers[i]);
}

/* ---- the tag ---- */

void scene_tag(const WireTag *tag, const SceneStamp *stamp)
{
    TagEntry *entry = &tags[tag->slot];
    const TagShown *last = &tag_shown[tag->slot];

    stats.tags++;
    if (tag->kind == WIRE_TAG_CLEAR) {
        memset(entry, 0, sizeof *entry);
        return;
    }
    entry->tag = *tag;
    font_letters(tag->text, entry->tag.text, sizeof entry->tag.text);
    entry->sequence = stamp->sequence;
    entry->point = point_of(stamp);
    if (last->known && (int32_t)(last->sequence - stamp->sequence) > 0)
        entry->tag.hidden = last->hidden;
    start(&entry->time, tag->tenths);
}

void scene_tag_show(const WireTagShow *show, const SceneStamp *stamp)
{
    int i;

    stats.tag_shows++;
    for (i = show->first; i < show->first + show->count && i < WIRE_TAG_SLOTS; i++) {
        TagShown *last = &tag_shown[i];

        if (last->known && (int32_t)(last->sequence - stamp->sequence) > 0)
            continue;
        last->known = 1;
        last->sequence = stamp->sequence;
        last->hidden = show->hidden;
        if (tags[i].time.used && (int32_t)(stamp->sequence - tags[i].sequence) >= 0)
            tags[i].tag.hidden = show->hidden;
    }
}

/* The part of a tag to draw, from 0 to 1. A tag hides and shows by itself with the distance, the angle of the camera and
 * the time, so a server needs no packet for it. */
static float tag_alpha(const TagEntry *entry, const vec3 *point)
{
    const WireTag *tag = &entry->tag;
    vec3 d = {point->x - cl_data_audio_camera.pos.x, point->y - cl_data_audio_camera.pos.y,
              point->z - cl_data_audio_camera.pos.z};
    float distance = sqrtf(dotproduct(&d, &d)), far_limit = tag->far_units != 0 ? tag->far_units * TAG_FAR_STEP : WIRE_TAG_FAR_DEFAULT;
    float alpha = 1.0f, fade_ms = (float)tag->fade * (float)TENTH_MS;
    uint32_t now = now_ms();

    if (tag->hidden || distance >= far_limit || distance < tag->near_units * TAG_NEAR_STEP)
        return 0.0f;
    if (tag->cone != 0 && distance > 0.0f &&
        -dotproduct(&d, &cl_data_audio_camera.rot[2]) / distance < cosf((float)tag->cone * DEGREES_RADIANS))
        return 0.0f;
    if (far_limit - distance < TAG_EDGE_FADE)
        alpha = (far_limit - distance) / TAG_EDGE_FADE;
    if (fade_ms > 0.0f) {
        float since = (float)(now - entry->time.start_ms), until = (float)(entry->time.until_ms - now);

        alpha = fminf(alpha, fminf(since / fade_ms, until / fade_ms));
    }
    return clampf(alpha, 0.0f, 1.0f);
}

/* The place of the text of a tag in the world. Return 0 when the entity is gone: the tag goes with it. */
static int tag_point(const WireTag *tag, vec3 *point)
{
    switch (tag->kind) {
    case WIRE_TAG_HUMAN:
        if (tag->index >= SR_HUMAN_CAPACITY || !sr_data_human[tag->index].active)
            return 0;
        *point = sr_data_human[tag->index].pos;
        point->y += TAG_HEIGHT_HUMAN;
        return 1;
    case WIRE_TAG_ITEM:
        if (tag->index >= SR_ITEM_CAPACITY || !sr_data_item[tag->index].active)
            return 0;
        *point = sr_data_item[tag->index].pos;
        point->y += TAG_HEIGHT_ITEM;
        return 1;
    case WIRE_TAG_OBJECT:
        if (tag->index >= SR_OBJECT_CAPACITY || !sr_data_object[tag->index].active)
            return 0;
        *point = sr_data_object[tag->index].pos;
        point->y += TAG_HEIGHT_OBJECT;
        return 1;
    default:
        *point = (vec3){tag->place[0], tag->place[1], tag->place[2]};
        return 1;
    }
}

/* The kind of the entity of a tag, or 0 for a tag at a place. */
static int tag_entity(const WireTag *tag)
{
    switch (tag->kind) {
    case WIRE_TAG_HUMAN: return WIRE_LOOK_HUMAN;
    case WIRE_TAG_ITEM: return WIRE_LOOK_ITEM;
    case WIRE_TAG_OBJECT: return WIRE_LOOK_OBJECT;
    default: return 0;
    }
}

static void draw_particles(void)
{
    uint32_t now = now_ms();
    int i;

    for (i = 0; i < PARTICLE_TABLE; i++) {
        SceneParticle *particle = &particles[i];
        float age, ticks, size;

        if (!particle->used)
            continue;
        if (now - particle->start_ms >= particle->life_ms || !registry_number_loaded(ASSET_KIND_TEXTURE, particle->texture)) {
            particle->used = 0;
            continue;
        }
        ticks = (float)(now - particle->last_ms) / TICK_MS;
        particle->last_ms = now;
        particle->vel.y += (particle->effect == BASE_SMOKE ? SMOKE_RISE : -PARTICLE_GRAVITY) * ticks;
        particle->pos.x += particle->vel.x * ticks;
        particle->pos.y += particle->vel.y * ticks;
        particle->pos.z += particle->vel.z * ticks;
        age = (float)(now - particle->start_ms) / (float)particle->life_ms;
        size = particle->size * (particle->effect == BASE_SMOKE || particle->effect == BASE_DUST ? 1.0f + age * PARTICLE_GROWTH : 1.0f);
        glPushMatrix();
        setupobjectrender(&particle->pos, cl_data_audio_camera.rot);
        drawbitmap(particle->texture, 0.0f, 0.0f, size, size, BILLBOARD_FLAGS, 1.0f, 1.0f, 1.0f, 1.0f - age);
        glPopMatrix();
    }
}

void scene_draw_world(void)
{
    int i;

    expire();
    for (i = 0; i < WIRE_TAG_SLOTS; i++) {
        TagEntry *entry = &tags[i];
        Life life;
        vec3 point;
        float alpha;

        if (!entry->time.used)
            continue;
        life = life_of(tag_entity(&entry->tag), entry->tag.index, &entry->point);
        if (life == LIFE_LATER)
            continue;
        if (life == LIFE_OVER || !tag_point(&entry->tag, &point)) {
            entry->time.used = 0;
            continue;
        }
        alpha = tag_alpha(entry, &point);
        if (!(alpha > 0.0f))
            continue;
        glPushMatrix();
        setupobjectrender(&point, cl_data_audio_camera.rot);
        scene_text_world(entry->tag.text, TAG_TEXT_SIZE, &entry->tag.style, entry->tag.color, alpha);
        glPopMatrix();
    }
    draw_particles();
}

const SceneStats *scene_stats(void)
{
    expire();
    return &stats;
}
