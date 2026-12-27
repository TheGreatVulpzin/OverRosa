/* The conditions in the records of a mod. See mod_condition.h. */
#include "mod_condition.h"

#include <float.h>
#include <stdio.h>
#include <string.h>

#include "mod_keys.h"

static const char *const who_names[CONDITION_WHO_COUNT] = {"user", "target", "self", "other"};

static const struct {
    const char *name;
    int number;
    ModUnit unit;
} values[CONDITION_VALUE_COUNT] = {
    [CONDITION_ON_FOOT] = {"on_foot", 0, MOD_UNIT_NONE},
    [CONDITION_IN_VEHICLE] = {"in_vehicle", 0, MOD_UNIT_NONE},
    [CONDITION_DRIVER] = {"driver", 0, MOD_UNIT_NONE},
    [CONDITION_BLEEDING] = {"bleeding", 0, MOD_UNIT_NONE},
    [CONDITION_DEAD] = {"dead", 0, MOD_UNIT_NONE},
    [CONDITION_FULL_HEALTH] = {"full_health", 0, MOD_UNIT_NONE},
    [CONDITION_HEALTH] = {"health", 1, MOD_UNIT_NONE},
    [CONDITION_MONEY] = {"money", 1, MOD_UNIT_NONE},
    [CONDITION_AMMO] = {"ammo", 1, MOD_UNIT_NONE},
    [CONDITION_SPEED] = {"speed", 1, MOD_UNIT_SPEED},
    [CONDITION_EMPTY] = {"empty", 0, MOD_UNIT_NONE},
    [CONDITION_FULL] = {"full", 0, MOD_UNIT_NONE},
    [CONDITION_MASS] = {"mass", 1, MOD_UNIT_MASS},
};

/* Take the spaces at both ends away. */
static char *trimmed(char *text)
{
    size_t n;

    text += strspn(text, " \t");
    n = strlen(text);
    while (n > 0 && (text[n - 1] == ' ' || text[n - 1] == '\t'))
        text[--n] = 0;
    return text;
}

static int wrong(const char *text, char *why, size_t why_size)
{
    if (why != NULL)
        message_invalid(why, why_size, "condition", text, "name, !name or name>=3");
    return 0;
}

static int unknown(const char *name, char *why, size_t why_size)
{
    MessageMatch match;
    int i;

    if (why == NULL)
        return 0;
    message_match_start(&match, name);
    for (i = 0; i < CONDITION_VALUE_COUNT; i++)
        message_match_add(&match, values[i].name);
    message_not_found(why, why_size, "condition", name, &match, "a name of the list in docs/mod-keys.md (section 7)");
    return 0;
}

static int read_sign(const char *at, ConditionTerm *term, size_t *width)
{
    const int equal = at[1] == '=';

    *width = 1u + (size_t)equal;
    switch (at[0]) {
    case '=': term->sign = CONDITION_EQUAL; *width = 1; return !equal;
    case '!': term->sign = CONDITION_NOT_EQUAL; return equal;
    case '<': term->sign = (unsigned char)(equal ? CONDITION_MOST : CONDITION_LESS); return 1;
    default: term->sign = (unsigned char)(equal ? CONDITION_LEAST : CONDITION_MORE); return 1;
    }
}

static int read_term(char *text, ConditionTerm *term, char *why, size_t why_size)
{
    const char *whole = text;
    char shown[CONDITION_SIZE];
    char *sign, *dot, *name = text;
    size_t width = 0;
    int i;

    snprintf(shown, sizeof shown, "%s", whole);
    memset(term, 0, sizeof *term);
    if (name[0] == '!') {
        term->not = 1;
        name = trimmed(name + 1);
    }
    sign = strpbrk(name, "=!<>");
    if (sign != NULL) {
        char *right;

        if (term->not || !read_sign(sign, term, &width))
            return wrong(shown, why, why_size);
        right = trimmed(sign + width);
        *sign = 0;
        name = trimmed(name);
        sign = right;
    }
    dot = strchr(name, '.');
    if (dot != NULL) {
        *dot = 0;
        for (i = 0; i < CONDITION_WHO_COUNT && !mod_name_equal(who_names[i], name); i++)
            ;
        if (i == CONDITION_WHO_COUNT) {
            *dot = '.';
            return unknown(name, why, why_size);
        }
        term->who = (unsigned char)i;
        name = dot + 1;
    }
    for (i = 0; i < CONDITION_VALUE_COUNT && !mod_name_equal(values[i].name, name); i++)
        ;
    if (i == CONDITION_VALUE_COUNT)
        return name[0] == 0 ? wrong(shown, why, why_size) : unknown(name, why, why_size);
    term->value = (unsigned char)i;
    if (sign == NULL)
        return 1;
    /* A value that is on or off has no number. */
    return (values[i].number && mod_read_number(sign, values[i].unit, -FLT_MAX, FLT_MAX, &term->limit)) || wrong(shown, why, why_size);
}

int condition_read(const char *text, Condition *condition, char *why, size_t why_size)
{
    char copy[CONDITION_SIZE], *part = copy;

    memset(condition, 0, sizeof *condition);
    if (strlen(text) >= sizeof copy) {
        if (why != NULL)
            snprintf(why, why_size, "condition too long (max %d characters)", CONDITION_SIZE - 1);
        return 0;
    }
    strcpy(copy, text);
    if (trimmed(copy)[0] == 0)
        return 1;
    while (part != NULL) {
        char *end = strpbrk(part, ",|");
        const char stop = end != NULL ? *end : 0;
        ConditionTerm term;

        if (end != NULL)
            *end++ = 0;
        if (condition->count == CONDITION_TERMS_MAX) {
            if (why != NULL)
                snprintf(why, why_size, "too many parts in the condition (max %d)", CONDITION_TERMS_MAX);
            condition->count = 0;
            return 0;
        }
        if (!read_term(trimmed(part), &term, why, why_size)) {
            condition->count = 0;
            return 0;
        }
        term.or_next = stop == '|';
        condition->terms[condition->count++] = term;
        part = end;
    }
    return 1;
}

static int term_true(const ConditionTerm *term, ConditionGet get, const void *user)
{
    double have = 0.0;

    if (!get(user, (ConditionWho)term->who, (ConditionValue)term->value, &have))
        return 0;
    switch (term->sign) {
    case CONDITION_EQUAL: return have == term->limit;
    case CONDITION_NOT_EQUAL: return have != term->limit;
    case CONDITION_LESS: return have < term->limit;
    case CONDITION_MOST: return have <= term->limit;
    case CONDITION_MORE: return have > term->limit;
    case CONDITION_LEAST: return have >= term->limit;
    default: return (have != 0.0) != term->not;
    }
}

int condition_true(const Condition *condition, ConditionGet get, const void *user)
{
    int i, any = 0;

    for (i = 0; i < condition->count; i++) {
        any = any || term_true(&condition->terms[i], get, user);
        if (condition->terms[i].or_next)
            continue;
        if (!any)
            return 0;
        any = 0;
    }
    return 1;
}

int condition_read_key(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    Condition condition;

    (void)name;
    (void)part;
    if (!condition_read(value, &condition, why, why_size))
        return 0;
    strcpy(field, value);
    return 1;
}
