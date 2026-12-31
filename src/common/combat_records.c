/* The keys of a fight, and how its number moves. See combat_records.h. */
#include "combat_records.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define FIELD(f) offsetof(CombatRecord, f), sizeof(((CombatRecord *)0)->f)
#define ALL_SOURCES ((1u << COMBAT_SOURCE_COUNT) - 1u)
#define USUAL_RANGE 30.0f
#define USUAL_DURATION (8 * 60)
#define USUAL_THRESHOLD 10.0f
#define WOUND_LEAST 10.0f /* a small wound still starts a fight */
#define SHOT_POINTS 10.0f
#define DEATH_POINTS 40.0f
#define SOURCES_EXPECTED "bullet, blast, melee, near_shot or near_death"

static const char *const source_words[COMBAT_SOURCE_COUNT] = {"bullet", "blast", "melee", "near_shot", "near_death"};

static int read_sources(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    const char *at = value;
    char word[MOD_REF_SIZE];
    unsigned found = 0;
    int i;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    while (mod_list_next(&at, word, sizeof word)) {
        for (i = 0; i < COMBAT_SOURCE_COUNT && !mod_name_equal(source_words[i], word); i++)
            ;
        if (i == COMBAT_SOURCE_COUNT || (found & (1u << i)) != 0)
            return 0;
        found |= 1u << i;
    }
    if (found == 0)
        return 0;
    *(unsigned *)field = found;
    return 1;
}

static const ModKey own[] = {
    {"sources", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(sources), .read = read_sources, .expected = "a list of " SOURCES_EXPECTED,
     .help = "What starts a fight or keeps it going. bullet, blast and melee are wounds from another player, for both of them. near_shot is a shot of "
             "another player, and near_death a player that another one kills. With no key all of them count"},
    {"range", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(range), .min = 0.1, .max = 1024, .standard = "30m", .help = "How far away near_shot and near_death still count. A nearer one counts more"},
    {"duration", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(duration), .min = 1, .max = 60 * 60 * 10, .standard = "8s", .help = "How long the fight goes on after the last thing that counts"},
    {"threshold", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(threshold), .min = 0, .max = COMBAT_MOST, .standard = "10",
     .help = "The number that starts a fight. One near shot adds less than 10, and a wound adds 10 or more"},
};

typedef struct CombatEntry {
    char mod[MOD_NAME_SIZE];
    CombatRecord record;
} CombatEntry;

static const ModKeyGroup groups[] = {MOD_OWN(own)};

const ModType mod_type_combat = {
    .name = "combat", .record_size = sizeof(CombatRecord), .max_sections = COMBAT_RECORDS_MAX, .max_records = COMBAT_RECORDS_MAX, .first_number = 0,
    .groups = groups, .group_count = MOD_COUNT(groups), .last_wins = 1,
    .help = "When a player is in a fight, for the condition combat. The last record of all the mods wins",
};

void combat_rules_build(CombatRecord *rules, const char *text, size_t length)
{
    static CombatEntry entries[COMBAT_RECORDS_MAX];
    static char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    ModTable table = {0};
    int i;

    table.type = &mod_type_combat;
    table.entries = entries;
    table.entry_size = sizeof entries[0];
    table.record_at = offsetof(CombatEntry, record);
    table.issues = issues;
    mod_table_read(&table, text, length);
    memset(rules, 0, sizeof *rules);
    rules->sources = ALL_SOURCES;
    rules->range = USUAL_RANGE;
    rules->duration = USUAL_DURATION;
    rules->threshold = USUAL_THRESHOLD;
    for (i = table.count - 1; i >= 0 && entries[i].mod[0] == 0; i--)
        ;
    if (i >= 0)
        *rules = entries[i].record;
    if (rules->sources == 0)
        rules->sources = ALL_SOURCES;
}

float combat_points(const CombatRecord *rules, CombatSource source, float damage_or_distance)
{
    if ((rules->sources & (1u << source)) == 0)
        return 0.0f;
    if (source == COMBAT_NEAR_SHOT || source == COMBAT_NEAR_DEATH)
        return damage_or_distance < rules->range ? (source == COMBAT_NEAR_SHOT ? SHOT_POINTS : DEATH_POINTS) * (1.0f - damage_or_distance / rules->range) : 0.0f;
    if (!(damage_or_distance > 0.0f))
        return 0.0f;
    return damage_or_distance > WOUND_LEAST ? damage_or_distance : WOUND_LEAST;
}

/* The number, also before the fight starts. */
static float number_of(const CombatMeter *meter, const CombatRecord *rules)
{
    return meter->left > 0 ? meter->peak * (float)meter->left / (float)rules->duration : 0.0f;
}

float combat_meter_level(const CombatMeter *meter, const CombatRecord *rules)
{
    return meter->is_on ? number_of(meter, rules) : 0.0f;
}

void combat_meter_add(CombatMeter *meter, const CombatRecord *rules, float points)
{
    float level;

    if (!(points > 0.0f))
        return;
    level = number_of(meter, rules) + points;
    meter->peak = level < COMBAT_MOST ? level : COMBAT_MOST;
    meter->left = rules->duration;
    if (meter->peak >= rules->threshold)
        meter->is_on = 1;
}

void combat_meter_tick(CombatMeter *meter)
{
    if (meter->left > 0)
        meter->left--;
    if (meter->left == 0)
        meter->is_on = 0;
}
