/* The fights of the server. See combat.h. */
#include "combat.h"

#ifdef SR_OVERROSA_TABLES

#include <string.h>

#include "mod_files.h"
#include "sr_runtime.h"
#include "vectors.h"

#define SHOT_TICKS 30.0f

static CombatRecord rules;
static CombatMeter meters[SR_HUMAN_CAPACITY];

void combat_reload(void)
{
    size_t length;
    const char *text = mod_files_records(&length);

    combat_rules_build(&rules, text, length);
    memset(meters, 0, sizeof meters);
}

const CombatRecord *combat_rules(void)
{
    if (rules.duration == 0)
        combat_rules_build(&rules, "", 0);
    return &rules;
}

/* A thing that the humans around a place notice, and not "human". */
static void notice(int human, const vec3 *place, CombatSource source)
{
    int i;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        if (sr_humans[i].active && i != human)
            combat_meter_add(&meters[i], combat_rules(), combat_points(combat_rules(), source, vectordistance(place, &sr_humans[i].pos)));
}

void combat_hurt(int player, int human, int damage, CombatSource source)
{
    const Human *hu = &sr_humans[human];
    const float points = combat_points(combat_rules(), source, (float)damage);
    int other;

    if ((unsigned)player >= 256u || player == hu->player_id || damage <= 0)
        return;
    other = sr_players[player].human_id;
    combat_meter_add(&meters[human], combat_rules(), points);
    if (other != -1)
        combat_meter_add(&meters[other], combat_rules(), points);
    if (hu->health < 1 && hu->health + damage > 0)
        notice(human, &hu->pos, COMBAT_NEAR_DEATH);
}

float combat_shot_distance(const vec3 *pos, const vec3 *vel, const vec3 *place)
{
    const float square = dotproduct(vel, vel);
    vec3 off, near_point;
    float ticks;

    subtractvectors(&off, place, pos);
    ticks = square > 0.0f ? dotproduct(&off, vel) / square : 0.0f;
    ticks = ticks < 0.0f ? 0.0f : ticks > SHOT_TICKS ? SHOT_TICKS : ticks;
    scaleaddvectors(&near_point, pos, vel, ticks);
    return vectordistance(&near_point, place);
}

void combat_shot(int human, const vec3 *pos, const vec3 *vel)
{
    int i;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        if (sr_humans[i].active && i != human)
            combat_meter_add(&meters[i], combat_rules(), combat_points(combat_rules(), COMBAT_NEAR_SHOT, combat_shot_distance(pos, vel, &sr_humans[i].pos)));
}

float combat_level(int human)
{
    return (unsigned)human < SR_HUMAN_CAPACITY && sr_humans[human].active ? combat_meter_level(&meters[human], combat_rules()) : 0.0f;
}

void combat_tick(void)
{
    int i;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++) {
        if (!sr_humans[i].active)
            memset(&meters[i], 0, sizeof meters[i]);
        combat_meter_tick(&meters[i]);
    }
}

#endif
