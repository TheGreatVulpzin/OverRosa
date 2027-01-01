/* The record of a fight: a section of content/<file>.ini with type=combat.
 *
 * Each human has a number from 0 to 100 that says how much the human is in a fight. A wound from another player raises it, and so does a shot or a
 * death that is near. It falls to 0 in the time of "duration" after the last of them. What a human does to the own body never counts.
 * A fight starts when the number gets to "threshold". Before that it counts as 0, so one far shot starts nothing. Each condition can ask for it:
 * "combat" (in a fight) or "combat>=60".
 *
 * The server and a client count with the same rules, each with what it knows (src/game/combat.c and src/client/setup/combat_view.c). With more than
 * one record the last one wins. The code has no dependency on the game.
 */
#ifndef SR_COMBAT_RECORDS_H
#define SR_COMBAT_RECORDS_H

#include "mod_records.h"

#define COMBAT_RECORDS_MAX 16
#define COMBAT_MOST 100.0f

/* What can raise the number. The words are in combat_records.c, in this order. */
typedef enum CombatSource {
    COMBAT_BULLET,
    COMBAT_BLAST,
    COMBAT_MELEE,
    COMBAT_NEAR_SHOT,
    COMBAT_NEAR_DEATH,
    COMBAT_SOURCE_COUNT
} CombatSource;

typedef struct CombatRecord {
    char name[MOD_NAME_SIZE];
    unsigned sources; /* a bit for each CombatSource */
    float range;      /* of a shot and of a death that are near, in meters */
    int duration;     /* ticks */
    float threshold;  /* the number that starts a fight */
} CombatRecord;

/* The number of one human. */
typedef struct CombatMeter {
    float peak; /* at the last thing that raised it */
    int left;   /* ticks until it is 0 */
    int is_on;  /* it came to the threshold, and it was not 0 since then */
} CombatMeter;

extern const ModType mod_type_combat;

/* The rules of a records file: the last record, or the usual ones. */
void combat_rules_build(CombatRecord *rules, const char *text, size_t length);

/* How much a thing raises the number: a wound by its damage, and a near thing by its distance. 0 when it does not count. */
float combat_points(const CombatRecord *rules, CombatSource source, float damage_or_distance);

/* 0 before the fight starts. */
float combat_meter_level(const CombatMeter *meter, const CombatRecord *rules);
void combat_meter_add(CombatMeter *meter, const CombatRecord *rules, float points);
void combat_meter_tick(CombatMeter *meter);

#endif /* SR_COMBAT_RECORDS_H */
