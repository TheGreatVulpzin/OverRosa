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
/* A number that changes each time the place of an item gets a new item. */
unsigned actions_item_life(int item);

/* The most rounds or uses of an item of a type. An internal gun can hold more than a new one has. */
int item_most_uses(int type);
/* Say if a condition is true for the player that holds the item "self", and another item. "human" may be -1. */
int actions_condition_true(const Condition *condition, int human, int self, int other);

/* The end of the tick of an item in itemlogic: the events that came since the last one. Return 0 when the item is gone. */
int actions_item_tick(int item);
/* An event of a prop. "human" is the user, or -1. It runs now, so call it at the end of the tick. */
void actions_object_event(int object, EntityEvent event, int human);
/* The human released the use key. Return 1 when an action of an item took the press, so the release does not pick up what the action threw. */
int actions_use_released(int human);
/* One tick of the waits and the repeats. */
void actions_tick(void);

/* An event of a status: EVENT_START, EVENT_TICK or EVENT_END. It runs now. */
void actions_status_event(int human, int status, EntityEvent event);

/* "other" is a human for EVENT_HIT_BODY and an object for EVENT_HIT_VEHICLE. */
void actions_bullet_hit(int bullet, EntityEvent event, int other, BodyPart part, const vec3 *pos, const vec3 *normal);
void actions_bullet_expired(int bullet);

/* ---- what the players see ---- */

typedef enum ActionFollow { ACTION_AT_PLACE, ACTION_AT_HUMAN, ACTION_AT_ITEM, ACTION_AT_OBJECT } ActionFollow;

typedef struct ActionEffect {
    int effect;          /* a number of the effect catalog */
    ActionFollow follow; /* what the effect belongs to */
    int index;
    vec3 pos, dir;       /* where it is now. The direction points away from a wall or a body, or it is the look of the user */
} ActionEffect;

typedef struct ActionOutput {
    void (*effect)(const ActionEffect *effect);
    void (*message)(int player, const char *text);
    /* A bar for a player. "ticks" is the whole time. A text that is NULL takes the bar away. */
    void (*progress)(int player, const char *text, int ticks);
    /* The status in a slot of a player (statuses.h). "status" 0 takes it away. "ticks" is the time that is left, or 0 for no end. Return 0 when it
     * did not go out, and the call comes again. */
    int (*status)(int player, int slot, int status, int ticks);
    /* A problem for the owner of the server. */
    void (*warning)(const char *text);
} ActionOutput;

/* The server and the local game show things in their own way. NULL shows nothing. */
void actions_set_output(const ActionOutput *output);
/* Show a status with the output. With no output it returns 1. */
int actions_show_status(int player, int slot, int status, int ticks);
void actions_warn(const char *text);

#endif /* SR_ACTIONS_H */
