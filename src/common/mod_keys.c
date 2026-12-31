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
    {MOD_UNIT_TIME, "d", MOD_TICKS_DAY, 1},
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

/* The part of a text before a mark, with no spaces around it. "at" goes past the mark, or to the end of the text. Return 0 for a part that is too long. */
static int next_part(const char **at, const char *mark, char *out, size_t size)
{
    const char *start = skip_space(*at), *stop = strstr(start, mark);
    size_t n = stop != NULL ? (size_t)(stop - start) : strlen(start);

    *at = stop != NULL ? stop + strlen(mark) : start + n;
    while (n > 0 && (start[n - 1] == ' ' || start[n - 1] == '\t'))
        n--;
    if (n >= size)
        return 0;
    memcpy(out, start, n);
    out[n] = 0;
    return 1;
}

#define PART_SIZE 96

int mod_read_range(const char *text, ModUnit unit, double min, double max, ModRange *out)
{
    char low[PART_SIZE];
    const char *at = text;
    double from, to;

    if (!next_part(&at, "..", low, sizeof low) || !mod_read_number(low, unit, min, max, &from))
        return 0;
    to = from;
    if (strstr(text, "..") != NULL && (!mod_read_number(skip_space(at), unit, min, max, &to) || from > to))
        return 0;
    out->low = (float)from;
    out->high = (float)to;
    return 1;
}

int mod_read_curve(const char *text, ModUnit unit, double min, double max, ModCurve *out)
{
    ModCurve curve = {0};
    char one[PART_SIZE];
    int more = 1;

    while (more) {
        more = strchr(text, '>') != NULL;
        if (curve.count == MOD_CURVE_MAX || !next_part(&text, ">", one, sizeof one) ||
            !mod_read_range(one, unit, min, max, &curve.values[curve.count++]))
            return 0;
    }
    *out = curve;
    return 1;
}

static int hex_digit(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

int mod_read_color(const char *text, int parts, float *out)
{
    float color[4];
    int i;

    if (parts < 1 || parts > 4)
        return 0;
    if (text[0] == '#') {
        if (strlen(text) != (size_t)parts * 2 + 1)
            return 0;
        for (i = 0; i < parts; i++) {
            const int high = hex_digit(text[1 + i * 2]), low = hex_digit(text[2 + i * 2]);

            if (high < 0 || low < 0)
                return 0;
            color[i] = (float)(high * 16 + low) / 255.0f;
        }
    } else {
        for (i = 0; i < parts; i++) {
            char one[PART_SIZE];
            const int more = strchr(text, ',') != NULL;
            double number;

            if (more != (i < parts - 1) || !next_part(&text, ",", one, sizeof one) || !mod_read_number(one, MOD_UNIT_NONE, 0.0, 1.0, &number))
                return 0;
            color[i] = (float)number;
        }
    }
    memcpy(out, color, (size_t)parts * sizeof(float));
    return 1;
}

static int read_colors(const char *text, ModColors *out)
{
    ModColors colors = {0};
    char one[PART_SIZE];
    int more = 1;

    while (more) {
        more = strchr(text, '>') != NULL;
        if (colors.count == MOD_CURVE_MAX || !next_part(&text, ">", one, sizeof one) || !mod_read_color(one, 3, colors.values[colors.count++]))
            return 0;
    }
    *out = colors;
    return 1;
}

float mod_range_at(const ModRange *range, float chance)
{
    return range->low + (range->high - range->low) * chance;
}

/* The two values around a part of a life. Return how far it is from the first to the second. */
static float curve_place(int count, float part, int *first)
{
    const float place = (part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part) * (float)(count - 1);

    *first = (int)place < count - 2 ? (int)place : count - 2;
    return place - (float)*first;
}

float mod_curve_at(const ModCurve *curve, float part, float chance)
{
    float at, low;
    int i;

    if (curve->count < 2)
        return curve->count == 1 ? mod_range_at(&curve->values[0], chance) : 0.0f;
    at = curve_place(curve->count, part, &i);
    low = mod_range_at(&curve->values[i], chance);
    return low + (mod_range_at(&curve->values[i + 1], chance) - low) * at;
}

void mod_colors_at(const ModColors *colors, float part, float out[3])
{
    float at;
    int i, k;

    if (colors->count < 2) {
        for (k = 0; k < 3; k++)
            out[k] = colors->count == 1 ? colors->values[0][k] : 1.0f;
        return;
    }
    at = curve_place(colors->count, part, &i);
    for (k = 0; k < 3; k++)
        out[k] = colors->values[i][k] + (colors->values[i + 1][k] - colors->values[i][k]) * at;
}

int mod_bool(const char *text)
{
    return mod_name_equal(text, "true") ? 1 : mod_name_equal(text, "false") ? 0 : -1;
}

static int find_word(const char *const *words, const char *text)
{
    int i;

    for (i = 0; words[i] != NULL; i++)
        if (mod_name_equal(words[i], text))
            return i;
    return -1;
}

int mod_key_is_word(const ModKey *key, const char *text)
{
    return key->words != NULL && find_word(key->words, text) >= 0;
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

/* The name of a file. A dot in the name is an extension that the author wrote. The id of a mod can have one. */
static int file_ok(const ModKey *key, const char *value)
{
    const char *colon = (key->flags & MOD_KEY_OWN) == 0 ? strchr(value, ':') : NULL;

    if ((key->flags & MOD_KEY_GAME) != 0 && strncmp(value, MOD_GAME_PREFIX, strlen(MOD_GAME_PREFIX)) == 0)
        return mod_game_find(key->target, value + strlen(MOD_GAME_PREFIX)) >= 0;
    return (colon != NULL ? mod_ref_ok(value) : mod_name_ok(value)) && strchr(colon != NULL ? colon + 1 : value, '.') == NULL;
}

/* A list of names, of files or of words. The field gets "a,b,c" with no spaces, and an empty text for "none". */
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
    if ((key->kind == MOD_KEY_NAMES || (key->flags & MOD_KEY_HIDE) != 0) && mod_name_equal(value, MOD_NONE))
        return 1;
    while (mod_list_next(&at, one, sizeof one)) {
        const char *text = one;
        char plain[MOD_REF_SIZE];
        size_t n;

        if (key->kind == MOD_KEY_WORDS) {
            const int word = find_word(key->words, one);

            if (word < 0)
                return 0;
            text = key->words[word];
        } else if (key->kind == MOD_KEY_FILES) {
            if (!file_ok(key, one))
                return 0;
        } else {
            strcpy(plain, one);
            if (((key->flags & MOD_KEY_WEIGHT) != 0 && mod_name_weight(plain) == 0) || !mod_ref_ok(plain))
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

static int is_number(const ModKey *key)
{
    return key->kind == MOD_KEY_NUMBER || key->kind == MOD_KEY_WHOLE || key->kind == MOD_KEY_TIME;
}

const ModKey *mod_key_changed(const ModKey *key, const char *part, char *op)
{
    /* The family attachment.gun.<key> names the rows gun.<key>. */
    const char *start = strchr(key->name, '.') + 1;
    const size_t before = (size_t)(strchr(start, '<') - start);
    size_t n = strlen(part);
    char name[MOD_NAME_SIZE];
    int k;

    *op = '=';
    if (n > 0 && strchr("*+-", part[n - 1]) != NULL)
        *op = part[--n];
    if (before + n >= sizeof name)
        return NULL;
    memcpy(name, start, before);
    memcpy(name + before, part, n);
    name[before + n] = 0;
    for (k = 0; k < key->change_count; k++)
        if (mod_name_equal(key->changes[k].name, name))
            return &key->changes[k];
    return NULL;
}

/* The unit of the number after an operator. */
static ModUnit operand_unit(const ModKey *key, char op)
{
    return op == '*' ? MOD_UNIT_NONE : key->kind == MOD_KEY_TIME ? MOD_UNIT_TIME : key->unit;
}

static void unknown_change(const ModKey *key, const char *name, const char *part, char *why, size_t why_size)
{
    const size_t length = strlen(name) - strlen(part);
    char full[MOD_NAME_SIZE * 2];
    MessageMatch match;
    int k;

    message_match_start(&match, name);
    for (k = 0; k < key->change_count; k++) {
        if ((key->changes[k].flags & MOD_KEY_FIXED) != 0)
            continue;
        snprintf(full, sizeof full, "%.*s%s", (int)length, name, strchr(key->changes[k].name, '.') + 1);
        message_match_add(&match, full);
    }
    message_name(why, why_size, "unknown key", name, &match);
}

static int read_change(const ModKey *key, ModChanges *changes, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    double scratch[MOD_CHANGE_GROUP / sizeof(double)];
    char op;
    const ModKey *row = mod_key_changed(key, part, &op);
    ModKey open;
    double number;
    int i;

    if (row == NULL) {
        unknown_change(key, name, part, why, why_size);
        return 0;
    }
    if ((row->flags & MOD_KEY_FIXED) != 0) {
        snprintf(why, why_size, "%s: this key cannot be changed here", name);
        return 0;
    }
    if (op != '=' && !is_number(row)) {
        snprintf(why, why_size, "%.*s: %c= requires a number", (int)strlen(name) - 1, name, op);
        return 0;
    }
    if (op != '=' && !mod_read_number(value, operand_unit(row, op), -MOD_NUMBER_MAX, MOD_NUMBER_MAX, &number)) {
        message_value(why, why_size, name, value, "a number");
        return 0;
    }
    if (op == '=' && (row->offset + row->size > sizeof scratch ||
                      !mod_key_read((key->flags & MOD_KEY_OPEN) != 0 ? mod_key_open(row, &open) : row, scratch, name, "", value, why, why_size)))
        return 0;
    for (i = 0; i < changes->count && (changes->list[i].key != row || changes->list[i].op != op); i++)
        ;
    if (i == MOD_CHANGES_MAX) {
        snprintf(why, why_size, "too many changes (max %d)", MOD_CHANGES_MAX);
        return 0;
    }
    if (strlen(value) >= sizeof changes->list[i].value)
        return 0;
    if (i == changes->count)
        changes->count++;
    changes->list[i].key = row;
    changes->list[i].op = op;
    strcpy(changes->list[i].value, value);
    return 1;
}

static void change_number(const ModKey *row, char op, const char *value, void *field)
{
    double now = row->kind == MOD_KEY_NUMBER ? *(float *)field : *(int *)field, by;

    if (!mod_read_number(value, operand_unit(row, op), -MOD_NUMBER_MAX, MOD_NUMBER_MAX, &by))
        return;
    now = op == '*' ? now * by : op == '+' ? now + by : now - by;
    now = now < row->min ? row->min : now > row->max ? row->max : now;
    if (row->kind == MOD_KEY_NUMBER)
        *(float *)field = (float)now;
    else
        *(int *)field = (int)floor(now + 0.5);
}

void mod_changes_apply(const ModChanges *changes, char op, void *group, const char *mod, int unsafe)
{
    int i;

    for (i = 0; i < changes->count; i++) {
        const ModChange *c = &changes->list[i];
        const ModKey *row = c->key;
        ModKey open;
        char full[MOD_REF_SIZE], why[MESSAGE_SIZE];

        if (c->op != op)
            continue;
        if (unsafe)
            row = mod_key_open(row, &open);
        if (op != '=') {
            change_number(row, op, c->value, (char *)group + row->offset);
            continue;
        }
        snprintf(full, sizeof full, "%s", c->value);
        /* The group is of another mod, so its names need the id. */
        if (row->target != MOD_TARGET_NONE && strchr(c->value, ':') == NULL && !mod_name_equal(c->value, MOD_NONE))
            snprintf(full, sizeof full, "%s:%s", mod, c->value);
        mod_key_read(row, group, row->name, "", full, why, sizeof why);
    }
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
    case MOD_KEY_RANGE:
        return mod_read_range(value, key->unit, key->min, key->max, (ModRange *)field);
    case MOD_KEY_CURVE:
        return mod_read_curve(value, key->unit, key->min, key->max, (ModCurve *)field);
    case MOD_KEY_COLOR:
        return mod_read_color(value, 3, (float *)field);
    case MOD_KEY_COLORS:
        return read_colors(value, (ModColors *)field);
    case MOD_KEY_BOOL:
        k = mod_bool(value);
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
    case MOD_KEY_FILES:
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
        if ((key->flags & MOD_KEY_HIDE) != 0 && mod_name_equal(value, MOD_NONE))
            value = MOD_NONE;
        else if (!file_ok(key, value))
            return 0;
        break;
    case MOD_KEY_NAME:
        if (strlen(value) >= key->size || !mod_ref_ok(value))
            return 0;
        break;
    case MOD_KEY_CHANGE:
        return read_change(key, field, name, part, value, why, why_size);
    case MOD_KEY_CUSTOM:
        return key->read(field, name, part, value, why, why_size);
    }
    strcpy((char *)field, value);
    return 1;
}

/* The thing of a list with the name "part". A new name makes a new thing. Return NULL with a text in "why" for a wrong name or a full list. */
static void *list_thing(const ModList *list, char *group, const char *family, const char *name, const char *part, char *why, size_t why_size)
{
    int *count = (int *)(void *)(group + list->count), i;
    char *thing = group + list->first;
    char expected[96];

    if (!mod_word_ok(part, MOD_WORD_SIZE)) {
        snprintf(expected, sizeof expected, "%s with letters, digits and _ (max %d)", family, MOD_WORD_SIZE - 1);
        message_invalid(why, why_size, "key", name, expected);
        return NULL;
    }
    for (i = 0; i < *count; i++, thing += list->step)
        if (mod_name_equal(thing, part))
            return thing;
    if (*count >= list->max) {
        snprintf(why, why_size, "too many %s (max %d)", list->what, list->max);
        return NULL;
    }
    ++*count;
    memset(thing, 0, list->step);
    strcpy(thing, part);
    if (list->start != NULL)
        list->start(thing);
    return thing;
}

int mod_key_read(const ModKey *key, void *group, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    char expected[MESSAGE_SIZE];

    why[0] = 0;
    if (key->list != NULL) {
        group = list_thing(key->list, group, key->name, name, part, why, why_size);
        if (group == NULL)
            return 0;
    }
    if (read_value(key, (char *)group + key->offset, name, part, value, why, why_size))
        return 1;
    if (why[0] == 0) {
        mod_key_expected(key, expected, sizeof expected);
        message_value(why, why_size, name, value, expected);
    }
    return 0;
}

const ModKey *mod_key_open(const ModKey *key, ModKey *room)
{
    if (key->kind == MOD_KEY_CHANGE) {
        *room = *key;
        room->flags |= MOD_KEY_OPEN;
        return room;
    }
    if ((key->flags & MOD_KEY_PLAY) == 0)
        return key;
    *room = *key;
    room->max = MOD_NUMBER_MAX;
    if (key->min < 0.0)
        room->min = -MOD_NUMBER_MAX;
    return room;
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
    if (unit == MOD_UNIT_TIME && value >= MOD_TICKS_DAY) {
        snprintf(out, size, "%.10gd", value / MOD_TICKS_DAY);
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
    const char *what = key->target == MOD_TARGET_EFFECT ? "effect or sound" : mod_target_name(key->target);
    size_t used = 0;

    switch (key->kind) {
    case MOD_KEY_RANGE:
    case MOD_KEY_CURVE:
        mod_key_expected(&(const ModKey){.kind = MOD_KEY_NUMBER, .unit = key->unit, .min = key->min, .max = key->max}, out, size);
        used = strlen(out);
        if (key->kind == MOD_KEY_RANGE)
            snprintf(out + used, size - used, ", or low..high");
        else
            snprintf(out + used, size - used, ", low..high, or 2 to %d of them with > between them", MOD_CURVE_MAX);
        break;
    case MOD_KEY_COLOR:
        snprintf(out, size, MOD_COLOR_EXPECTED);
        break;
    case MOD_KEY_COLORS:
        snprintf(out, size, MOD_COLOR_EXPECTED ", or 2 to %d of them with > between them", MOD_CURVE_MAX);
        break;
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
    case MOD_KEY_BOOL:
        snprintf(out, size, MESSAGE_EXPECT_BOOL);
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
        if ((key->flags & MOD_KEY_HIDE) != 0) {
            used = strlen(out);
            snprintf(out + used, size - used, ", or none");
        }
        break;
    case MOD_KEY_POINT:
        snprintf(out, size, "%s", key->expected != NULL ? key->expected : "the name of a point");
        break;
    case MOD_KEY_FILE:
    case MOD_KEY_FILES:
        if ((key->flags & MOD_KEY_RECORD) != 0)
            used = (size_t)snprintf(out, size, "%s %s name or ", strchr("aeiou", what[0]) != NULL ? "an" : "a", what);
        used += (size_t)snprintf(out + used, size - used, "%s", MESSAGE_EXPECT_FILE);
        if ((key->flags & MOD_KEY_GAME) != 0)
            used += (size_t)snprintf(out + used, size - used, " or %sname", MOD_GAME_PREFIX);
        if (key->kind == MOD_KEY_FILES)
            used += (size_t)snprintf(out + used, size - used, ", or 2 to %d of them with commas between them", (int)key->max);
        if ((key->flags & MOD_KEY_HIDE) != 0)
            snprintf(out + used, size - used, ", or none");
        break;
    case MOD_KEY_NAME:
        snprintf(out, size, key->target == MOD_TARGET_STATUS ? "%s name, mod:name or none" : "%s name, mod:name, overrosa:name or none", what);
        break;
    case MOD_KEY_NAMES:
        if (key->words != NULL)
            snprintf(out, size, "1 to %d %s names or %s with commas between them, or none", (int)key->max, what, key->words[0]);
        else
            snprintf(out, size, "1 to %d %s names with commas between them%s, or none", (int)key->max, what,
                     (key->flags & MOD_KEY_WEIGHT) != 0 ? ", each with a weight such as name*3 or with no weight" : "");
        break;
    case MOD_KEY_CHANGE:
    case MOD_KEY_CUSTOM:
        snprintf(out, size, "%s", key->expected != NULL ? key->expected : "another value");
        break;
    }
}

const char *mod_key_kind_name(ModKeyKind kind)
{
    static const char *const names[] = {"number", "whole number", "time", "3 numbers", "range", "curve", "color", "colors",
                                        "true, false", "choice", "words", "text", "point", "file", "files", "name", "names", "change", "own form"};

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
    /* <event>_effect does not take attachment.fire_effect: a dot belongs to the family. */
    if (before == 0 && strchr(part, '.') != NULL)
        return 0;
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
