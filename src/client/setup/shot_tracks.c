/* Which gun fired the bullet of a hit.
 *
 * The hit event of the base has a place and no gun. The shot event has the gun, the start and the speed, and both have the tick of the server.
 * So the flight of each shot is computed again up to the tick of the hit, and the hit belongs to the shot that was there. No packet changes.
 */
#include "setup/shot_tracks.h"

#include <string.h>

#include "bullets.h"
#include "vectors.h"

enum { TRACKS = 256, FLIGHT_TICKS = 600, TICK_SLACK = 2 };
#define GRAVITY 0.0027222223579883575
#define REACH 0.75f       /* a hit on a body or a car is not exactly on the line */
#define REACH_FAR 0.01f   /* the speed in the event is rounded, so the error grows with the way */

typedef struct ShotTrack {
    int used;
    int gun, bullet, shooter, tick;
    vec3 pos, vel;
} ShotTrack;

static ShotTrack tracks[TRACKS];
static int next;

void shot_tracks_clear(void)
{
    memset(tracks, 0, sizeof tracks);
}

void shot_tracks_add(int gun, int bullet, int shooter, const vec3 *pos, const vec3 *vel, int tick)
{
    ShotTrack *t = &tracks[next];

    next = (next + 1) % TRACKS;
    t->used = 1;
    t->gun = gun;
    t->bullet = bullet;
    t->shooter = shooter;
    t->tick = tick;
    t->pos = *pos;
    t->vel = *vel;
}

/* One tick of the flight, as in bullet_sim.c. */
static void fly(vec3 *pos, vec3 *vel, float drag)
{
    vec3 way;
    float speed;

    vel->y = (float)(vel->y - GRAVITY);
    speed = vectorlength(vel);
    normalizevector(&way, vel);
    scaleaddvectors(vel, vel, &way, -speed * speed * drag);
    addvectors(pos, pos, vel);
}

/* The distance from a place to the line between two points. */
static float line_distance(const vec3 *from, const vec3 *to, const vec3 *place)
{
    vec3 way, off, near_point;
    float square, part;

    subtractvectors(&way, to, from);
    subtractvectors(&off, place, from);
    square = dotproduct(&way, &way);
    part = square > 0.0f ? dotproduct(&off, &way) / square : 0.0f;
    part = part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
    scaleaddvectors(&near_point, from, &way, part);
    return vectordistance(&near_point, place);
}

int shot_tracks_find(const vec3 *pos, int tick, int *bullet, int *shooter)
{
    float best = 1.0f;
    int i, gun = -1;

    *bullet = *shooter = -1;
    for (i = 0; i < TRACKS; i++) {
        const ShotTrack *t = &tracks[i];
        const int age = (int)((unsigned)tick - (unsigned)t->tick);
        const float drag = bullettype_get(t->bullet)->drag;
        vec3 at = t->pos, vel = t->vel;
        int step;

        if (!t->used || age < 0 || age > FLIGHT_TICKS)
            continue;
        for (step = 1; step <= age + TICK_SLACK; step++) {
            const vec3 before = at;

            fly(&at, &vel, drag);
            if (step >= age - TICK_SLACK) {
                /* 1 is the limit, so the shot with the smallest part of its reach wins. */
                const float part = line_distance(&before, &at, pos) / (REACH + REACH_FAR * vectordistance(&t->pos, pos));

                if (part < best) {
                    best = part;
                    gun = t->gun;
                    *bullet = t->bullet;
                    *shooter = t->shooter;
                }
            }
        }
    }
    return gun;
}
