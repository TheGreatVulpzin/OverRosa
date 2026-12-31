/* The actions of the mods in the game (type=action, common/action_records.h).
 *
 * Only the server runs an action. An event of a thing starts it: the use of an item, a drop, the hit of a bullet. A client in a network game has no
 * record of an action, so each call here does nothing there.
 *
 * A status of a player has events too (statuses.h). Its user, its self and its other are the player that has it.
 *
 * An action knows three things. The user is the player that caused it, self is the item that has the event, and other is what it hit. It works or
 * fails. An action that changes nothing fails. The price, the use of the item and the cooldown count only when it works. Then "next" runs, or
 * "fail_action". Actions that follow each other run in the same tick, ACTION_CHAIN_MAX at most. A wait and a repeat keep their place in a table of
 * tasks and go on in a later tick.
 *
 * The item events come at any place of the tick. They wait for actions_item_tick, so an action never changes the tables under a loop. The hit of a
 * bullet runs at once, after the game did all of the hit.
 */
#ifndef SR_ACTIONS_H
#define SR_ACTIONS_H

#include "entity_look.h"
#include "gun_rules.h"
#include "mod_condition.h"
#include "sr_types.h"

/* Read the actions of the active mods, after the items, the bullets, the vehicles and the effects. The tasks and the cooldowns end. Return the
 * number of the actions. */
int actions_reload(void);

/* ---- what the game tells ---- */

void actions_item_created(int item);
void actions_object_created(int object);
/* The player that bought or made an object. An item belongs to the last player that held it. */
void actions_object_owner(int object, int player);
void actions_item_event(int item, EntityEvent event);
/* Say if the players see or hear an effect of a mod for an event of the item. */
int actions_item_shows(int item, EntityEvent event);
/* A number that changes each time the place of an item gets a new item. It is 0 before the first one. The same for an object. */
unsigned actions_item_life(int item);
unsigned actions_object_life(int object);

/* The most rounds or uses of an item of a type. An internal gun can hold more than a new one has. */
int item_most_uses(int type);
/* Say if a condition is true for the player that holds the item "self", and another item. Each of them may be -1. */
int actions_condition_true(const Condition *condition, int human, int self, int other);

/* The value of a human that a client knows too, and a value of the game (round_time, hour). Return 0 when there is none now. */
int actions_human_value(int human, ConditionValue value, double *out);
int actions_game_value(ConditionValue value, double *out);

/* The same for a player with a body or with none. The user, self, other and the target are the player. */
int actions_player_condition(const Condition *condition, int player);
/* The number of the status or the mission of a condition, for condition_find_names. */
int actions_condition_name(ConditionValue value, const char *mod, const char *name);

/* The end of the tick of an item in itemlogic: the events that came since the last one. Return 0 when the item is gone. */
int actions_item_tick(int item);
/* An event of a prop. "human" is the user, or -1. It runs now, so call it at the end of the tick. */
void actions_object_event(int object, EntityEvent event, int human);
/* The human released the use key. Return 1 when an action of an item took the press, so the release does not pick up what the action threw. */
int actions_use_released(int human);
/* One tick of the waits and the repeats. */
void actions_tick(void);

/* The action of a name in a record of the mod "mod", or a negative number. */
int actions_find(const char *mod, const char *ref);
/* Run an action for a player with no event, such as the row of a shop. The user, self and other are the human. "price" takes the place of the price
 * of the action, and the player pays it when the action works. Return 1 when it worked or when it waits. */
int actions_run(int action, int human, int price);
/* Run the action of an event that belongs to a player with a body or with none, or to no player (-1). */
void actions_player_event(int player, int action);
/* Show an effect at a human. */
void actions_human_effect(int human, int effect);
/* Change the money of a player and tell the player. Return 0 when the money is not enough. */
int actions_pay(int player, int money);
/* Make an item for a human: in a pocket, in a hand, or on the ground with no room. Return the item, or -1. */
int actions_new_item(int type, int human);
/* Make a vehicle or a prop in front of a human. Return the object, or -1 with no room. */
int actions_new_object(int type, int human);
/* The height of the center of an object that stands on the ground. */
float actions_object_height(int type);
/* A free place for a vehicle or a prop on the ground under "at". "out" gets its center. Return 0 with no ground or no room. */
int actions_object_place(int type, const vec3 *at, vec3 *out);
/* Make a vehicle or a prop at a free one of the places of a list of names (map_places.h). Return the object, or -1. */
int actions_new_object_at(int type, int human, const char *mod, const char *location);
/* The human that drives a vehicle, or -1. */
int actions_driver(int object);
/* Take an item and all that is in it out of the world. */
void actions_delete_item(int item);

/* The level is whole, or the records are new: tell the owner about the actions with a place that the map does not have. */
void actions_level_changed(void);

/* An event of a status: EVENT_START, EVENT_TICK or EVENT_END. It runs now. */
void actions_status_event(int human, int status, EntityEvent event);

/* "other" is a human for EVENT_HIT_BODY and an object for EVENT_HIT_VEHICLE. */
void actions_bullet_hit(int bullet, EntityEvent event, int other, BodyPart part, const vec3 *pos, const vec3 *normal);
void actions_bullet_expired(int bullet);

/* ---- what the players see ---- */

typedef enum ActionFollow { ACTION_AT_PLACE, ACTION_AT_HUMAN, ACTION_AT_ITEM, ACTION_AT_OBJECT } ActionFollow;

/* What a key of a mod acts on: the vehicle of the player, else the item in the hand, else the player. The release of the key acts on the same one. */
typedef struct ActionSelf {
    ActionFollow kind;
    int index;
    unsigned life;
} ActionSelf;

ActionSelf actions_input_self(int player);
/* A key of a mod goes down or up. The effect and the action may be negative. "condition" may be NULL. Return 0 when the condition is false: then
 * nothing runs. */
int actions_input_event(int player, const ActionSelf *self, const Condition *condition, int action, int effect);

/* Something that belongs to a place, such as a location, happens to a human, an item or an object. The action and the effect may be negative. The user is
 * the human, the driver of the vehicle, or the last holder of the item. Self and other are the thing. */
void actions_thing_event(ActionFollow kind, int index, int action, int effect);

typedef struct ActionEffect {
    int effect;          /* a number of the effect catalog */
    ActionFollow follow; /* what the effect belongs to */
    int index;
    vec3 pos, dir;       /* where it is now. The direction points away from a wall or a body, or it is the look of the user */
} ActionEffect;

struct WireShop;
struct WireTeam;
struct WireMission;
struct WireEntityState;

typedef struct ActionOutput {
    void (*effect)(const ActionEffect *effect);
    void (*message)(int player, const char *text);
    /* A bar for a player. "ticks" is the whole time. A text that is NULL takes the bar away. */
    void (*progress)(int player, const char *text, int ticks);
    /* The status in a slot of a player (statuses.h). "status" 0 takes it away. "ticks" is the time that is left, or 0 for no end. Return 0 when it
     * did not go out, and the call comes again. */
    int (*status)(int player, int slot, int status, int ticks);
    /* The changes of one part of a shop for a player (shops.h). Return 0 when it did not go out, and the call comes again. */
    int (*shop)(int player, const struct WireShop *shop);
    /* What a client cannot know about a team (teams.h). Return 0 when it did not go out, and the call comes again. */
    int (*team)(int player, const struct WireTeam *team);
    /* A mission of the player, or a slot that is empty now (mission_mods.h). Return 0 when it did not go out, and the call comes again. */
    int (*mission)(int player, const struct WireMission *mission);
    /* The states of a thing that a client cannot see (entity_states.h). Return 0 when it did not go out, and the call comes again. */
    int (*entity_state)(int player, const struct WireEntityState *state);
    /* Say if the player has a client that knows the records of the mods. */
    int (*has_records)(int player);
    /* A problem for the owner of the server. */
    void (*warning)(const char *text);
} ActionOutput;

/* The server and the local game show things in their own way. NULL shows nothing. */
void actions_set_output(const ActionOutput *output);
/* Show a status with the output. With no output it returns 1. */
int actions_show_status(int player, int slot, int status, int ticks);
/* Show the changes of a shop. With no output it returns 1. */
int actions_show_shop(int player, const struct WireShop *shop);
/* Show a value of a team. With no output it returns 1. */
int actions_show_team(int player, const struct WireTeam *team);
/* Show a mission. With no output it returns 1. */
int actions_show_mission(int player, const struct WireMission *mission);
/* Show the states of a thing. With no output it returns 1. */
int actions_show_entity_state(int player, const struct WireEntityState *state);
/* Show a text to one player. */
void actions_show_message(int player, const char *text);
/* With no output no player has the records. */
int actions_player_has_records(int player);
void actions_warn(const char *text);

#endif /* SR_ACTIONS_H */
