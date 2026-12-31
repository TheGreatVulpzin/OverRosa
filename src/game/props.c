/* The props in the world. See props.h. */
#include "props.h"

#include <math.h>
#include <string.h>

#include "actions.h"
#include "collide.h"
#include "item_containers.h"
#include "items.h"
#include "objects.h"
#include "object_types.h"
#include "particles.h"
#include "prop_mods.h"
#include "sr_runtime.h"
#include "sr_server.h"
#include "vectors.h"

#define FIXED_MASS 1.0e7f
#define GRAVITY 0.0027222223579883575f
#define RADIANS 0.017453292f
#define TICKS_PER_SECOND 60.0f

#define OPEN_ANGLE (5.0f * RADIANS)  /* a door is open from this angle */
#define SHUT_ANGLE (1.0f * RADIANS)  /* and shut below this one, so a push does not make both events many times */
#define DOOR_GRIP 0.0006f            /* radians for each tick. A slower door stops */
#define SHUT_SPEED 0.002f            /* a shut door needs a push of this speed */
#define DOOR_DAMPING 0.94f
#define DRIVE_STEPS 6.0f             /* a door that a player opens has its full speed after so many ticks */
#define DRIVE_EASE 0.2f              /* the part of the way that is left that it takes in one tick, near the end */
#define DRIVE_TIMEOUT (5 * 60)       /* something holds the door */
#define SPRING_FORCE 0.0004f

/* The bits of Object.rpm_net for a prop. No packet changes: a prop has no engine, and the packet of the vehicles has 13 bits for it. */
#define NET_OPEN 1
#define NET_LOCKED 2

typedef struct Prop {
    vec3 pos, rot[3]; /* where it was made */
    float angle, speed; /* of a door, in radians and for each tick */
    float target;
    int driven;     /* the ticks that the door turns to "target" */
    int held;       /* a player opened it, so the spring does not close it */
    int open, locked;
    int close_ticks, life;
    int storage; /* the item of a chest, or -1 */
    int user; /* the human that acts on it in this tick, or -1 */
    int opener; /* the last human that opened or closed it, or -1 */
    EntityEvents events;
    int users[OBJECT_EVENT_COUNT];
} Prop;

static Prop props[SR_OBJECT_CAPACITY];

/* ---- what a prop is ---- */

int prop_is(int type)
{
    return prop_mods_record(type) != NULL;
}

int prop_is_static(int type)
{
    const PropRecord *r = prop_mods_record(type);

    return r != NULL && prop_is_fixed(r);
}

int prop_is_door(int type)
{
    const PropRecord *r = prop_mods_record(type);

    return r != NULL && r->door.used;
}

static const PropRecord *record_of(int object)
{
    return (unsigned)object < SR_OBJECT_CAPACITY && sr_objects[object].active != 0 ? prop_mods_record(sr_objects[object].type) : NULL;
}

/* The storage on the server. */
static int storage_of(int object)
{
    const int item = props[object].storage;

    return item != -1 && item_storage_object(&sr_items[item]) == object ? item : -1;
}

int prop_storage(int object)
{
    const PropRecord *r = record_of(object);

    if (r == NULL || r->container.slots == 0)
        return -1;
    return sr_server ? storage_of(object) : item_storage_find(object);
}

int prop_storage_is_reachable(int object)
{
    const PropRecord *r = record_of(object);

    return r != NULL && r->container.slots > 0 && !prop_is_locked(object) && (!r->container.requires_open || prop_is_open(object));
}

int prop_is_open(int object)
{
    if (sr_server && storage_of(object) != -1)
        return item_container_is_open(&sr_items[storage_of(object)]);
    return sr_server ? props[object].open : (sr_objects[object].rpm_net & NET_OPEN) != 0;
}

int prop_is_locked(int object)
{
    if (sr_server && storage_of(object) != -1)
        return item_container_is_locked(storage_of(object));
    return sr_server ? props[object].locked : (sr_objects[object].rpm_net & NET_LOCKED) != 0;
}

static void event(int object, EntityEvent name, int human)
{
    props[object].events |= EVENT_BIT(name);
    props[object].users[name] = human;
}

void prop_event(int object, EntityEvent name)
{
    event(object, name, props[object].user);
}

void prop_created(int object)
{
    const PropRecord *r = record_of(object);
    const Object *o = &sr_objects[object];
    Prop *p = &props[object];
    int k;

    if (r == NULL)
        return;
    memset(p, 0, sizeof *p);
    p->pos = o->pos;
    for (k = 0; k < 3; k++)
        p->rot[k] = o->rot[k];
    p->locked = r->door.locked;
    p->life = r->lifetime;
    p->user = p->opener = -1;
    if (r->health > 0)
        sr_objects[object].health = r->health;
    p->storage = r->container.slots > 0 && sr_server ? item_storage_make(object) : -1;
}

void prop_removed(int object)
{
    if (prop_storage(object) != -1)
        deleteitem(prop_storage(object));
}

/* ---- the damage ---- */

void prop_set_user(int object, int human)
{
    props[object].user = human;
}

void prop_hurt(int object, int damage)
{
    const PropRecord *r = record_of(object);

    if (r == NULL || damage <= 0 || sr_objects[object].health < 1)
        return;
    event(object, EVENT_DAMAGE, props[object].user);
    if (r->health > 0)
        sr_objects[object].health -= damage;
}

int prop_is_whole(int object)
{
    const PropRecord *r = record_of(object);

    return r == NULL || r->health == 0 || sr_objects[object].health >= r->health;
}

/* ---- the door ---- */

static void to_world(vec3 *out, const vec3 rot[3], const float v[3])
{
    const vec3 local = {v[0], v[1], v[2]};

    projectvector(out, &local, rot);
}

/* The way that the center of the door goes when the angle grows, in the frame of the prop: the axis x the arm. */
static void way_of(const ModDoor *d, float way[3])
{
    const float *a = d->hinge_axis, *h = d->hinge;

    way[0] = a[2] * h[1] - a[1] * h[2];
    way[1] = a[0] * h[2] - a[2] * h[0];
    way[2] = a[1] * h[0] - a[0] * h[1];
}

/* 1 when a larger angle opens the door to its front, or -1. The front of a hatch is up. */
static float front_sign(const ModDoor *d)
{
    float way[3];

    way_of(d, way);
    if (fabsf(way[2]) > 0.1f * (fabsf(way[0]) + fabsf(way[1])))
        return way[2] < 0.0f ? 1.0f : -1.0f;
    return way[1] < 0.0f ? -1.0f : 1.0f;
}

static void limits_of(const ModDoor *d, float *low, float *high)
{
    const float most = d->max_angle * RADIANS;
    const float front = front_sign(d);

    *low = d->direction == DOOR_BOTH || (d->direction == DOOR_FRONT) != (front > 0.0f) ? -most : 0.0f;
    *high = d->direction == DOOR_BOTH || (d->direction == DOOR_FRONT) == (front > 0.0f) ? most : 0.0f;
}

/* The angle of the open door. It opens away from the human. */
static float open_angle(int object, const ModDoor *d, int human)
{
    float low, high, way[3];
    vec3 world, from;

    limits_of(d, &low, &high);
    if (d->direction != DOOR_BOTH)
        return low < 0.0f ? low : high;
    if (human == -1)
        return front_sign(d) * high;
    way_of(d, way);
    to_world(&world, props[object].rot, way);
    subtractvectors(&from, &sr_humans[human].pos, &props[object].pos);
    return dotproduct(&world, &from) > 0.0f ? low : high;
}

static void drive_to(Prop *p, float target)
{
    p->target = target;
    p->driven = 1;
    p->held = target != 0.0f;
}

int prop_open(int object, int open, int human)
{
    const PropRecord *r = record_of(object);
    Prop *p = &props[object];
    const int opens = p->driven ? p->target != 0.0f : p->open;

    if (prop_storage(object) != -1) {
        p->user = human;
        return item_container_open(prop_storage(object), open);
    }
    if (r == NULL || !r->door.used || (open && p->locked) || opens == (open != 0))
        return 0;
    p->opener = human;
    drive_to(p, open ? open_angle(object, &r->door, human) : 0.0f);
    return 1;
}

int prop_lock(int object, int locked)
{
    const PropRecord *r = record_of(object);
    Prop *p = &props[object];

    if (prop_storage(object) != -1)
        return item_container_lock(prop_storage(object), locked);
    if (r == NULL || !r->door.used || p->locked == (locked != 0))
        return 0;
    if (locked && p->angle != 0.0f)
        drive_to(p, 0.0f);
    p->locked = locked != 0;
    return 1;
}

/* The speed for the next tick, from the one that the solver left. */
static void turn(Prop *p, const ModDoor *d)
{
    const float full = d->speed * RADIANS / TICKS_PER_SECOND;
    float low, high;

    limits_of(d, &low, &high);
    if (p->locked && !p->driven)
        drive_to(p, 0.0f);
    if (p->driven) {
        const float left = p->target - p->angle;
        float wanted = left * DRIVE_EASE;

        wanted = wanted > full ? full : wanted < -full ? -full : wanted;
        wanted -= p->speed;
        p->speed += wanted > full / DRIVE_STEPS ? full / DRIVE_STEPS : wanted < -full / DRIVE_STEPS ? -full / DRIVE_STEPS : wanted;
        if (fabsf(left) < 0.1f * RADIANS) {
            p->speed = left;
            p->driven = 0;
        } else if (++p->driven > DRIVE_TIMEOUT) {
            p->driven = 0;
        }
    } else {
        p->speed *= DOOR_DAMPING;
        if (d->spring > 0.0f && !p->held && p->angle != 0.0f)
            p->speed -= d->spring * SPRING_FORCE * (p->angle + (p->angle > 0.0f ? 0.25f : -0.25f));
        else if (fabsf(p->speed) < DOOR_GRIP)
            p->speed = 0.0f;
        /* A push or the spring that brings the door back over the closed place stops there. */
        if (p->angle != 0.0f && (p->open || d->spring > 0.0f) && (p->angle + p->speed) * p->angle <= 0.0f)
            p->speed = -p->angle;
        else if (fabsf(p->angle) < SHUT_ANGLE && fabsf(p->speed) < SHUT_SPEED)
            p->speed = -p->angle;
    }
    if (p->angle + p->speed > high)
        p->speed = high - p->angle;
    if (p->angle + p->speed < low)
        p->speed = low - p->angle;
}

static void door_events(int object, Prop *p, const ModDoor *d)
{
    if (!p->open && fabsf(p->angle) > OPEN_ANGLE) {
        p->open = 1;
        p->close_ticks = d->close_delay;
        event(object, EVENT_OPEN, p->opener);
    } else if (p->open && fabsf(p->angle) < SHUT_ANGLE) {
        p->open = p->held = 0;
        event(object, EVENT_CLOSE, p->opener);
        p->opener = -1;
    }
    if (p->open && p->close_ticks > 0 && --p->close_ticks == 0) {
        drive_to(p, 0.0f);
        p->close_ticks = DRIVE_TIMEOUT; /* someone can hold it */
    }
}

/* The place of a point of the type with the door at an angle. "arm" is the point from the hinge at the angle 0, in the world. */
static vec3 turned(const vec3 *hinge, const vec3 *axis, const vec3 *arm, float angle)
{
    const float c = (float)cos(angle), s = (float)sin(angle), along = dotproduct(axis, arm) * (1.0f - c);
    vec3 cross, out;

    crossproduct(&cross, arm, axis); /* the function of the game gives b x a */
    out.x = hinge->x + arm->x * c + cross.x * s + axis->x * along;
    out.y = hinge->y + arm->y * c + cross.y * s + axis->y * along;
    out.z = hinge->z + arm->z * c + cross.z * s + axis->z * along;
    return out;
}

/* Put the points in their places. A static prop is a door that never turns. */
static void fix_points(int object, const PropRecord *r)
{
    const Object *o = &sr_objects[object];
    const ObjectType *t = &sr_objecttypes[o->type];
    Prop *p = &props[object];
    const int moves = r->door.used && !(p->locked && p->angle == 0.0f);
    vec3 hinge, axis = {0.0f, 1.0f, 0.0f}, arms[8];
    float push = 0.0f, inertia = 0.0f, next;
    int k;

    to_world(&hinge, p->rot, r->door.hinge);
    addvectors(&hinge, &hinge, &p->pos);
    if (r->door.used) {
        to_world(&axis, p->rot, r->door.hinge_axis);
        normalizevector(&axis, &axis);
    }
    for (k = 0; k < o->num_particles; k++) {
        const Particle *q = &sr_particles[o->particles[k]];
        vec3 arm, change, way;

        to_world(&arms[k], p->rot, &t->particles[k].pos.x);
        addvectors(&arms[k], &arms[k], &p->pos);
        subtractvectors(&arms[k], &arms[k], &hinge);
        /* What the solver did to the point: its speed less the way that it just moved. */
        subtractvectors(&change, &q->pos, &q->pos_prev);
        subtractvectors(&change, &q->vel, &change);
        subtractvectors(&arm, &q->pos, &hinge);
        crossproduct(&way, &arm, &axis);
        push += dotproduct(&way, &change);
        inertia += dotproduct(&way, &way);
    }
    if (moves) {
        if (inertia > 0.0f)
            p->speed += push / inertia;
        turn(p, &r->door);
    } else {
        p->speed = 0.0f;
    }
    next = p->angle + p->speed;
    for (k = 0; k < o->num_particles; k++) {
        Particle *q = &sr_particles[o->particles[k]];
        const vec3 to = turned(&hinge, &axis, &arms[k], next);

        q->pos = turned(&hinge, &axis, &arms[k], p->angle);
        subtractvectors(&q->vel, &to, &q->pos);
        q->mass = moves ? t->mass * t->particles[k].mass : FIXED_MASS;
        q->gravity = 0.0f;
    }
    p->angle = next;
    if (r->door.used)
        door_events(object, p, &r->door);
}

/* ---- the use ---- */

/* The nearest place of a line on the box of a prop: a part of the line from 0 to 1, or 2 with no hit. */
static float line_on_box(const Object *o, const float size[3], const vec3 *from, const vec3 *way)
{
    float near_end = 0.0f, far_end = 1.0f;
    vec3 start;
    int k;

    subtractvectors(&start, from, &o->pos);
    for (k = 0; k < 3; k++) {
        const float s = dotproduct(&start, &o->rot[k]), w = dotproduct(way, &o->rot[k]), half = size[k] * 0.5f;
        float a, b;

        if (fabsf(w) < 1e-6f) {
            if (fabsf(s) > half)
                return 2.0f;
            continue;
        }
        a = (-half - s) / w;
        b = (half - s) / w;
        near_end = fmaxf(near_end, fminf(a, b));
        far_end = fminf(far_end, fmaxf(a, b));
    }
    return near_end <= far_end ? near_end : 2.0f;
}

static int has_use(const PropRecord *r)
{
    return r->door.used || r->container.slots > 0 || r->prompt[0] != 0 || entity_look_event(&r->look, "use") != NULL || entity_look_action(&r->look, "use") != NULL;
}

int prop_in_reach(int object, const vec3 *pos)
{
    const PropRecord *r = record_of(object);
    const Object *o = &sr_objects[object];
    float square = 0.0f;
    vec3 way;
    int k;

    if (r == NULL)
        return 0;
    subtractvectors(&way, pos, &o->pos);
    for (k = 0; k < 3; k++) {
        const float out = fabsf(dotproduct(&way, &o->rot[k])) - r->size[k] * 0.5f;

        if (out > 0.0f)
            square += out * out;
    }
    return square <= r->use_distance * r->use_distance;
}

int prop_looked_at(const Human *human)
{
    const Bone *head = &human->bones[2];
    float nearest = 0.0f;
    int i, best = -1;

    if (human->vehicle_id != -1 || human->health < 1 || prop_mods_catalog()->count == 0)
        return -1;
    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        const PropRecord *r = record_of(i);
        vec3 way, to;
        float part, distance;

        if (r == NULL || !has_use(r))
            continue;
        scalevector(&way, &head->rot[2], -r->use_distance);
        part = line_on_box(&sr_objects[i], r->size, &head->pos, &way);
        distance = part * r->use_distance;
        if (part > 1.0f || (best != -1 && distance >= nearest))
            continue;
        /* Not through a wall. The end is a little before the prop, because a door can touch its wall. */
        scaleaddvectors(&to, &head->pos, &way, part * 0.95f);
        if (part > 0.0f && lineintersectlevel((float *)&head->pos, &to.x, 0))
            continue;
        nearest = distance;
        best = i;
    }
    return best;
}

void prop_use(int object, int human)
{
    if (!sr_server)
        return;
    props[object].user = human;
    if (prop_is_locked(object)) {
        event(object, EVENT_LOCKED, human);
        return;
    }
    event(object, EVENT_USE, human);
    prop_open(object, props[object].driven ? props[object].target == 0.0f : !prop_is_open(object), human);
}

/* ---- the tick ---- */

static void prop_tick(int object, const PropRecord *r)
{
    Object *o = &sr_objects[object];
    Prop *p = &props[object];
    const int broken = o->health < 1;
    int e;

    if (prop_is_fixed(r))
        fix_points(object, r);
    o->rpm_net = (prop_is_open(object) ? NET_OPEN : 0) | (prop_is_locked(object) ? NET_LOCKED : 0);
    if (p->storage != -1 && storage_of(object) != -1) {
        Item *storage = &sr_items[p->storage];

        /* It rests, so the physics of the items does not move it. */
        storage->pos = storage->pos_prev = o->pos;
        storage->vel = o->vel;
        storage->at_rest = 1;
    }
    if (broken)
        event(object, EVENT_DESTROY, p->user);
    for (e = 0; e < OBJECT_EVENT_COUNT && p->events != 0; e++)
        if ((p->events & EVENT_BIT(e)) != 0) {
            p->events &= ~EVENT_BIT(e);
            actions_object_event(object, (EntityEvent)e, p->users[e]);
        }
    p->user = -1;
    if (broken || (p->life > 0 && --p->life == 0))
        o->time_to_live = 0;
}

void props_tick(void)
{
    int i;

    if (!sr_server || prop_mods_catalog()->count == 0)
        return;
    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        const PropRecord *r = record_of(i);

        if (r != NULL)
            prop_tick(i, r);
    }
}
