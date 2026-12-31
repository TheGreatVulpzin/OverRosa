/* The records of the missions: the sections of content/<file>.ini with type=mission.
 *
 * A mission has objectives, and it completes when all the needed ones are complete. The game does three kinds of objective by itself: it brings an item
 * to a place (deliver), it trades an item between teams (trade), and it waits for players in a place (enter). An objective with a goal counts what an
 * action adds, an objective with a condition waits for it, and any objective takes the action complete_objective. So a mission with no key "objective"
 * can be about anything.
 *
 * The four missions of the game have records too (game_records.c), so a patch changes one of them, and weight=0 turns it off. The code has no
 * dependency on the game: src/game/mission_mods.h runs the records. */
#ifndef SR_MISSION_RECORDS_H
#define SR_MISSION_RECORDS_H

#include "entity_look.h"
#include "map_place.h"
#include "mod_condition.h"
#include "mod_records.h"

/* The numbers of the missions of the game, in the order of their names (mod_names.c). */
typedef enum MissionOfGame { MISSION_ACQUISITION, MISSION_LIMO_ACQUISITION, MISSION_TRANSACTION, MISSION_THREE_WAY_DEAL, MISSIONS_OF_GAME } MissionOfGame;

#define MISSION_MAX 256 /* of all the mods together */
#define MISSION_ROLES_MAX 4
#define MISSION_OBJECTIVES_MAX 8
#define MISSION_ITEMS_MAX 16 /* the items of one mission in the world, and so the largest goal of deliver */
#define MISSION_GUARDS_MAX 16
#define MISSION_LIST_NAMES 32
#define MISSION_LIST_SIZE 1024
#define MISSION_TEXT_SIZE 256
#define MISSION_LINE_SIZE 128
#define MISSION_MESSAGE_SIZE 64 /* the game sends 63 letters of a message */
#define MISSION_REWARD_MAX 1000000
#define MISSION_PRICE_NOT_SET (-2.0f) /* the change of the price comes from the reward (mission_price_change) */

/* The order of the words of the keys. */
typedef enum MissionObjective { MISSION_NO_OBJECTIVE, MISSION_DELIVER, MISSION_TRADE, MISSION_ENTER } MissionObjective;
typedef enum MissionScope { MISSION_OF_TEAM, MISSION_OF_PLAYER, MISSION_OF_SERVER } MissionScope;
typedef enum MissionSplit { MISSION_PAYS_EACH, MISSION_PAYS_SPLIT, MISSION_PAYS_CARRIER } MissionSplit;

/* The keys "role.<name>.": what the teams of a mission do not have in common. The teams take the roles in the order of the file. */
typedef struct MissionRole {
    char name[MOD_WORD_SIZE];
    int team_count; /* 0: no key. It is 1, and the last role takes all the teams that are left */
    char description[MISSION_TEXT_SIZE];
    int reward[2]; /* from, to. All 0: the reward of the mission */
    int money;
    int has_item;
} MissionRole;

/* The keys "objective.<name>.". */
typedef struct MissionStep {
    char name[MOD_WORD_SIZE];
    char description[MISSION_LINE_SIZE];
    int goal; /* 0: no key */
    char condition[CONDITION_SIZE];
    int optional;
    int hidden;
    char hidden_text[MISSION_LINE_SIZE];
    char needs[MISSION_TEXT_SIZE]; /* the key "requires": the names of other objectives */
} MissionStep;

typedef struct MissionRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE];
    int objective; /* MissionObjective */
    int scope;     /* MissionScope */
    char description[MISSION_TEXT_SIZE];
    int goal; /* 0: no key */
    char complete_condition[CONDITION_SIZE];
    char items[MISSION_LIST_SIZE];
    char location[MAP_LOCATION_SIZE], destination[MAP_LOCATION_SIZE];
    char vehicle[MOD_REF_SIZE];
    int guard_count[2]; /* from, to */
    char teams[MISSION_LIST_SIZE];
    int min_teams, max_teams; /* 0: no key */
    int reward[2]; /* from, to */
    int reward_split; /* MissionSplit */
    float share_price_change, rival_share_price_change;
    int weight;
    int time_limit; /* ticks. 0: no end */
    char condition[CONDITION_SIZE], fail_condition[CONDITION_SIZE];
    int repeat;   /* 0: no limit */
    int cooldown; /* ticks */
    char start_message[MISSION_MESSAGE_SIZE], complete_message[MISSION_MESSAGE_SIZE], fail_message[MISSION_MESSAGE_SIZE];
    char start_action[MOD_REF_SIZE], complete_action[MOD_REF_SIZE], fail_action[MOD_REF_SIZE], cancel_action[MOD_REF_SIZE];
    char start_effect[MOD_REF_SIZE], complete_effect[MOD_REF_SIZE], fail_effect[MOD_REF_SIZE], cancel_effect[MOD_REF_SIZE];
    int role_count, step_count;
    MissionRole roles[MISSION_ROLES_MAX];
    MissionStep steps[MISSION_OBJECTIVES_MAX];
    LookLoops loops; /* MISSION_STATES */
} MissionRecord;

/* The objectives of a mission: the one of the keys "objective", "goal" and "complete_condition" comes first, when the record has one of them, and then
 * the ones with a name. */
#define MISSION_GOALS_MAX (MISSION_OBJECTIVES_MAX + 1)
typedef struct MissionGoal {
    const char *name;        /* "" for the first one */
    const char *description; /* "" when the text of the mission says it */
    const char *condition;
    int kind; /* MissionObjective */
    int goal; /* at least 1 */
    int counts; /* 1: the record has a goal, so an action can add to it */
    int optional;
    int hidden;              /* 1: it does not show until it is complete, or until an action shows it */
    const char *hidden_text; /* the row while it does not show. "": no row */
    unsigned needs;          /* the objectives that come first. It does not show or count before they are complete. Bits */
} MissionGoal;

int mission_goals(const MissionRecord *record, MissionGoal goals[MISSION_GOALS_MAX]);

/* The title that the players read. */
const char *mission_title(const MissionRecord *record);

/* The change of the price of a share: a part of the price, from -1 to 1. With no key it is the one of the game: 2.5 percent for each $1000 of the
 * reward, and in a trade a rival loses the half of it. */
float mission_price_change(const MissionRecord *record, int reward, int rival);

/* The values of the marks in a text of a mission: {item}, {vehicle}, {location}, {destination}, {team}, {partner}, {reward}, {money}, {progress} and
 * {goal}. */
typedef struct MissionValues {
    const char *item, *vehicle, *location, *destination, *team, *partner;
    int reward, money, progress, goal;
} MissionValues;

void mission_text(char *out, size_t size, const char *text, const MissionValues *values);

/* The description with its marks: the one of the role, else the one of the mission, else the text of the game. "in_building" says where the item is. */
const char *mission_description(const MissionRecord *record, int role, int in_building, int has_money);

extern const ModType mod_type_mission;

#endif /* SR_MISSION_RECORDS_H */
