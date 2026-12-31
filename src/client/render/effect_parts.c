/* The movement of the parts of the effects. See effect_parts.h.
 *
 * The parts are in one table with no gap. A new part takes the place of the oldest one when the table is full. */
#include "render/effect_parts.h"

#include <math.h>
#include <string.h>

#include "client.h"
#include "collide.h"
#include "sr_runtime.h"
#include "vectors.h"

#define g_hit (*(LevelHit *)&sr_data_intersect)

/* The numbers of the pieces of the game (sprite_models.c). */
#define GRAVITY 0.0027222223579883575
#define HIT_LIFT 0.001953125f
#define BOUNCE_KEEP 0.9375f
#define FLAT_GROUND 0.7f
#define REST_SPEED 0.0083333
#define LAND_SPEED 0.0166667f
#define LAND_VOLUME 3.75f

#define PICTURE_LIFE 4
#define TICKS_PER_SECOND 60.0f
#define RADIANS 0.017453292f
#define TURN 6.2831853f
#define TRAIL_RATE 20.0f /* of an effect with no key "rate" */
/* How far from its start a part looks for a surface to lie on, and how far above the surface it lies. */
#define SURFACE_ABOVE 0.5f
#define SURFACE_BELOW 3.0f
#define SURFACE_LIFT 0.015625f

EffectLoaded effect_loaded[EFFECT_CATALOG_MAX];
EffectPart effect_parts[EFFECT_PARTS_MAX];
int effect_part_count;

static unsigned next_order;

static const vec3 level_axes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};

vec3 effect_turned(const vec3 rot[3], const vec3 *v)
{
    vec3 out = {0.0f, 0.0f, 0.0f};

    scaleaddvectors(&out, &out, &rot[0], v->x);
    scaleaddvectors(&out, &out, &rot[1], v->y);
    scaleaddvectors(&out, &out, &rot[2], v->z);
    return out;
}

int effect_axes_of(const Human *humans, const Item *items, const Object *objects, int entity, int index, vec3 *pos, vec3 rot[3])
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

float effect_chance(void)
{
    static unsigned state = 2463534242u;

    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return (float)(state >> 8) / 16777216.0f;
}

static float by_chance(const ModRange *range)
{
    return mod_range_at(range, effect_chance());
}

static vec3 random_direction(void)
{
    vec3 out;

    do
        out = (vec3){effect_chance() * 2.0f - 1.0f, effect_chance() * 2.0f - 1.0f, effect_chance() * 2.0f - 1.0f};
    while (vectorlength(&out) < 0.01f || vectorlength(&out) > 1.0f);
    normalizevector(&out, &out);
    return out;
}

/* A place in the shape of the effect, and the direction from its middle to the place. */
static vec3 shape_place(const EffectRecord *e, vec3 *away)
{
    vec3 place = {0.0f, 0.0f, 0.0f};
    float far = 1.0f;

    *away = random_direction();
    if (e->shape == EFFECT_POINT)
        return place;
    if (e->shape == EFFECT_BOX) {
        place = (vec3){effect_chance() * 2.0f - 1.0f, effect_chance() * 2.0f - 1.0f, effect_chance() * 2.0f - 1.0f};
        if (vectorlength(&place) > 0.01f)
            normalizevector(away, &place);
    } else if (e->shape == EFFECT_DISC) {
        const float angle = effect_chance() * TURN;

        far = sqrtf(effect_chance());
        *away = (vec3){cosf(angle), 0.0f, sinf(angle)};
        scalevector(&place, away, far);
    } else {
        far = cbrtf(effect_chance());
        scalevector(&place, away, far);
    }
    place.x *= e->shape_size[0] * 0.5f;
    place.y *= e->shape_size[1] * 0.5f;
    place.z *= e->shape_size[2] * 0.5f;
    return place;
}

#define FLAT_CHANCE 0.6f /* how much the light of a picture with a flat shading differs from the one next to it */

/* The part stays at its place in the world from now on. */
static void let_go(EffectPart *p)
{
    vec3 rot[3];
    int i;

    p->entity = 0;
    p->vel = effect_turned(p->last_rot, &p->vel);
    p->pos = effect_turned(p->last_rot, &p->pos);
    addvectors(&p->pos, &p->pos, &p->last_pos);
    p->spin = effect_turned(p->last_rot, &p->spin);
    p->out = effect_turned(p->last_rot, &p->out);
    for (i = 0; i < 3; i++)
        rot[i] = effect_turned(p->last_rot, &p->rot[i]);
    memcpy(p->rot, rot, sizeof rot);
    p->ring_pos = effect_turned(p->last_rot, &p->ring_pos);
    addvectors(&p->ring_pos, &p->ring_pos, &p->last_pos);
    p->ring_out = effect_turned(p->last_rot, &p->ring_out);
    p->ring_up = effect_turned(p->last_rot, &p->ring_up);
}

/* Put a new part on its ring. "offset" is its place in the shape, and "away" gets the direction in that the ring grows. */
static void start_ring(EffectPart *p, const EffectRecord *e, const vec3 *point, const vec3 *offset, vec3 *away)
{
    const float far = sqrtf(offset->x * offset->x + offset->z * offset->z), angle = effect_chance() * TURN;

    p->ring_out = (vec3){cosf(angle), 0.0f, sinf(angle)};
    if (far > 0.001f)
        p->ring_out = (vec3){offset->x / far, 0.0f, offset->z / far};
    p->ring_up = level_axes[1];
    p->ring = p->ring_start = fmaxf((e->shape_size[0] + e->shape_size[2]) * 0.125f * p->scale, 0.01f);
    p->roll_out = far * p->scale - p->ring;
    p->roll_up = offset->y * p->scale;
    scaleaddvectors(&p->ring_pos, point, &p->ring_out, p->ring);
    *away = p->ring_out;
}

/* Lie flat on a surface. */
static void lie_on(EffectPart *p, const vec3 *normal)
{
    const vec3 *other = fabsf(normal->y) < 0.9f ? &level_axes[1] : &level_axes[2];

    /* crossproduct gives the opposite of the usual a x b. */
    p->rot[1] = *normal;
    crossproduct(&p->rot[0], &p->rot[1], other);
    normalizevector(&p->rot[0], &p->rot[0]);
    crossproduct(&p->rot[2], &p->rot[1], &p->rot[0]);
}

/* Find the surface under a new part. Return 0 when there is none near. */
static int find_surface(EffectPart *p, const vec3 *up)
{
    vec3 from, to;

    scaleaddvectors(&from, &p->pos, up, SURFACE_ABOVE);
    scaleaddvectors(&to, &p->pos, up, -SURFACE_BELOW * (p->scale > 1.0f ? p->scale : 1.0f));
    if (!lineintersectlevel((float *)&from, (float *)&to, 0))
        return 0;
    scaleaddvectors(&p->pos, &g_hit.pos, &g_hit.normal, SURFACE_LIFT);
    lie_on(p, &g_hit.normal);
    return 1;
}

static EffectPart *new_part(void)
{
    int i, oldest = 0;

    if (effect_part_count < EFFECT_PARTS_MAX)
        return &effect_parts[effect_part_count++];
    for (i = 1; i < EFFECT_PARTS_MAX; i++)
        if (effect_parts[i].order < effect_parts[oldest].order)
            oldest = i;
    return &effect_parts[oldest];
}

/* The turn at the start, and the turns of each second. */
static void start_turn(EffectPart *p, const EffectRecord *e)
{
    const float angle = by_chance(&e->angle) * RADIANS, spin = by_chance(&e->spin) * TURN / TICKS_PER_SECOND;

    if (e->facing == EFFECT_FACE_CAMERA || e->facing == EFFECT_FACE_VELOCITY) {
        p->turn = angle;
        p->turn_speed = spin;
        return;
    }
    if (angle != 0.0f) {
        const vec3 axis = p->rot[1];

        rotateorientation(p->rot, &axis, angle);
    }
    if (e->tumble) {
        scalevector(&p->spin, &p->rot[1], (effect_chance() * 8.0f + 8.0f) / TICKS_PER_SECOND);
        scaleaddvectors(&p->spin, &p->spin, &p->rot[0], -(effect_chance() * 8.0f + 8.0f) / TICKS_PER_SECOND);
    } else if (spin != 0.0f) {
        const vec3 axis = e->facing == EFFECT_FACE_NONE ? random_direction() : p->rot[1];

        scalevector(&p->spin, &axis, spin);
    }
}

void effect_part_start(int effect, const EffectSource *source, const vec3 *point)
{
    const EffectRecord *e = effect_record(effect);
    EffectPart p = {0};
    vec3 away, offset = shape_place(e, &away);
    int life = (int)(by_chance(&e->lifetime) / (source->time_scale > 0.0f ? source->time_scale : 1.0f) + 0.5f);

    p.effect = effect;
    p.entity = e->follow ? source->entity : 0;
    p.index = source->index;
    p.scale = source->scale > 0.0f ? source->scale : 1.0f;
    p.size_by = source->size_by > 0.0f ? source->size_by : 1.0f;
    p.alpha_by = source->alpha_by > 0.0f ? source->alpha_by : 1.0f;
    p.time_scale = source->time_scale > 0.0f ? source->time_scale : 1.0f;
    /* A very fast effect still shows for one tick. */
    if (life == 0 && e->lifetime.high > 0.0f)
        life = 1;
    p.life = life > 0 || e->model[0] != 0 || e->facing == EFFECT_FACE_SURFACE ? life : PICTURE_LIFE;
    p.depth = source->depth;
    p.chance = effect_chance();
    if (effect_loaded[effect].piece_count > 1)
        p.piece = (int)(effect_chance() * (float)effect_loaded[effect].piece_count);
    p.phase = (vec3){effect_chance() * TURN, effect_chance() * TURN, effect_chance() * TURN};
    scaleaddvectors(&p.pos, point, &offset, p.scale);
    if (e->vortex != 0.0f)
        start_ring(&p, e, point, &offset, &away);
    if (e->shading == EFFECT_SHADE_FLAT) {
        const vec3 way = random_direction();

        scalevector(&p.out, &way, FLAT_CHANCE);
        if (e->vortex == 0.0f)
            addvectors(&p.out, &p.out, &away);
    }
    if (e->spread > 0.0f) {
        const vec3 way = random_direction();

        scalevector(&p.vel, &way, e->spread * effect_chance());
    }
    p.vel.x += e->velocity[0];
    p.vel.y += e->velocity[1];
    p.vel.z += e->velocity[2];
    scaleaddvectors(&p.vel, &p.vel, &away, by_chance(&e->speed));
    scalevector(&p.vel, &p.vel, p.scale);
    memcpy(p.rot, level_axes, sizeof p.rot);
    p.last_pos = source->pos;
    memcpy(p.last_rot, source->rot, sizeof p.last_rot);
    if (p.entity == 0)
        let_go(&p);
    if (e->facing == EFFECT_FACE_UP)
        memcpy(p.rot, level_axes, sizeof p.rot);
    if (e->facing == EFFECT_FACE_SURFACE && p.entity == 0 && !find_surface(&p, &source->rot[1]))
        return;
    start_turn(&p, e);
    p.order = next_order++;
    *new_part() = p;
}

/* A part hits the level: it slides and bounces, it lies flat, and it stops when it is slow on flat ground. */
static void bounce(EffectPart *p, const EffectRecord *e, const vec3 *normal, float into)
{
    vec3 side;
    float side_length;

    scaleaddvectors(&side, &p->vel, normal, -into);
    side_length = vectorlength(&side);
    if (fabsf(into) * e->friction < side_length)
        scalevector(&side, &side, fabsf(into) * e->friction / side_length);
    scaleaddvectors(&p->vel, &p->vel, normal, -into * (1.0f + e->bounce));
    scaleaddvectors(&p->vel, &p->vel, &side, -1.0f);
    scalevector(&p->vel, &p->vel, BOUNCE_KEEP);
    crossproduct(&p->rot[2], &sr_data_yaxis, &p->rot[0]);
    if (vectorlength(&p->rot[2]) < 0.01f)
        p->rot[2] = (vec3){0.0f, 0.0f, 1.0f};
    normalizevector(&p->rot[2], &p->rot[2]);
    crossproduct(&p->rot[0], &p->rot[2], &sr_data_yaxis);
    normalizevector(&p->rot[0], &p->rot[0]);
    p->rot[1] = sr_data_yaxis;
    if (normal->y > FLAT_GROUND && vectorlength(&p->vel) < REST_SPEED)
        p->rest = 1;
}

/* Play the next effect of a chain at the place of a part. "trail" is 1 for one step of a trail. */
static void play_at(void (*play)(int, const EffectSource *), int effect, const EffectPart *p, const vec3 rot[3], float strength, int trail)
{
    EffectSource source = {0};

    if (effect < 0)
        return;
    source.pos = p->pos;
    memcpy(source.rot, rot, sizeof source.rot);
    if (p->entity != 0) {
        source.pos = effect_turned(p->last_rot, &p->pos);
        addvectors(&source.pos, &source.pos, &p->last_pos);
        memcpy(source.rot, level_axes, sizeof source.rot);
    }
    source.strength = strength;
    source.depth = p->depth + 1;
    source.scale = p->scale;
    source.time_scale = p->time_scale;
    source.trail = trail;
    play(effect, &source);
}

/* The air that moves around: slow waves that have another value at each place. */
static void push(const EffectPart *p, vec3 *pos, float speed)
{
    const float t = (float)p->age * p->time_scale / TICKS_PER_SECOND, wave = 1.0f / p->scale;

    speed *= p->time_scale;
    pos->x += speed * sinf(p->phase.x + t * 5.1f + pos->y * wave * 1.3f);
    pos->y += speed * sinf(p->phase.y + t * 4.3f + pos->z * wave * 1.1f) * 0.5f;
    pos->z += speed * sinf(p->phase.z + t * 5.7f + pos->x * wave * 1.2f);
}

/* Roll a part around its point of the ring, and turn a piece with the roll. A part near the point is in the core of the vortex: all of the core has one
 * turning speed, as in a real one. */
static void roll(EffectPart *p, const EffectRecord *e)
{
    const float out = p->roll_out, up = p->roll_up;
    float grown, angle;
    vec3 axis;

    p->ring = fmaxf(p->ring + dotproduct(&p->vel, &p->ring_out) * p->time_scale, 0.01f);
    grown = p->ring / p->ring_start;
    angle = e->vortex * p->scale * p->time_scale / fmaxf(sqrtf(out * out + up * up) * grown, p->ring * 0.5f);
    p->roll_out = out * cosf(angle) + up * sinf(angle);
    p->roll_up = up * cosf(angle) - out * sinf(angle);
    scaleaddvectors(&p->pos, &p->ring_pos, &p->ring_out, p->roll_out * grown);
    scaleaddvectors(&p->pos, &p->pos, &p->ring_up, p->roll_up * grown);
    if (e->facing != EFFECT_FACE_NONE)
        return;
    crossproduct(&axis, &p->ring_up, &p->ring_out);
    rotateorientation(p->rot, &axis, angle);
}

/* Move a part. Return 0 when a hit on the world ends its life. */
static int move(EffectPart *p, const EffectRecord *e, void (*play)(int, const EffectSource *))
{
    const vec3 before = p->pos;
    const float rate = vectorlength(&p->spin), step = p->time_scale;
    vec3 *const pos = e->vortex != 0.0f ? &p->ring_pos : &p->pos;
    vec3 axis, normal;
    float into;

    p->turn += p->turn_speed * step;
    if (rate > 0.00001f) {
        scalevector(&axis, &p->spin, 1.0f / rate);
        rotateorientation(p->rot, &axis, rate * step);
    }
    p->vel.y = (float)(p->vel.y - e->gravity * GRAVITY * p->scale * step);
    if (e->drag > 0.0f)
        scalevector(&p->vel, &p->vel, powf(1.0f - e->drag, step / TICKS_PER_SECOND));
    scaleaddvectors(pos, pos, &p->vel, step);
    if (e->turbulence > 0.0f)
        push(p, pos, e->turbulence * p->scale);
    if (e->vortex != 0.0f)
        roll(p, e);
    if (e->collision == EFFECT_HIT_NONE || !lineintersectlevel((float *)&before, (float *)&p->pos, 0))
        return 1;
    normal = g_hit.normal;
    into = dotproduct(&p->vel, &normal);
    scaleaddvectors(&p->pos, &g_hit.pos, &normal, HIT_LIFT);
    if (e->collision == EFFECT_HIT_BOUNCE) {
        bounce(p, e, &normal, into);
    } else {
        p->rest = 1;
        if (e->facing == EFFECT_FACE_SURFACE) {
            scaleaddvectors(&p->pos, &g_hit.pos, &normal, SURFACE_LIFT);
            lie_on(p, &normal);
        }
    }
    if (-into > LAND_SPEED || e->collision != EFFECT_HIT_BOUNCE)
        play_at(play, effect_loaded[p->effect].land, p, p->rot, fminf(-into * LAND_VOLUME, 1.0f), 0);
    return e->collision != EFFECT_HIT_EXPIRE;
}

static void leave_trail(EffectPart *p, void (*play)(int, const EffectSource *))
{
    const int trail = effect_loaded[p->effect].trail;
    float rate = TRAIL_RATE;

    if (trail < 0)
        return;
    /* The particles of the game have no record. */
    if (trail < EFFECT_BASE_FIRST && effect_record(trail)->rate > 0.0f)
        rate = effect_record(trail)->rate;
    for (p->trail += rate * p->time_scale / TICKS_PER_SECOND; p->trail >= 1.0f; p->trail -= 1.0f)
        play_at(play, trail, p, level_axes, 1.0f, 1);
}

void effect_parts_tick(void (*play)(int effect, const EffectSource *source))
{
    int i = 0;

    while (i < effect_part_count) {
        /* An effect that starts here can take the place of this part, so the part stays a copy until the end. */
        EffectPart p = effect_parts[i];
        const EffectRecord *e = effect_record(p.effect);
        int stays = 1;

        /* The thing can go before the part: a grenade is gone when its blast shows. */
        if (p.entity != 0 && !effect_entity_axes(p.entity, p.index, &p.last_pos, p.last_rot))
            let_go(&p);
        if (!p.rest) {
            stays = move(&p, e, play);
            leave_trail(&p, play);
        }
        p.age++;
        if (!stays || (p.life > 0 && p.age >= p.life)) {
            effect_parts[i] = effect_parts[--effect_part_count];
            play_at(play, effect_loaded[p.effect].end, &p, e->model[0] != 0 ? p.rot : level_axes, 1.0f, 0);
            continue;
        }
        effect_parts[i] = p;
        i++;
    }
}
