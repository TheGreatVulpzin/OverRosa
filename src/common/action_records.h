/* The records of actions: the sections of content/<file>.ini with type=action.
 *
 * An action is something that happens in the game: a heal, a blast, an item that appears. It has a name, and an event of a thing starts it with
 * <event>_action (entity_look.h). An effect is only the look. An action works or fails, so it can start another action in each case (next,
 * fail_action), and a chain of actions is a rule with no script.
 *
 * Only the server runs an action. A shop can sell one (shop_records.h), so a client gets the title and the price of an action that has a title, and
 * nothing of the others. The rows of the keys are in action_records.c, and the rules are in src/game/actions.h. The code has no dependency on the
 * game.
 */
#ifndef SR_ACTION_RECORDS_H
#define SR_ACTION_RECORDS_H

#include "entity_look.h"
#include "map_place.h"
#include "mod_condition.h"
#include "mod_parts.h"
#include "mod_records.h"

#define ACTION_MAX 1024      /* of all the mods together */
#define ACTION_CHAIN_MAX 16  /* the actions that follow each other with no wait between them */
#define ACTION_MESSAGE_SIZE 128
#define ACTION_PROGRESS_SIZE 48
#define ACTION_EVENTS_SIZE 160
#define ACTION_MISSION_SIZE 256
#define ACTION_MISSION_NAMES 32

/* The order of the words of the key "action". */
typedef enum ActionKind {
    ACTION_HEAL,
    ACTION_DAMAGE,
    ACTION_BLAST,
    ACTION_GIVE,
    ACTION_TAKE,
    ACTION_MONEY,
    ACTION_SPAWN,
    ACTION_REMOVE,
    ACTION_LAUNCH,
    ACTION_WAIT,
    ACTION_MESSAGE,
    ACTION_REFILL,
    ACTION_ATTACH,
    ACTION_DETACH,
    ACTION_OPEN,
    ACTION_LOCK,
    ACTION_ADD_STATUS,
    ACTION_REMOVE_STATUS,
    ACTION_TELEPORT,
    ACTION_START_MISSION,
    ACTION_COMPLETE_MISSION,
    ACTION_FAIL_MISSION,
    ACTION_CANCEL_MISSION,
    ACTION_COMPLETE_OBJECTIVE,
    ACTION_ADD_MISSION_PROGRESS,
    ACTION_SHOW_OBJECTIVE,
    ACTION_SET_STATE,
    ACTION_KIND_COUNT
} ActionKind;

/* The order of the words of the key "value". */
typedef enum ActionValue { ACTION_ON, ACTION_OFF, ACTION_TOGGLE } ActionValue;

/* The order of the words of the key "target". */
typedef enum ActionTarget {
    ACTION_TO_USER,
    ACTION_TO_SELF,
    ACTION_TO_OTHER,
    ACTION_TO_AIM,
    ACTION_TO_OWNER,
    ACTION_TO_OWNED,
    ACTION_TO_NEARBY,
    ACTION_TO_TEAM,
    ACTION_TO_ALL
} ActionTarget;

#define ACTION_DAMAGE_NOT_SET (-1)
#define ACTION_PUSH_NOT_SET (-1.0f)
#define ACTION_GLASS_NOT_SET (-1.0f)

typedef struct ActionRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE]; /* of its button in a shop */
    int kind;   /* ActionKind */
    int target; /* ActionTarget. finish() gives a section with no key the usual one of its kind */
    char condition[CONDITION_SIZE];
    int price;
    int consume;
    int cooldown; /* ticks */
    float chance;
    int repeat_count, repeat_delay;
    char effect[MOD_REF_SIZE];
    char message[ACTION_MESSAGE_SIZE];
    char next[MOD_REF_SIZE];
    char fail_action[MOD_REF_SIZE], fail_effect[MOD_REF_SIZE];
    float range, radius;
    int amount;
    int stop_bleeding, revive;
    int damage; /* points of health */
    int damage_head, damage_torso, damage_arm, damage_leg, damage_vehicle; /* or ACTION_DAMAGE_NOT_SET */
    float bleed_chance;
    float stun; /* ticks for each point of damage */
    float push; /* meters a tick */
    float push_up;
    float push_vehicle, push_up_vehicle; /* or ACTION_PUSH_NOT_SET */
    int ragdoll_time; /* ticks */
    float falloff;    /* the exponent of the distance. 0: the same force up to the radius */
    float wave_speed; /* meters a tick. 0: the blast is everywhere at once */
    float glass_range; /* meters, or ACTION_GLASS_NOT_SET: the radius */
    char entity[MOD_REF_SIZE];
    int count;
    float speed; /* meters a tick */
    float spread;
    int time;
    char progress_text[ACTION_PROGRESS_SIZE];
    char mount[MOD_WORD_SIZE];
    int value; /* ActionValue */
    char state[MOD_WORD_SIZE];
    char status[MOD_REF_SIZE];
    int duration; /* ticks. 0: the one of the status */
    char mission[ACTION_MISSION_SIZE]; /* a list of names */
    char objective[MOD_WORD_SIZE]; /* empty: the first one */
    char location[MAP_LOCATION_SIZE]; /* the places of a spawn (location) or of a teleport (destination), or empty */
    char end_condition[CONDITION_SIZE];
    char cancel_events[ACTION_EVENTS_SIZE]; /* a list of words */
    char cancel_action[MOD_REF_SIZE], cancel_effect[MOD_REF_SIZE];
} ActionRecord;

/* The words of cancel_events: the events of an item (EntityEvent), and then these. */
enum { ACTION_CANCEL_HURT = OBJECT_EVENT_COUNT, ACTION_CANCEL_MOVE, ACTION_CANCEL_DEATH, ACTION_CANCEL_COUNT };

/* Say if the entity of an action must be an item. A vehicle does not go in a hand. */
int action_wants_item(const ActionRecord *action);

/* The place of a word of cancel_events in this order, or -1. */
int action_cancel_find(const char *word);

extern const ModType mod_type_action;

/* Say what is wrong with the actions that follow the record at "place" of a table of actions with no wait between them: too many of them, or one
 * that comes back to itself. Return 1 with a text in "why", or 0. */
int action_chain_problem(const ModTable *table, int place, char *why, size_t why_size);

#endif /* SR_ACTION_RECORDS_H */
