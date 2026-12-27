/* The conditions in the records of a mod: condition=bleeding, target.health<50.
 *
 *   name            the thing is on, or is not 0
 *   !name           not
 *   name>=3         a number: =, !=, <, <=, >, >=
 *   a|b             one of them
 *   a, b            all of them
 *
 * A name is one of the list of mod_condition.c. A prefix says whose value it is: target.health, self.ammo, other.speed. With no prefix it is the
 * one of the user. There are no brackets and no arithmetic. The code has no dependency on the game.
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
    CONDITION_VALUE_COUNT
} ConditionValue;

typedef enum ConditionSign { CONDITION_IS, CONDITION_EQUAL, CONDITION_NOT_EQUAL, CONDITION_LESS, CONDITION_MOST, CONDITION_MORE, CONDITION_LEAST } ConditionSign;

typedef struct ConditionTerm {
    unsigned char who, value, sign;
    unsigned char not;  /* 1: !name */
    unsigned char or_next; /* 1: the next term is another choice of the same part */
    double limit;       /* in the unit of the game: meters for each tick */
} ConditionTerm;

typedef struct Condition {
    int count; /* 0: always true */
    ConditionTerm terms[CONDITION_TERMS_MAX];
} Condition;

/* Read a condition. Return 1, or 0 with a text in "why". An empty text is always true. "why" may be NULL. */
int condition_read(const char *text, Condition *condition, char *why, size_t why_size);

/* The value of a name now. Return 0 when the thing is not there or does not have the value: the term is then false. */
typedef int (*ConditionGet)(const void *user, ConditionWho who, ConditionValue value, double *out);

int condition_true(const Condition *condition, ConditionGet get, const void *user);

/* The reader for a row of the key table (ModKeyRead). "field" is a text of CONDITION_SIZE bytes. */
int condition_read_key(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);

#endif /* SR_MOD_CONDITION_H */
