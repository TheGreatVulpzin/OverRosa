/* The reader of the values of the keys of a mod. See mod_keys.h. */
#include "mod_keys.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One way to write a unit. The value in the unit of the game is the number * times / by. The two parts keep a value such as 6000m/s exact. */
typedef struct UnitForm {
    ModUnit unit;
    const char *suffix;
    double times, by;
} UnitForm;

/* The game has 60 ticks in one second. The first form of a unit is the one of the messages. */
static const UnitForm forms[] = {
    {MOD_UNIT_TIME, "s", 60, 1},    {MOD_UNIT_TIME, "ms", 60, 1000},   {MOD_UNIT_TIME, "min", 3600, 1}, {MOD_UNIT_TIME, "h", 216000, 1},
    {MOD_UNIT_SPEED, "m/s", 1, 60}, {MOD_UNIT_SPEED, "km/h", 1, 216},  {MOD_UNIT_LENGTH, "m", 1, 1},    {MOD_UNIT_LENGTH, "cm", 1, 100},
    {MOD_UNIT_MASS, "kg", 1, 1},    {MOD_UNIT_MASS, "g", 1, 1000},     {MOD_UNIT_ANGLE, "deg", 1, 1},
};
#define FORM_COUNT (sizeof forms / sizeof forms[0])

static const char *const unit_words[MOD_UNIT_COUNT] = {"number", "time", "speed", "length", "mass", "angle"};

static const char *skip_space(const char *text)
{
    while (*text == ' ' || *text == '\t')
        text++;
    return text;
}

/* Read the number at the start of a text, with its unit. "end" gets the place after it and after the spaces. Return 0 for no number. */
static int read_unit(const char *text, ModUnit unit, double *out, const char **end)
{
    char *after;
    double v = strtod(text, &after);
    size_t f;

    if (after == text || !isfinite(v))
        return 0;
    for (f = 0; f < FORM_COUNT; f++) {
        const size_t n = strlen(forms[f].suffix);
        char next;

        if (forms[f].unit != unit || strncmp(after, forms[f].suffix, n) != 0)
            continue;
        next = after[n];
        if (next != 0 && next != ' ' && next != '\t' && next != ',')
            continue;
        v = v * forms[f].times / forms[f].by;
        /* A time is a whole number of ticks. A time with no unit is ticks already. */
        if (unit == MOD_UNIT_TIME)
            v = floor(v + 0.5);
        after += n;
        break;
    }
    *out = v;
    *end = skip_space(after);
    return 1;
}

int mod_read_number(const char *text, ModUnit unit, double min, double max, double *out)
{
    const char *end;

    return read_unit(text, unit, out, &end) && *end == 0 && *out >= min && *out <= max;
}

int mod_read_vec3(const char *text, ModUnit unit, double min, double max, float out[3])
{
    int axis;

    for (axis = 0; axis < 3; axis++) {
        const char *end;
        double v;

        if (!read_unit(skip_space(text), unit, &v, &end) || v < min || v > max || *end != (axis < 2 ? ',' : 0))
            return 0;
        out[axis] = (float)v;
        text = end + 1;
    }
    return 1;
}

int mod_yes_no(const char *text)
{
    return mod_name_equal(text, "yes") ? 1 : mod_name_equal(text, "no") ? 0 : -1;
}

static int find_word(const char *const *words, const char *text)
{
    int i;

    for (i = 0; words[i] != NULL; i++)
        if (mod_name_equal(words[i], text))
            return i;
    return -1;
}

static int count_words(const char *const *words)
{
    int n = 0;

    while (words[n] != NULL)
        n++;
    return n;
}

static int text_ok(const char *text, size_t size)
{
    size_t i, n = strlen(text);

    if (n == 0 || n >= size)
        return 0;
    for (i = 0; i < n; i++)
        if ((unsigned char)text[i] < 32 || (unsigned char)text[i] > 126)
            return 0;
    return 1;
}

/* A list of names or of words. The field gets "a,b,c" with no spaces, and an empty text for "none". */
static int read_list(const ModKey *key, char *out, const char *value)
{
    char one[MOD_REF_SIZE];
    const char *at = value;
    const size_t length = strlen(value);
    size_t used = 0;
    int count = 0;

    out[0] = 0;
    if (length == 0 || value[length - 1] == ',')
        return 0;
    if (key->kind == MOD_KEY_NAMES && mod_name_equal(value, MOD_NONE))
        return 1;
    while (mod_list_next(&at, one, sizeof one)) {
        const char *text = one;
        size_t n;

        if (key->kind == MOD_KEY_WORDS) {
            const int word = find_word(key->words, one);

            if (word < 0)
                return 0;
            text = key->words[word];
        } else if (!mod_ref_ok(one)) {
            return 0;
        }
        n = strlen(text);
        if (++count > (int)key->max || used + n + 2 > key->size)
            return 0;
        if (used > 0)
            out[used++] = ',';
        memcpy(out + used, text, n + 1);
        used += n;
    }
    return 1;
}

static int read_value(const ModKey *key, void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    double v;
    int k;

    switch (key->kind) {
    case MOD_KEY_NUMBER:
        if (!mod_read_number(value, key->unit, key->min, key->max, &v))
            return 0;
        *(float *)field = (float)v;
        return 1;
    case MOD_KEY_WHOLE:
    case MOD_KEY_TIME:
        if (!mod_read_number(value, key->kind == MOD_KEY_TIME ? MOD_UNIT_TIME : key->unit, key->min, key->max, &v) || v != floor(v))
            return 0;
        *(int *)field = (int)v;
        return 1;
    case MOD_KEY_VEC3: {
        float out[3];

        if (!mod_read_vec3(value, key->unit, key->min, key->max, out))
            return 0;
        memcpy(field, out, sizeof out);
        return 1;
    }
    case MOD_KEY_YES_NO:
        k = mod_yes_no(value);
        if (k < 0)
            return 0;
        *(int *)field = k;
        return 1;
    case MOD_KEY_CHOICE:
        k = find_word(key->words, value);
        if (k < 0)
            return 0;
        *(int *)field = k;
        return 1;
    case MOD_KEY_WORDS:
    case MOD_KEY_NAMES:
        return read_list(key, (char *)field, value);
    case MOD_KEY_TEXT:
        if (!text_ok(value, key->size))
            return 0;
        break;
    case MOD_KEY_POINT:
        if (!mod_word_ok(value, key->size))
            return 0;
        break;
    case MOD_KEY_FILE:
        if (strlen(value) >= key->size)
            return 0;
        if ((key->flags & MOD_KEY_GAME) != 0 && strncmp(value, MOD_GAME_PREFIX, strlen(MOD_GAME_PREFIX)) == 0) {
            if (mod_game_find(key->target, value + strlen(MOD_GAME_PREFIX)) < 0)
                return 0;
        } else {
            const char *colon = (key->flags & MOD_KEY_OWN) == 0 ? strchr(value, ':') : NULL;

            /* A dot in the name is an extension that the author wrote. The id of a mod can have one. */
            if (!(colon != NULL ? mod_ref_ok(value) : mod_name_ok(value)) || strchr(colon != NULL ? colon + 1 : value, '.') != NULL)
                return 0;
        }
        break;
    case MOD_KEY_NAME:
        if (strlen(value) >= key->size || !mod_ref_ok(value))
            return 0;
        break;
    case MOD_KEY_CUSTOM:
        return key->read(field, name, part, value, why, why_size);
    }
    strcpy((char *)field, value);
    return 1;
}

int mod_key_read(const ModKey *key, void *group, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    char expected[MESSAGE_SIZE];

    why[0] = 0;
    if (read_value(key, (char *)group + key->offset, name, part, value, why, why_size))
        return 1;
    if (why[0] == 0) {
        mod_key_expected(key, expected, sizeof expected);
        message_value(why, why_size, name, value, expected);
    }
    return 0;
}

void mod_key_limit(const ModKey *key, double value, char *out, size_t size)
{
    const ModUnit unit = key->kind == MOD_KEY_TIME ? MOD_UNIT_TIME : key->unit;
    size_t f;

    /* A part of a second reads better in milliseconds. */
    if (unit == MOD_UNIT_TIME && value > 0.0 && value < 60.0) {
        snprintf(out, size, "%.0fms", value * 1000.0 / 60.0);
        return;
    }
    for (f = 0; f < FORM_COUNT; f++)
        if (forms[f].unit == unit) {
            snprintf(out, size, "%.10g%s", value * forms[f].by / forms[f].times, forms[f].suffix);
            return;
        }
    snprintf(out, size, "%.10g", value);
}

void mod_key_expected(const ModKey *key, char *out, size_t size)
{
    char low[32], high[32];
    const char *what = mod_target_name(key->target);
    size_t used = 0;
    int i;

    switch (key->kind) {
    case MOD_KEY_NUMBER:
    case MOD_KEY_WHOLE:
    case MOD_KEY_TIME: {
        const ModUnit unit = key->kind == MOD_KEY_TIME ? MOD_UNIT_TIME : key->unit;

        if (unit == MOD_UNIT_NONE) {
            message_range(out, size, key->min, key->max, key->kind == MOD_KEY_WHOLE);
            break;
        }
        mod_key_limit(key, key->min, low, sizeof low);
        mod_key_limit(key, key->max, high, sizeof high);
        snprintf(out, size, "%s %s from %s to %s", unit == MOD_UNIT_ANGLE ? "an" : "a", unit_words[unit], low, high);
        break;
    }
    case MOD_KEY_VEC3:
        mod_key_limit(key, key->min, low, sizeof low);
        mod_key_limit(key, key->max, high, sizeof high);
        snprintf(out, size, "three numbers x, y, z from %s to %s", low, high);
        break;
    case MOD_KEY_YES_NO:
        snprintf(out, size, MESSAGE_EXPECT_YES_NO);
        break;
    case MOD_KEY_WORDS:
        if (key->max > 1.0)
            used = (size_t)snprintf(out, size, "one or more of ");
        message_list(out + used, size - used, key->words, count_words(key->words));
        break;
    case MOD_KEY_CHOICE:
        message_list(out, size, key->words, count_words(key->words));
        break;
    case MOD_KEY_TEXT:
        message_text(out, size, (int)key->size - 1);
        break;
    case MOD_KEY_POINT:
        snprintf(out, size, "the name of a point");
        break;
    case MOD_KEY_FILE:
        used = (size_t)snprintf(out, size, "%s", MESSAGE_EXPECT_FILE);
        for (i = 0; (key->flags & MOD_KEY_GAME) != 0 && i < mod_game_count(key->target) && used < size; i++)
            used += (size_t)snprintf(out + used, size - used, "%s%s%s", i + 1 == mod_game_count(key->target) ? " or " : ", ", MOD_GAME_PREFIX,
                                     mod_game_name(key->target, i));
        break;
    case MOD_KEY_NAME:
        snprintf(out, size, "%s name, mod:name, overrosa:name or none", what);
        break;
    case MOD_KEY_NAMES:
        snprintf(out, size, "1 to %d %s names with commas between them, or none", (int)key->max, what);
        break;
    case MOD_KEY_CUSTOM:
        snprintf(out, size, "%s", key->expected != NULL ? key->expected : "another value");
        break;
    }
}

const char *mod_key_kind_name(ModKeyKind kind)
{
    static const char *const names[] = {"number", "whole number", "time", "3 numbers", "yes, no", "choice", "words", "text", "point", "file", "name", "names", "own form"};

    return names[kind];
}

int mod_key_count(const ModType *type)
{
    int g, n = 0;

    for (g = 0; g < type->group_count; g++)
        n += type->groups[g].count;
    return n;
}

const ModKey *mod_key_at(const ModType *type, int number, size_t *base)
{
    int g;

    for (g = 0; g < type->group_count && number >= 0; g++) {
        if (number < type->groups[g].count) {
            if (base != NULL)
                *base = type->groups[g].base;
            return &type->groups[g].keys[number];
        }
        number -= type->groups[g].count;
    }
    return NULL;
}

/* Compare the first "n" bytes with no case. */
static int same_part(const char *a, const char *b, size_t n)
{
    char x[MOD_NAME_SIZE], y[MOD_NAME_SIZE];

    if (n >= sizeof x)
        return 0;
    memcpy(x, a, n);
    memcpy(y, b, n);
    x[n] = y[n] = 0;
    return mod_name_equal(x, y);
}

/* Match a name with a family such as "<event>_effect". */
static int family_match(const char *family, const char *name, char *part, size_t part_size)
{
    const char *open = strchr(family, '<'), *close = strchr(family, '>');
    const size_t before = (size_t)(open - family), after = strlen(close + 1), length = strlen(name);
    size_t n, i;

    if (length <= before + after || !same_part(name, family, before) || !same_part(name + length - after, close + 1, after))
        return 0;
    n = length - before - after;
    if (n >= part_size)
        n = part_size - 1;
    memcpy(part, name + before, n);
    part[n] = 0;
    if (strncmp(open, "<n>", 3) == 0)
        for (i = 0; i < n; i++)
            if (part[i] < '0' || part[i] > '9')
                return 0;
    return 1;
}

int mod_key_find(const ModType *type, const char *name, char *part, size_t part_size)
{
    const int count = mod_key_count(type);
    int k;

    part[0] = 0;
    for (k = 0; k < count; k++)
        if (mod_name_equal(mod_key_at(type, k, NULL)->name, name))
            return strchr(name, '<') == NULL ? k : -1;
    for (k = 0; k < count; k++) {
        const char *family = mod_key_at(type, k, NULL)->name;

        if (strchr(family, '<') != NULL && family_match(family, name, part, part_size))
            return k;
    }
    part[0] = 0;
    return -1;
}

void mod_seen_add(ModSeen *seen, int number)
{
    seen->bits[number / 32] |= (uint32_t)1 << (number % 32);
}

static int seen_number(const ModSeen *seen, int number)
{
    return (seen->bits[number / 32] >> (number % 32) & 1u) != 0;
}

/* The number of a key from the name in its row, or -1. */
static int row_number(const ModType *type, const char *name)
{
    const int count = mod_key_count(type);
    int k;

    for (k = 0; k < count; k++)
        if (strcmp(mod_key_at(type, k, NULL)->name, name) == 0)
            return k;
    return -1;
}

int mod_seen(const ModSeen *seen, const char *name)
{
    const int number = row_number(seen->type, name);

    return number >= 0 && seen_number(seen, number);
}

int mod_has_value(const ModSeen *seen, const char *name)
{
    const int number = row_number(seen->type, name);

    return number >= 0 && seen_number(seen, number) && !(seen->client && (mod_key_at(seen->type, number, NULL)->flags & MOD_KEY_SERVER) != 0);
}

const char *mod_seen_prefix(const ModSeen *seen, const char *prefix)
{
    const int count = mod_key_count(seen->type);
    int k;

    for (k = 0; k < count; k++) {
        const ModKey *key = mod_key_at(seen->type, k, NULL);

        if (seen_number(seen, k) && strncmp(key->name, prefix, strlen(prefix)) == 0)
            return key->name;
    }
    return NULL;
}
