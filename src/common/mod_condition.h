/* The conditions in the records of a mod: condition=bleeding, target.health<50.
 *
 *   name            the thing is on, or is not 0
 *   !name           not
 *   name>=3         a number: =, !=, <, <=, >, >=
 *   a|b             one of them
 *   a, b            all of them
 *
 * A name is one of the list of mod_condition.c. A prefix says whose value it is: target.health, self.ammo, other.speed. With no prefix it is the
 * one of the user. There are no brackets and no arithmetic. status.<name> asks if a player has a status: status.poison, target.status.poison,
 * status.medic:poison. mission.<name>.active and mission.<name>.complete ask if the player has a mission now, and if it was complete in this round.
 * state.<name> asks if a thing is in a state (entity_look.h). A user has no state, so with no prefix it is the one of self.
 * The code has no dependency on the game.
 */
#ifndef SR_MOD_CONDITION_H
#define SR_MOD_CONDITION_H

#include <stddef.h>

#define CONDITION_SIZE 128
#define CONDITION_TERMS_MAX 8

typedef enum ConditionWho { CONDITION_USER, CONDITION_TARGET, CONDITION_SELF, CONDITION_OTHER, CONDITION_WHO_COUNT } ConditionWho;

/* The order of the names in mod_condition.c. The table there says which ones are numbers. */
typedef enum ConditionValue {
    CONDITION_ON_FOOT,
    CONDITION_IN_VEHICLE,
    CONDITION_DRIVER,
    CONDITION_BLEEDING,
    CONDITION_DEAD,
    CONDITION_FULL_HEALTH,
    CONDITION_HEALTH,
    CONDITION_MONEY,
    CONDITION_AMMO,
    CONDITION_SPEED,
    CONDITION_EMPTY,
    CONDITION_FULL,
    CONDITION_MASS,
    CONDITION_HEIGHT, /* over the ground */
    CONDITION_COMBAT, /* how much the user is in a fight, from 0 to 100 (combat_records.h) */
    CONDITION_SPECTATOR, /* the player has no living body */
    CONDITION_ROUND_TIME, /* what is left of the round. It has no value outside of a round */
    CONDITION_HOUR, /* the clock of the world mode, from 0 to 24. A day goes from 8 to 18. It has no value in another mode */
    CONDITION_NIGHT, /* the sun is low or under the ground (condition_is_night) */
    CONDITION_STATUS, /* status.<name>. The term has the name */
    CONDITION_MISSION_ACTIVE, /* mission.<name>.active */
    CONDITION_MISSION_COMPLETE, /* mission.<name>.complete */
    CONDITION_STATE, /* state.<name>. The number of the term is the one of entity_state_number */
    CONDITION_VALUE_COUNT
} ConditionValue;

typedef enum ConditionSign { CONDITION_IS, CONDITION_EQUAL, CONDITION_NOT_EQUAL, CONDITION_LESS, CONDITION_MOST, CONDITION_MORE, CONDITION_LEAST } ConditionSign;

typedef struct ConditionTerm {
    unsigned char who, value, sign;
    unsigned char not;  /* 1: !name */
    unsigned char or_next; /* 1: the next term is another choice of the same part */
    double limit;       /* in the unit of the game: meters for each tick */
    int name;           /* the place of the name of a status, a mission or a state in "names" */
    int number;         /* the number of that thing (condition_find_names) */
} ConditionTerm;

typedef struct Condition {
    int count; /* 0: always true */
    ConditionTerm terms[CONDITION_TERMS_MAX];
    char names[CONDITION_SIZE]; /* the names of the statuses, the missions and the states, each with its end */
} Condition;

/* Read a condition. Return 1, or 0 with a text in "why". An empty text is always true. "why" may be NULL. */
int condition_read(const char *text, Condition *condition, char *why, size_t why_size);

/* Say if the term of a value has a name. */
int condition_has_name(ConditionValue value);
/* Give each name of a status or a mission its number. "find" returns the number of a name in a record of the mod "mod". */
void condition_find_names(Condition *condition, const char *mod, int (*find)(ConditionValue value, const char *mod, const char *name));

/* Write a condition with the id of the mod "mod" in front of each name of a status or a mission that has no id. Return 0 when "out" has no room. */
int condition_add_mod(const char *text, const char *mod, char *out, size_t size);

/* The value of a name now. "number" is the number of a status, a mission or a state, or 0. Return 0 when the thing is not there or does not have the value: the term is
 * then false. */
typedef int (*ConditionGet)(const void *user, ConditionWho who, ConditionValue value, int number, double *out);

int condition_true(const Condition *condition, ConditionGet get, const void *user);

/* The hour of a clock of the world mode, in ticks. */
double condition_hour(int clock);

/* 1 when the sun is less than 10 degrees over the horizon. "up" is the cosine of the angle of the sun from straight up. In the World mode this is from
 * 17:20 to 6:40. */
int condition_is_night(double up);

/* The reader for a row of the key table (ModKeyRead). "field" is a text of CONDITION_SIZE bytes. */
int condition_read_key(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);

#endif /* SR_MOD_CONDITION_H */
