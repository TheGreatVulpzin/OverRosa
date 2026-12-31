/* The records of statuses: the sections of content/<file>.ini with type=status.
 *
 * A status is something that a player has for a time: a poison, a burn, a boost. An action gives it and takes it away (action=add_status and
 * action=remove_status), and a condition asks for it (status.<name>). It has no key for a damage or a heal: an action at each tick does that.
 *
 * Only the server runs a status (src/game/statuses.h). A client reads the title, the icon and the color, to show it. The code here has no
 * dependency on the game.
 */
#ifndef SR_STATUS_RECORDS_H
#define SR_STATUS_RECORDS_H

#include "entity_look.h"
#include "mod_records.h"

#define STATUS_MAX MOD_SECTIONS_MAX /* of all the mods together */
#define STATUS_NONE 0 /* no status has this number: the first one is 1 */

#define STATUS_TIME_MAX (365 * MOD_TICKS_DAY)

/* The order of the words of the key "stacking". */
typedef enum StatusStacking { STATUS_REFRESH, STATUS_EXTEND, STATUS_IGNORE } StatusStacking;

/* The parts of a human that damage_scale can name, in the order of BodyPart (src/game/gun_rules.h). */
#define STATUS_PARTS 4

typedef struct StatusRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE];
    char icon[MOD_REF_SIZE];
    int duration; /* ticks. 0: it stays until something takes it away */
    int stacking; /* StatusStacking */
    int max_duration;
    int tick_delay;
    float walk_scale, run_scale, jump_scale;
    float damage_scale;
    float damage_part[STATUS_PARTS]; /* finish() gives a part with no key the value of damage_scale */
    float screen_color[4];
    int keep_on_death, keep_on_round_end, keep_on_disconnect;
    LookLoops loops; /* the state always */
    EntityLook look; /* the events start, tick and end */
} StatusRecord;

extern const ModType mod_type_status;

#endif /* SR_STATUS_RECORDS_H */
