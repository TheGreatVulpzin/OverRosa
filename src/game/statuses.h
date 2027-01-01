/* The statuses of the players in the game (type=status, common/status_records.h).
 *
 * Only the server and the local game run a status. A human has up to STATUS_SLOTS of them, one of each kind. An action gives it and takes it away
 * at any place of the tick, so its events wait for statuses_tick, and an action never starts another one under a loop. The changes of the speed, of
 * the jump and of the damage count at once.
 *
 * A status ends with its time, with an action, or with the death of the human. Its end event runs in each case. A status with keep_on_death goes
 * with the player to the next human, and its time goes on. A new round ends all of them with no event, but keep_on_round_end takes one to the next
 * round. The body of a player that left the game keeps its statuses. When the body is gone, keep_on_disconnect keeps one for the account until the
 * player comes back. The time stops while a status waits for a new round or for its account. The memory of the program holds them, so a restart of
 * the server ends them.
 */
#ifndef SR_STATUSES_H
#define SR_STATUSES_H

#include "gun_rules.h"
#include "sr_types.h"
#include "status_catalog.h"
#include "wire.h"

#define STATUS_SLOTS WIRE_STATUS_SLOTS

/* What the statuses of a human change, all of them together. */
typedef struct StatusScales {
    float walk, run, jump;
    float damage[STATUS_PARTS + 1]; /* in the order of BodyPart. The last place is a damage with no part, such as a fall */
} StatusScales;

/* Read the statuses of the active mods. Every human loses its statuses. Return the number of them. */
int statuses_reload(void);
/* Take the statuses of every human away, with no event. */
void statuses_clear(void);

/* The number of a status in a record of the mod "mod", or STATUS_NONE. */
int status_find(const char *mod, const char *ref);
const StatusCatalogEntry *status_entry(int number); /* or NULL */
/* The registry number of the icon, or -1. */
int status_icon(int number);

/* Give a status. "duration" is in ticks, and 0 is the one of the record. Return 0 when nothing changes. */
int human_status_add(int human, int number, int duration);
int human_status_remove(int human, int number);
/* Give a status, or start its time again. "stacking" does not count: it is for a place where the human stays. */
void human_status_keep(int human, int number);
int human_has_status(int human, int number);
/* NULL when no status changes the human. */
const StatusScales *human_status_scales(const Human *human);
/* The damage that a human receives. PART_COUNT is no part. */
int human_status_damage(const Human *human, int damage, BodyPart part);

/* A human was made at this index. */
void statuses_human_created(int human);
/* One tick, after the items. */
void statuses_tick(void);

#endif /* SR_STATUSES_H */
