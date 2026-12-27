/* The effects of the mods: the pictures, the pieces that fly, and the sounds.
 *
 * A tick starts and moves them, and the draw reads them, so both take the lock of the sprites. The tables have a fixed size: a new picture or
 * piece takes the place of the oldest one. An effect can start other effects, so a chain has a limit, and a tick has a limit too: a mod can
 * then not stop the game.
 */
#include "mod_files.h"
#include "render/effect_play.h"

#include <math.h>
#include <string.h>

#include "asset_core.h"
#include "asset_registry.h"
#include "attachments.h"
#include "audio/sound_create.h"
#include "client.h"
#include "collide.h"
#include "effect_mods.h"
#include "random.h"
#include "render/sprite_models.h"
#include "render/sprite_pool.h"
#include "render/sprites.h"
#include "setup/events.h"
#include "setup/registry_reload.h"
#include "setup/world_lock.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "textures/item_models.h"
#include "textures/opengl.h"
#include "vectors.h"
#define WORLD_VIEW_KEEP_NAMES
#include "render/world_view.h"

#define g_hit (*(LevelHit *)&sr_data_intersect)
#define GL_CULL_FACE 0x0b44

enum {
    PICTURES_MAX = 512,
    PIECES_MAX = 512,
    CHAIN_MAX = 4,
    PLAYS_PER_TICK = 64,
    PICTURE_LIFE = 4,
    MUZZLE_TICKS = 4,
    MODEL_CASING = 0,
    MODEL_DEBRIS = 1,
    PARTICLES = 6 /* how many particles smoke, sparks, blood and dust have when nobody says a number */
};

/* The numbers of the pieces of the base game (sprite_models.c). */
#define GRAVITY 0.0027222223579883575
#define DRAG 0.9975000023841858f
#define HIT_LIFT 0.001953125f
#define SLIDE_KEEP 0.7
#define BOUNCE 1.375f
#define BOUNCE_KEEP 0.9375f
#define FLAT_GROUND 0.7f
#define REST_SPEED 0.0083333
#define LAND_SPEED 0.0166667f
#define LAND_VOLUME 3.75f
#define CASING_SPEED 0.01666666753590107f
#define CASING_AXIS_SPEED 0.02500000037252903f
/* The particles of a hit of a bullet (events.c). */
#define PARTICLE_SPEED 0.03333333507180214f
#define PARTICLE_MIN_SPEED 0.008333333767950535f
#define PARTICLE_SIZE 0.015625f
#define STAIN_SCALE 4.0f
#define FLASH_SCALE 4.0f
#define DEBRIS_SLOWER 0.5f

/* The files and the other effects of an effect, by number. */
typedef struct Loaded {
    int model, texture, sound;
    int sub[EFFECT_SUB_MAX];
    int sub_count;
    int land, end;
} Loaded;

typedef struct Picture {
    int used;
    int effect;
    int entity, index; /* what it follows, or 0. "pos" and "vel" are then in the axes of that thing */
    float scale;
    int age, life;
    unsigned order;
    vec3 pos, vel;
    vec3 last_pos, last_rot[3]; /* where the thing was at the last tick */
    int depth;
} Picture;

typedef struct Piece {
    int used;
    int effect;
    int age;
    int rest; /* 1: it lies still */
    unsigned order;
    vec3 pos, vel, spin;
    vec3 rot[3];
    int depth;
} Piece;

static Loaded loaded[EFFECT_CATALOG_MAX];
static Picture pictures[PICTURES_MAX];
static Piece pieces[PIECES_MAX];
static unsigned next_order;
static int plays_left;
static unsigned particles_made;

static const EffectRecord *record_of(int effect)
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
    memset(pictures, 0, sizeof pictures);
    memset(pieces, 0, sizeof pieces);
    world_lock_leave(WORLD_LOCK_FX);
}

void effects_reload(void)
{
    const EffectCatalog *catalog;
    int i;

    effects_clear();
    effect_mods_reload();
    catalog = effect_mods_catalog();
    for (i = 0; i < catalog->count; i++) {
        const EffectCatalogEntry *entry = &catalog->entries[i];
        const EffectRecord *e = &entry->record;
        const char *at = e->sub_effects;
        char ref[MOD_REF_SIZE];
        Loaded *l = &loaded[i];

        l->sound = file_number(ASSET_KIND_SOUND, entry->mod, e->sound);
        l->texture = file_number(ASSET_KIND_TEXTURE, entry->mod, e->texture);
        l->model = game_model(e->model);
        if (l->model < 0)
            l->model = file_number(ASSET_KIND_MODEL, entry->mod, e->model);
        for (l->sub_count = 0; l->sub_count < EFFECT_SUB_MAX && mod_list_next(&at, ref, sizeof ref); l->sub_count++)
            l->sub[l->sub_count] = effect_mods_find(entry->mod, ref);
        l->land = effect_mods_find(entry->mod, e->land_effect);
        l->end = effect_mods_find(entry->mod, e->end_effect);
    }
}

/* A place or a direction in the axes of a thing, in the axes of the world. */
static vec3 turned(const vec3 rot[3], const vec3 *v)
{
    vec3 out = {0.0f, 0.0f, 0.0f};

    scaleaddvectors(&out, &out, &rot[0], v->x);
    scaleaddvectors(&out, &out, &rot[1], v->y);
    scaleaddvectors(&out, &out, &rot[2], v->z);
    return out;
}

static int axes_of(const Human *humans, const Item *items, const Object *objects, int entity, int index, vec3 *pos, vec3 rot[3])
{
    if (index < 0)
        return 0;
    if (entity == WIRE_LOOK_HUMAN && index < SR_HUMAN_CAPACITY && humans[index].active) {
        *pos = humans[index].pos;
        memcpy(rot, humans[index].bones[0].rot, sizeof humans[index].bones[0].rot);
        return 1;
    }
    if (entity == WIRE_LOOK_ITEM && index < SR_ITEM_CAPACITY && items[index].active) {
        *pos = items[index].pos;
        memcpy(rot, items[index].rot, sizeof items[index].rot);
        return 1;
    }
    if (entity == WIRE_LOOK_OBJECT && index < SR_OBJECT_CAPACITY && objects[index].active) {
        *pos = objects[index].pos;
        memcpy(rot, objects[index].rot, sizeof objects[index].rot);
        return 1;
    }
    return 0;
}

int effect_entity_axes(int entity, int index, vec3 *pos, vec3 rot[3])
{
    return axes_of(sr_humans, sr_items, sr_objects, entity, index, pos, rot);
}

unsigned effects_particles(void)
{
    return particles_made;
}

/* The point where an effect starts, in the axes of the thing. */
static vec3 start_point(const EffectSource *source, const char *at)
{
    const char *name = at != NULL && at[0] != 0 ? at : source->point;
    const float *place = NULL;
    float room[3];
    vec3 out = {0.0f, 0.0f, 0.0f};

    /* The pieces of a gun move its points. */
    if (name != NULL && source->entity == WIRE_LOOK_ITEM && (unsigned)source->index < SR_ITEM_CAPACITY)
        place = item_look_point(source->index, name, room);
    if (name != NULL && place == NULL)
        place = entity_look_point(source->look, name);
    if (place != NULL)
        out = (vec3){place[0], place[1], place[2]};
    return out;
}

/* The speed of a new picture or piece, in the axes of the thing. */
static vec3 start_speed(const EffectRecord *e)
{
    vec3 speed = {0.0f, 0.0f, 0.0f};

    if (e->spread > 0.0f)
        getrandomvector3d((float *)&speed, e->spread, 0.0f);
    speed.x += e->velocity[0];
    speed.y += e->velocity[1];
    speed.z += e->velocity[2];
    return speed;
}

/* The picture stays at its place in the world from now on. */
static void let_go(Picture *p)
{
    p->entity = 0;
    p->vel = turned(p->last_rot, &p->vel);
    p->pos = turned(p->last_rot, &p->pos);
    addvectors(&p->pos, &p->pos, &p->last_pos);
}

static void start_picture(int effect, const EffectRecord *e, const EffectSource *source, const vec3 *point)
{
    Picture *p = &pictures[0];
    int i;

    for (i = 0; i < PICTURES_MAX && p->used; i++)
        if (!pictures[i].used || pictures[i].order < p->order)
            p = &pictures[i];
    p->used = 1;
    p->effect = effect;
    p->entity = e->follow ? source->entity : 0;
    p->index = source->index;
    p->scale = source->scale > 0.0f ? source->scale : 1.0f;
    p->age = 0;
    p->life = e->lifetime > 0 ? e->lifetime : PICTURE_LIFE;
    p->order = next_order++;
    p->depth = source->depth;
    p->pos = *point;
    p->vel = start_speed(e);
    p->last_pos = source->pos;
    memcpy(p->last_rot, source->rot, sizeof p->last_rot);
    if (p->entity == 0)
        let_go(p);
}

static void start_piece(int effect, const EffectRecord *e, const EffectSource *source, const vec3 *point)
{
    Piece *p = &pieces[0];
    vec3 speed = start_speed(e);
    int i;

    for (i = 0; i < PIECES_MAX && p->used; i++)
        if (!pieces[i].used || pieces[i].order < p->order)
            p = &pieces[i];
    p->used = 1;
    p->effect = effect;
    p->age = 0;
    p->rest = 0;
    p->order = next_order++;
    p->depth = source->depth;
    p->pos = turned(source->rot, point);
    addvectors(&p->pos, &p->pos, &source->pos);
    p->vel = turned(source->rot, &speed);
    memcpy(p->rot, source->rot, sizeof p->rot);
    scalevector(&p->spin, &p->rot[1], (float)((getrandomfloat() * 4.0 + 12.0) / 60.0));
    scaleaddvectors(&p->spin, &p->spin, &p->rot[0], (float)(-(getrandomfloat() * 4.0 + 12.0) / 60.0));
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
    static const char *const eject = "eject";
    vec3 place = start_point(source, which == BASE_CASING ? eject : NULL), speed;
    int sound = -1;

    place = turned(source->rot, &place);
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
    case BASE_SHOT_RIFLE: sound = sr_data_soundlist.shot_rifle; break;
    case BASE_SHOT_SMG: sound = sr_data_soundlist.shot_smg; break;
    case BASE_SHOT_MAGNUM: sound = sr_data_soundlist.shot_magnum; break;
    case BASE_MAGAZINE: sound = sr_data_soundlist.magazine; break;
    case BASE_CASING_LAND: sound = sr_data_soundlist.shell_hit; break;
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
    default: break;
    }
    if (sound >= 0 && source->strength > 0.0f)
        createsound(sound, &place, NULL, source->strength, 1.0f);
}

static void play_locked(int effect, const EffectSource *source)
{
    const EffectRecord *e;
    const Loaded *l;
    EffectSource next = *source;
    vec3 point;
    int i;

    if (effect < 0 || source->depth >= CHAIN_MAX || plays_left <= 0)
        return;
    plays_left--;
    if (effect >= EFFECT_BASE_FIRST) {
        play_base(effect - EFFECT_BASE_FIRST, source);
        return;
    }
    if (effect >= effect_mods_catalog()->count)
        return;
    e = record_of(effect);
    l = &loaded[effect];
    point = start_point(source, e->attach_point);
    if (l->sound >= 0 && source->strength > 0.0f) {
        vec3 place = turned(source->rot, &point);

        addvectors(&place, &place, &source->pos);
        createsound(l->sound, &place, NULL, e->sound_volume * source->strength, (float)(e->sound_pitch + getrandomfloat() * e->sound_pitch_spread));
    }
    for (i = 0; i < (source->count > 0 ? source->count : e->count); i++) {
        if (l->model >= 0)
            start_piece(effect, e, source, &point);
        else if (e->model[0] == 0 && l->texture >= 0)
            start_picture(effect, e, source, &point);
    }
    next.depth++;
    for (i = 0; i < l->sub_count; i++)
        play_locked(l->sub[i], &next);
}

void effect_play(int effect, const EffectSource *source)
{
    world_lock_enter(WORLD_LOCK_FX);
    play_locked(effect, source);
    world_lock_leave(WORLD_LOCK_FX);
}

/* Play the next effect of a chain at a place. "up" is the direction that leaves the ground. */
static void play_next(int effect, const vec3 *pos, const vec3 rot[3], int depth, float strength)
{
    EffectSource source = {0};

    source.pos = *pos;
    memcpy(source.rot, rot, sizeof source.rot);
    source.strength = strength;
    source.depth = depth + 1;
    play_locked(effect, &source);
}

/* The place of a picture in the world. Return 0 when the thing that it follows is gone. The draw gives its own copy of the world. */
static int picture_place(const Picture *p, const Human *humans, const Item *items, const Object *objects, vec3 *out)
{
    vec3 pos, rot[3];

    *out = p->pos;
    if (p->entity == 0)
        return 1;
    if (!axes_of(humans, items, objects, p->entity, p->index, &pos, rot))
        return 0;
    *out = turned(rot, &p->pos);
    addvectors(out, out, &pos);
    return 1;
}

static void tick_pictures(void)
{
    int i;

    for (i = 0; i < PICTURES_MAX; i++) {
        Picture *p = &pictures[i];

        if (!p->used)
            continue;
        /* The thing can go before the picture: a grenade is gone when its blast shows. */
        if (p->entity != 0 && !effect_entity_axes(p->entity, p->index, &p->last_pos, p->last_rot))
            let_go(p);
        p->vel.y = (float)(p->vel.y - record_of(p->effect)->gravity * GRAVITY);
        addvectors(&p->pos, &p->pos, &p->vel);
        if (++p->age >= p->life) {
            const Picture last = *p;
            vec3 place;

            p->used = 0;
            if (loaded[last.effect].end >= 0 && picture_place(&last, sr_humans, sr_items, sr_objects, &place)) {
                static const vec3 level[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};

                play_next(loaded[last.effect].end, &place, level, last.depth, 1.0f);
            }
        }
    }
}

/* A piece hits the level: it slides and bounces, it lies flat, and it stops when it is slow on flat ground. */
static void land(Piece *p)
{
    const vec3 normal = g_hit.normal;
    const float into = dotproduct(&p->vel, &normal);
    const int effect = loaded[p->effect].land;
    vec3 side;
    float side_length;

    scaleaddvectors(&p->pos, &g_hit.pos, &normal, HIT_LIFT);
    scaleaddvectors(&side, &p->vel, &normal, -into);
    side_length = vectorlength(&side);
    if (fabs(into) * SLIDE_KEEP < side_length)
        scalevector(&side, &side, (float)(fabs(into) * SLIDE_KEEP / side_length));
    scaleaddvectors(&p->vel, &p->vel, &normal, -into * BOUNCE);
    scaleaddvectors(&p->vel, &p->vel, &side, -1.0f);
    scalevector(&p->vel, &p->vel, BOUNCE_KEEP);
    crossproduct(&p->rot[2], &sr_data_yaxis, &p->rot[0]);
    if (vectorlength(&p->rot[2]) < 0.01f)
        p->rot[2] = (vec3){0.0f, 0.0f, 1.0f};
    normalizevector(&p->rot[2], &p->rot[2]);
    crossproduct(&p->rot[0], &p->rot[2], &sr_data_yaxis);
    normalizevector(&p->rot[0], &p->rot[0]);
    p->rot[1] = sr_data_yaxis;
    if (normal.y > FLAT_GROUND && vectorlength(&p->vel) < REST_SPEED)
        p->rest = 1;
    if (-into > LAND_SPEED) {
        const float volume = -into * LAND_VOLUME;

        if (effect >= 0)
            play_next(effect, &p->pos, p->rot, p->depth, volume < 1.0f ? volume : 1.0f);
    }
}

static void tick_pieces(void)
{
    int i;

    for (i = 0; i < PIECES_MAX; i++) {
        Piece *p = &pieces[i];
        const EffectRecord *e;

        if (!p->used)
            continue;
        e = record_of(p->effect);
        if (e->lifetime > 0 && ++p->age >= e->lifetime) {
            const Piece last = *p;

            p->used = 0;
            play_next(loaded[last.effect].end, &last.pos, last.rot, last.depth, 1.0f);
            continue;
        }
        if (!p->rest) {
            vec3 before = p->pos, axis;
            const float rate = vectorlength(&p->spin);

            if (rate > 0.00001f) {
                scalevector(&axis, &p->spin, 1.0f / rate);
                rotateorientation(p->rot, &axis, rate);
            }
            p->vel.y = (float)(p->vel.y - e->gravity * GRAVITY);
            scalevector(&p->vel, &p->vel, DRAG);
            addvectors(&p->pos, &p->pos, &p->vel);
            if (lineintersectlevel((float *)&before, (float *)&p->pos, 0))
                land(p);
        }
    }
}

void effects_tick(void)
{
    world_lock_enter(WORLD_LOCK_FX);
    plays_left = PLAYS_PER_TICK;
    tick_pictures();
    tick_pieces();
    world_lock_leave(WORLD_LOCK_FX);
}

void effects_add_pieces(void (*add)(int model, int texture, const vec3 *pos, const vec3 rot[3]))
{
    int i;

    world_lock_enter(WORLD_LOCK_FX);
    for (i = 0; i < PIECES_MAX; i++)
        if (pieces[i].used) {
            const Loaded *l = &loaded[pieces[i].effect];

            add(l->model, l->texture >= 0 ? l->texture : sr_data_texturelist.plain_orange, &pieces[i].pos, pieces[i].rot);
        }
    world_lock_leave(WORLD_LOCK_FX);
}

void effects_draw_pictures(void)
{
    static const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    const vec3 *view = cl_data_audio_camera.rot;
    int i, k;

    glDepthMask(0);
    glDisable(GL_CULL_FACE);
    world_lock_enter(WORLD_LOCK_FX);
    for (i = 0; i < PICTURES_MAX; i++) {
        const Picture *p = &pictures[i];
        const EffectRecord *e;
        vec3 middle;
        float part, half;

        if (!p->used || !picture_place(p, sr_view_human, sr_view_item, sr_view_object, &middle))
            continue;
        e = record_of(p->effect);
        part = (float)p->age / (float)p->life;
        half = (e->size + (e->end_size - e->size) * part) * 0.5f * p->scale;
        glBlendFunc(GL_SRC_ALPHA, e->glow ? 1 : GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(e->color[0], e->color[1], e->color[2], e->fade ? 1.0f - part : 1.0f);
        glBindTexture(GL_TEXTURE_2D, cl_data_texture[loaded[p->effect].texture].gl_name);
        glBegin(GL_QUADS);
        for (k = 0; k < 4; k++) {
            vec3 corner;

            scaleaddvectors(&corner, &middle, &view[0], corners[k][0] * half);
            scaleaddvectors(&corner, &corner, &view[1], corners[k][1] * half);
            glTexCoord2f((corners[k][0] + 1.0f) * 0.5f, (1.0f - corners[k][1]) * 0.5f);
            glVertex3fv(&corner.x);
        }
        glEnd();
    }
    world_lock_leave(WORLD_LOCK_FX);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_CULL_FACE);
    glDepthMask(1);
}
