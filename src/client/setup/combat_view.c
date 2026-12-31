/* The fights as a client sees them.
 *
 * No packet says who is in a fight, because a client can find out. It gets each shot near the player with its gun, each hit with its place, and the
 * health of the humans. So a wound is a health that went down, and what the client saw just before says who did it: a bullet that hit this body, an
 * explosion that was near, or another human at arm's length. A wound with none of them is a fall, a crash or a bleeding, and it starts no fight.
 *
 * The rules are the ones of the server (combat.h). The one thing that a client cannot know is who made an explosion, so the own one counts here.
 */
#include "setup/combat_view.h"

#ifdef SR_OVERROSA_TABLES

#include <string.h>

#include "combat.h"
#include "sr_runtime.h"
#include "vectors.h"

enum { BLASTS = 8, HIT_TICKS = 15, BLAST_TICKS = 180, BLEED_MOST = 2, FALL_DAMAGE = 0x78 };

#define HIT_REACH 1.5f   /* from the place of a hit to the center of the body */
#define MELEE_REACH 3.0f

typedef struct Seen {
    int is_there, health;
    int shooter; /* of the last bullet that hit the body, or -1 */
    int hit_ticks; /* how long the hit still explains a wound */
    CombatMeter meter;
} Seen;

typedef struct Blast {
    vec3 pos;
    float range;
    int ticks;
} Blast;

static Seen seen[SR_HUMAN_CAPACITY];
static Blast blasts[BLASTS];
static int next_blast;

void combat_view_clear(void)
{
    memset(seen, 0, sizeof seen);
    memset(blasts, 0, sizeof blasts);
}

static void add(int human, CombatSource source, float damage_or_distance)
{
    combat_meter_add(&seen[human].meter, combat_rules(), combat_points(combat_rules(), source, damage_or_distance));
}

void combat_view_shot(int item, const vec3 *pos, const vec3 *vel)
{
    const int shooter = sr_items[item].parent_human;
    int i;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        if (sr_humans[i].active && i != shooter)
            add(i, COMBAT_NEAR_SHOT, combat_shot_distance(pos, vel, &sr_humans[i].pos));
}

/* The human nearest to a place, and not "human", or -1. */
static int nearest(const vec3 *place, float reach, int human)
{
    int i, found = -1;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++) {
        const float distance = sr_humans[i].active && i != human ? vectordistance(place, &sr_humans[i].pos) : reach;

        if (distance < reach) {
            reach = distance;
            found = i;
        }
    }
    return found;
}

void combat_view_hit(int shooter, const vec3 *pos)
{
    const int human = nearest(pos, HIT_REACH, -1);

    if (human == -1)
        return;
    seen[human].shooter = shooter;
    seen[human].hit_ticks = HIT_TICKS;
}

void combat_view_blast(const vec3 *pos, float range)
{
    blasts[next_blast] = (Blast){*pos, range, BLAST_TICKS};
    next_blast = (next_blast + 1) % BLASTS;
}

static int is_in_blast(const vec3 *pos)
{
    int i;

    for (i = 0; i < BLASTS; i++)
        if (blasts[i].ticks > 0 && vectordistance(pos, &blasts[i].pos) <= blasts[i].range)
            return 1;
    return 0;
}

/* The health of a human went down by "damage". */
static void wound(int human, int damage)
{
    const Human *hu = &sr_humans[human];
    CombatSource source;
    int other = -1, i;

    if (seen[human].hit_ticks > 0) {
        source = COMBAT_BULLET;
        other = seen[human].shooter;
        if (other == human)
            return;
    } else if (damage <= BLEED_MOST && (hu->bleeding != 0 || hu->health < 1)) {
        return;
    } else if (is_in_blast(&hu->pos)) {
        source = COMBAT_BLAST;
    } else {
        /* The game takes the same number for each fall. */
        if (hu->vehicle_id != -1 || damage >= FALL_DAMAGE)
            return;
        other = nearest(&hu->pos, MELEE_REACH, human);
        if (other == -1 || sr_humans[other].health < 1)
            return;
        source = COMBAT_MELEE;
    }
    add(human, source, (float)damage);
    if (other != -1)
        add(other, source, (float)damage);
    if (hu->health < 1 && hu->health + damage > 0)
        for (i = 0; i < SR_HUMAN_CAPACITY; i++)
            if (sr_humans[i].active && i != human)
                add(i, COMBAT_NEAR_DEATH, vectordistance(&hu->pos, &sr_humans[i].pos));
}

float combat_view_level(int human)
{
    return (unsigned)human < SR_HUMAN_CAPACITY && sr_humans[human].active ? combat_meter_level(&seen[human].meter, combat_rules()) : 0.0f;
}

void combat_view_tick(void)
{
    int i;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++) {
        const Human *hu = &sr_humans[i];
        Seen *s = &seen[i];

        combat_meter_tick(&s->meter);
        if (!hu->active) {
            if (s->is_there)
                memset(s, 0, sizeof *s);
            continue;
        }
        if (s->is_there && hu->health < s->health)
            wound(i, s->health - hu->health);
        s->is_there = 1;
        s->health = hu->health;
        if (s->hit_ticks > 0)
            s->hit_ticks--;
    }
    for (i = 0; i < BLASTS; i++)
        if (blasts[i].ticks > 0)
            blasts[i].ticks--;
}

#endif
