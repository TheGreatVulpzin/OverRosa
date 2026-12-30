/* The needs and the options of a mod. See mod_package.h. */
#include "mod_package.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"
#include "mod_lines.h"
#include "mod_parts.h"

#define OPTION_PREFIX "option."
#define EXPECT_NEEDS "1 to 8 mods with commas between them, for example demo.guns 1.2"

static const char *const kind_words[] = {"bool", "int", "number", "text", "choice", NULL};

/* The keys at the top of mod.ini. mod_manifest.c reads the first ones. min_api is the key of an older format, and the tools of SubVulpes still
 * ask for it, so it gives no note. */
static const char *const top_keys[] = {"id",   "name",     "version", "format",    "required", "description",  "author",     "license", "homepage",
                                       "tags", "requires", "optional", "conflicts", "after",    "capabilities", "script_api", "min_api",
                                       MOD_UNSAFE_KEY, MOD_LIBRARY_KEY};

typedef struct Reading {
    ModPackage *out;
    ModOption *option; /* the option that is open, or NULL */
    int line, option_line;
    int has_default, in_section;
    char section[MOD_NAME_SIZE];
    char seen[256]; /* the keys of the section that is open, as ",a,b," */
} Reading;

static void tell_line(const Reading *r, char *out, int line, const char *text)
{
    if (out[0] == 0)
        message_line(out, MESSAGE_SIZE, line, r->section, text);
}

static void wrong(const Reading *r, const char *text)
{
    tell_line(r, r->out->wrong, r->line, text);
}

static void wrong_value(const Reading *r, const char *key, const char *value, const char *expected)
{
    char why[MESSAGE_SIZE];

    message_value(why, sizeof why, key, value, expected);
    wrong(r, why);
}

int mod_id_ok(const char *id)
{
    const size_t length = strlen(id);
    size_t i;

    if (length == 0 || length >= MOD_ID_SIZE || !sr_name_ok(id))
        return 0;
    for (i = 0; i < length; i++)
        if (!((id[i] >= 'a' && id[i] <= 'z') || (id[i] >= '0' && id[i] <= '9') || (i > 0 && (id[i] == '.' || id[i] == '_' || id[i] == '-'))))
            return 0;
    return 1;
}

/* A lowest version has digits and dots only. */
static int lowest_ok(const char *text)
{
    const size_t length = strlen(text);
    size_t i;

    if (length == 0 || length >= MOD_VERSION_SIZE || text[0] == '.' || text[length - 1] == '.')
        return 0;
    for (i = 0; i < length; i++)
        if (!(text[i] >= '0' && text[i] <= '9') && !(text[i] == '.' && text[i + 1] != '.'))
            return 0;
    return 1;
}

static int is_digit(char c)
{
    return c >= '0' && c <= '9';
}

/* The groups of digits at the start of a version. Return how many there are. */
static int version_groups(const char *text, unsigned long groups[8])
{
    int count = 0;

    memset(groups, 0, 8 * sizeof groups[0]);
    while (count < 8 && is_digit(*text)) {
        unsigned long number = 0;

        for (; is_digit(*text); text++)
            if (number < 100000000ul)
                number = number * 10 + (unsigned long)(*text - '0');
        groups[count++] = number;
        if (*text != '.' || !is_digit(text[1]))
            break;
        text++;
    }
    return count;
}

int mod_version_at_least(const char *have, const char *want)
{
    unsigned long a[8], b[8];
    int i;

    if (version_groups(have, a) == 0)
        return 0;
    version_groups(want, b);
    for (i = 0; i < 8; i++)
        if (a[i] != b[i])
            return a[i] > b[i];
    return 1;
}

/* ---- the needs ---- */

/* Read "<id> <version>, <id>". "versions" is 0 for a list that has ids only. */
static void read_needs(const Reading *r, const char *key, const char *value, ModNeeds *needs, int versions)
{
    const char *at = value;
    const size_t length = strlen(value);
    char one[MOD_REF_SIZE];

    needs->count = 0;
    if (length == 0 || value[length - 1] == ',') {
        wrong_value(r, key, value, EXPECT_NEEDS);
        return;
    }
    while (mod_list_next(&at, one, sizeof one)) {
        char *version = strpbrk(one, " \t");
        ModNeed *need = &needs->items[needs->count];
        int i;

        if (version != NULL) {
            *version++ = 0;
            version += strspn(version, " \t");
        }
        if (!mod_id_ok(one) || (version != NULL && (!versions || !lowest_ok(version))) || needs->count >= MOD_NEEDS_MAX) {
            wrong_value(r, key, value, versions ? EXPECT_NEEDS : "1 to 8 mod ids with commas between them");
            return;
        }
        for (i = 0; i < needs->count; i++)
            if (strcmp(needs->items[i].id, one) == 0) {
                wrong_value(r, key, one, "each mod one time");
                return;
            }
        strcpy(need->id, one);
        snprintf(need->version, sizeof need->version, "%s", version != NULL ? version : "");
        needs->count++;
    }
}

/* ---- the options ---- */

/* An option of a setting of SubVulpes starts with a letter, and it has small letters, digits and _. */
static int option_name_ok(const char *name)
{
    size_t i;

    if (!mod_word_ok(name, MOD_OPTION_NAME_SIZE) || !(name[0] >= 'a' && name[0] <= 'z'))
        return 0;
    for (i = 0; name[i] != 0; i++)
        if (name[i] >= 'A' && name[i] <= 'Z')
            return 0;
    return 1;
}

/* A value of a text goes into an ini file of the server. A quote or a semicolon would change there. */
static int plain_text(const char *text, size_t size, int may_be_empty)
{
    size_t i;

    if (strlen(text) >= size || (text[0] == 0 && !may_be_empty))
        return 0;
    for (i = 0; text[i] != 0; i++)
        if ((unsigned char)text[i] < 32 || (unsigned char)text[i] > 126 || text[i] == '"' || text[i] == ';')
            return 0;
    return 1;
}

/* A number with an optional minus and at most one point. An exponent, "inf" and "0x10" are no numbers here. */
static int plain_number(const char *text, int whole, double *out)
{
    const char *at = text + (*text == '-');
    int digits = 0, points = 0;

    for (; *at != 0; at++) {
        if (is_digit(*at))
            digits++;
        else if (*at == '.' && !whole)
            points++;
        else
            return 0;
    }
    if (digits == 0 || points > 1 || strlen(text) >= MOD_OPTION_VALUE_SIZE)
        return 0;
    *out = strtod(text, NULL);
    return isfinite(*out) && (!whole || fabs(*out) <= 2147483647.0);
}

int mod_option_set(ModOption *option, const char *key, const char *value, char *why, size_t why_size)
{
    char expected[MESSAGE_SIZE];
    double number;
    int i, good = 0;

    switch (option->kind) {
    case MOD_OPTION_BOOL:
        good = mod_yes_no(value) >= 0;
        snprintf(expected, sizeof expected, MESSAGE_EXPECT_YES_NO);
        break;
    case MOD_OPTION_INT:
    case MOD_OPTION_NUMBER: {
        const int whole = option->kind == MOD_OPTION_INT;
        const char *what = whole ? "a whole number" : "a number";

        good = plain_number(value, whole, &number) && (!option->has_min || number >= option->min) && (!option->has_max || number <= option->max);
        if (option->has_min && option->has_max)
            message_range(expected, sizeof expected, option->min, option->max, whole);
        else if (option->has_min)
            snprintf(expected, sizeof expected, "%s, at least %.10g", what, option->min);
        else if (option->has_max)
            snprintf(expected, sizeof expected, "%s, at most %.10g", what, option->max);
        else
            snprintf(expected, sizeof expected, "%s", what);
        break;
    }
    case MOD_OPTION_TEXT:
        good = plain_text(value, MOD_OPTION_VALUE_SIZE, 1);
        snprintf(expected, sizeof expected, "at most %d printable ASCII characters with no quote and no semicolon", MOD_OPTION_VALUE_SIZE - 1);
        break;
    default: {
        const char *names[MOD_OPTION_CHOICES_MAX];

        for (i = 0; i < option->choice_count; i++) {
            names[i] = option->choices[i];
            good = good || strcmp(names[i], value) == 0;
        }
        message_list(expected, sizeof expected, names, option->choice_count);
        break;
    }
    }
    if (!good) {
        message_value(why, why_size, key, value, expected);
        return 0;
    }
    snprintf(option->value, sizeof option->value, "%s", value);
    return 1;
}

static void read_choices(const Reading *r, const char *value)
{
    static const char expected[] = "2 to 8 names of small letters, digits, _ and - with commas between them";
    ModOption *o = r->option;
    const char *at = value;
    char one[MOD_REF_SIZE];
    size_t i;

    o->choice_count = 0;
    while (mod_list_next(&at, one, sizeof one)) {
        int good = one[0] != 0 && strlen(one) < MOD_OPTION_CHOICE_SIZE && o->choice_count < MOD_OPTION_CHOICES_MAX;

        for (i = 0; one[i] != 0; i++)
            good = good && ((one[i] >= 'a' && one[i] <= 'z') || is_digit(one[i]) || one[i] == '_' || one[i] == '-');
        if (!good) {
            wrong_value(r, "choices", value, expected);
            return;
        }
        strcpy(o->choices[o->choice_count++], one);
    }
    if (o->choice_count < 2)
        wrong_value(r, "choices", value, expected);
}

static void read_limit(const Reading *r, const char *key, const char *value, int *has, double *limit)
{
    *has = plain_number(value, 0, limit);
    if (!*has)
        wrong_value(r, key, value, "a number");
}

static void unknown_key(const Reading *r, char *out, const char *name, const char *const *known, int count)
{
    char why[MESSAGE_SIZE];
    MessageMatch match;
    int i;

    message_match_start(&match, name);
    for (i = 0; i < count; i++)
        message_match_add(&match, known[i]);
    message_name(why, sizeof why, "unknown key", name, &match);
    tell_line(r, out, r->line, why);
}

static void read_option_key(Reading *r, const char *key, const char *value)
{
    static const char *const known[] = {"title", "description", "kind", "default", "min", "max", "choices", "side"};
    ModOption *o = r->option;
    int i;

    if (strcmp(key, "title") == 0) {
        if (plain_text(value, sizeof o->title, 0))
            strcpy(o->title, value);
        else
            wrong_value(r, key, value, "1 to 63 printable ASCII characters with no quote and no semicolon");
    } else if (strcmp(key, "description") == 0) {
        if (plain_text(value, sizeof o->description, 1))
            strcpy(o->description, value);
        else
            wrong_value(r, key, value, "at most 127 printable ASCII characters with no quote and no semicolon");
    } else if (strcmp(key, "kind") == 0) {
        for (i = 0; kind_words[i] != NULL && strcmp(kind_words[i], value) != 0; i++)
            ;
        if (kind_words[i] != NULL)
            o->kind = i;
        else
            wrong_value(r, key, value, "bool, int, number, text or choice");
    } else if (strcmp(key, "default") == 0) {
        /* The check waits for the kind and the limits, which can come after this line. */
        r->has_default = 1;
        if (strlen(value) < sizeof o->value)
            strcpy(o->value, value);
        else
            wrong_value(r, key, value, "at most 63 characters");
    } else if (strcmp(key, "min") == 0) {
        read_limit(r, key, value, &o->has_min, &o->min);
    } else if (strcmp(key, "max") == 0) {
        read_limit(r, key, value, &o->has_max, &o->max);
    } else if (strcmp(key, "choices") == 0) {
        read_choices(r, value);
    } else if (strcmp(key, "side") == 0) {
        o->player = strcmp(value, "player") == 0;
        if (!o->player && strcmp(value, "server") != 0)
            wrong_value(r, key, value, "server or player");
    } else {
        unknown_key(r, r->out->wrong, key, known, MOD_COUNT(known));
    }
}

/* The rules between the keys of an option. */
static void finish_option(Reading *r)
{
    ModOption *o = r->option;
    char value[MOD_OPTION_VALUE_SIZE], why[MESSAGE_SIZE];
    const int number = o != NULL && (o->kind == MOD_OPTION_INT || o->kind == MOD_OPTION_NUMBER);
    const char *missing;

    if (o == NULL)
        return;
    r->option = NULL;
    r->line = r->option_line;
    missing = o->title[0] == 0 ? "title" : o->kind < 0 ? "kind" : !r->has_default ? "default" : o->kind == MOD_OPTION_CHOICE && o->choice_count == 0 ? "choices" : NULL;
    if (missing != NULL) {
        message_name(why, sizeof why, "missing key", missing, NULL);
        wrong(r, why);
        return;
    }
    if (!number && (o->has_min || o->has_max)) {
        wrong(r, o->has_min ? "min: requires kind=int or kind=number" : "max: requires kind=int or kind=number");
        return;
    }
    if (o->kind != MOD_OPTION_CHOICE && o->choice_count > 0) {
        wrong(r, "choices: requires kind=choice");
        return;
    }
    if (o->has_min && o->has_max && o->min > o->max) {
        wrong(r, "min: must not be above max");
        return;
    }
    strcpy(value, o->value);
    if (!mod_option_set(o, "default", value, why, sizeof why))
        wrong(r, why);
    strcpy(o->default_value, o->value);
}

static void read_section(Reading *r, const ModLine *line)
{
    const size_t n = strlen(line->text), skip = strlen(OPTION_PREFIX);
    char name[MOD_LINE_MAX + 2], why[MESSAGE_SIZE];

    finish_option(r);
    r->line = r->option_line = line->number;
    r->in_section = 1;
    r->has_default = 0;
    r->section[0] = 0;
    strcpy(r->seen, ",");
    if (line->problem || n < 3 || line->text[n - 1] != ']') {
        message_invalid(why, sizeof why, "section header", line->text, "[option.<name>]");
        wrong(r, why);
        return;
    }
    memcpy(name, line->text + 1, n - 2);
    name[n - 2] = 0;
    if (strncmp(name, OPTION_PREFIX, skip) != 0 || !option_name_ok(name + skip)) {
        message_invalid(why, sizeof why, "section name", name, "option.<name> with small letters, digits and _");
        wrong(r, why);
        return;
    }
    snprintf(r->section, sizeof r->section, "%s", name);
    if (mod_option_find(r->out, name + skip) != NULL) {
        wrong(r, "duplicate section name");
        return;
    }
    if (r->out->option_count >= MOD_OPTIONS_MAX) {
        wrong(r, "too many options (max 32)");
        return;
    }
    r->option = &r->out->options[r->out->option_count++];
    memset(r->option, 0, sizeof *r->option);
    strcpy(r->option->name, name + skip);
    r->option->kind = -1;
}

/* Remember a key of the section that is open. Return 0 when it is there already. */
static int first_time(Reading *r, const char *key)
{
    char wanted[MOD_NAME_SIZE + 2];
    const size_t used = strlen(r->seen);

    snprintf(wanted, sizeof wanted, ",%.*s,", MOD_NAME_SIZE - 1, key);
    if (strstr(r->seen, wanted) != NULL)
        return 0;
    if (used + strlen(wanted) < sizeof r->seen)
        strcpy(r->seen + used, wanted + 1);
    return 1;
}

static void read_top_key(Reading *r, const char *key, const char *value)
{
    ModPackage *out = r->out;

    if (strcmp(key, "id") == 0) {
        snprintf(out->id, sizeof out->id, "%s", value);
        if (!mod_id_ok(value)) {
            char why[MESSAGE_SIZE];

            message_value(why, sizeof why, key, value, "1 to 47 small letters, digits, _, - and . for the Workshop");
            tell_line(r, out->note, r->line, why);
        }
    } else if (strcmp(key, "version") == 0) {
        snprintf(out->version, sizeof out->version, "%s", value);
    } else if (strcmp(key, "requires") == 0) {
        read_needs(r, key, value, &out->requires, 1);
    } else if (strcmp(key, "optional") == 0) {
        read_needs(r, key, value, &out->optional, 1);
    } else if (strcmp(key, "after") == 0) {
        read_needs(r, key, value, &out->after, 0);
    } else if (strcmp(key, "conflicts") == 0) {
        read_needs(r, key, value, &out->conflicts, 0);
    } else if (strcmp(key, MOD_UNSAFE_KEY) == 0) {
        out->unsafe_limits = mod_yes_no(value) == 1;
        if (mod_yes_no(value) < 0)
            wrong_value(r, key, value, MESSAGE_EXPECT_YES_NO);
    } else if (strcmp(key, MOD_LIBRARY_KEY) == 0) {
        out->library = mod_yes_no(value) == 1;
        if (mod_yes_no(value) < 0)
            wrong_value(r, key, value, MESSAGE_EXPECT_YES_NO);
    } else {
        int i;

        for (i = 0; i < MOD_COUNT(top_keys); i++)
            if (strcmp(top_keys[i], key) == 0)
                return;
        unknown_key(r, out->note, key, top_keys, MOD_COUNT(top_keys));
    }
}

static int has_need(const ModNeeds *needs, const char *id)
{
    int i;

    for (i = 0; i < needs->count; i++)
        if (mod_name_equal(needs->items[i].id, id))
            return 1;
    return 0;
}

int mod_package_read(const char *text, size_t length, ModPackage *out)
{
    ModLines lines = {0};
    ModLine line;
    Reading r = {0};

    memset(out, 0, sizeof *out);
    r.out = out;
    strcpy(r.seen, ",");
    lines.text = text;
    lines.length = length;
    while (mod_line_next(&lines, &line)) {
        char *value;

        r.line = line.number;
        if (mod_line_is_header(&line)) {
            read_section(&r, &line);
            continue;
        }
        if (line.problem) {
            wrong(&r, line.problem == 1 ? "line too long" : "line contains a null byte");
            continue;
        }
        if (mod_line_is_comment(line.text) || (r.in_section && r.option == NULL))
            continue;
        value = mod_line_split(line.text);
        if (value == NULL)
            continue;
        if (!first_time(&r, line.text)) {
            char why[MESSAGE_SIZE];

            message_name(why, sizeof why, "duplicate key", line.text, NULL);
            wrong(&r, why);
        } else if (r.option != NULL) {
            read_option_key(&r, line.text, value);
        } else {
            read_top_key(&r, line.text, value);
        }
    }
    finish_option(&r);
    r.section[0] = 0;
    if (out->id[0] != 0 && (has_need(&out->requires, out->id) || has_need(&out->optional, out->id) || has_need(&out->after, out->id) ||
                            has_need(&out->conflicts, out->id)) &&
        out->wrong[0] == 0)
        snprintf(out->wrong, sizeof out->wrong, ": a mod cannot name itself");
    return out->wrong[0] == 0;
}

const ModOption *mod_option_find(const ModPackage *package, const char *name)
{
    int i;

    for (i = 0; i < package->option_count; i++)
        if (strcmp(package->options[i].name, name) == 0)
            return &package->options[i];
    return NULL;
}

/* ---- the order ---- */

/* MOD_USED: a mod in the order that is no library, or that another mod of the order needs. */
enum { MOD_WAITS, MOD_PLACED, MOD_USED, MOD_LEFT_OUT };

typedef struct Order {
    const ModPackage *const *packages;
    int count;
    int *state; /* of each mod */
    ModPackageTell tell;
    void *user;
} Order;

static int find_package(const Order *o, const char *id)
{
    int i;

    for (i = 0; i < o->count; i++)
        if (mod_name_equal(o->packages[i]->id, id))
            return i;
    return -1;
}

static void leave_out(const Order *o, int number, const char *text)
{
    o->state[number] = MOD_LEFT_OUT;
    if (o->tell != NULL)
        o->tell(o->user, number, text);
}

/* Check one list of needs. Return 1 when the mod must stay out. "must" is 0 for a list that a missing mod does not break. */
static int need_fails(const Order *o, int number, const char *key, const ModNeeds *needs, int must)
{
    char why[MESSAGE_SIZE];
    int i;

    for (i = 0; i < needs->count; i++) {
        const ModNeed *need = &needs->items[i];
        const int other = find_package(o, need->id);

        if (other < 0 || o->state[other] == MOD_LEFT_OUT) {
            if (!must)
                continue;
            snprintf(why, sizeof why, "%s: mod \"%s%s%s\" not found", key, need->id, need->version[0] != 0 ? " " : "", need->version);
        } else if (need->version[0] != 0 && !mod_version_at_least(o->packages[other]->version, need->version)) {
            char shown[MESSAGE_SHOWN_SIZE];

            snprintf(why, sizeof why, "%s: mod \"%s\" has version %s, expected %s or later", key, need->id,
                     message_shown(shown, o->packages[other]->version), need->version);
        } else {
            continue;
        }
        leave_out(o, number, why);
        return 1;
    }
    return 0;
}

/* The later mod of a pair stays out, so the result does not depend on which of the two names the other. */
static void check_conflicts(const Order *o)
{
    int i, k;

    for (i = 0; i < o->count; i++) {
        const ModNeeds *list = &o->packages[i]->conflicts;

        for (k = 0; k < list->count && o->state[i] != MOD_LEFT_OUT; k++) {
            const int other = find_package(o, list->items[k].id);
            char why[MESSAGE_SIZE];

            if (other < 0 || other == i || o->state[other] == MOD_LEFT_OUT)
                continue;
            snprintf(why, sizeof why, "conflicts: cannot be used with mod \"%s\"", o->packages[other > i ? i : other]->id);
            leave_out(o, other > i ? other : i, why);
        }
    }
}

static int waits_for(const Order *o, const ModNeeds *needs)
{
    int i;

    for (i = 0; i < needs->count; i++) {
        const int other = find_package(o, needs->items[i].id);

        if (other >= 0 && o->state[other] == MOD_WAITS)
            return 1;
    }
    return 0;
}

/* Mark the mods of a list of needs. Return 1 when a mark is new. */
static int mark_needs(const Order *o, const ModNeeds *needs)
{
    int i, marked = 0;

    for (i = 0; i < needs->count; i++) {
        const int other = find_package(o, needs->items[i].id);

        if (other >= 0 && o->state[other] == MOD_PLACED) {
            o->state[other] = MOD_USED;
            marked = 1;
        }
    }
    return marked;
}

/* Take the libraries that no mod needs out of the order. A library can need another one. Return the new count. */
static int drop_libraries(const Order *o, int *order, int used)
{
    int i, kept = 0, changed = 1;

    for (i = 0; i < used; i++)
        if (!o->packages[order[i]]->library)
            o->state[order[i]] = MOD_USED;
    while (changed) {
        changed = 0;
        for (i = 0; i < used; i++)
            if (o->state[order[i]] == MOD_USED)
                changed |= mark_needs(o, &o->packages[order[i]]->requires) | mark_needs(o, &o->packages[order[i]]->optional);
    }
    for (i = 0; i < used; i++)
        if (o->state[order[i]] == MOD_USED)
            order[kept++] = order[i];
    return kept;
}

int mod_package_order(const ModPackage *const *packages, int count, int *order, ModPackageTell tell, void *user)
{
    Order o = {0};
    int i, used = 0, changed = 1, soft = 1;

    o.packages = packages;
    o.count = count;
    o.tell = tell;
    o.user = user;
    o.state = calloc((size_t)count + 1, sizeof *o.state);
    if (o.state == NULL)
        return -1;
    check_conflicts(&o);
    /* A mod that goes away can take another one with it. */
    while (changed) {
        changed = 0;
        for (i = 0; i < count; i++)
            if (o.state[i] != MOD_LEFT_OUT &&
                (need_fails(&o, i, "requires", &packages[i]->requires, 1) || need_fails(&o, i, "optional", &packages[i]->optional, 0)))
                changed = 1;
    }
    for (;;) {
        int waiting = 0;

        for (i = 0; i < count; i++) {
            if (o.state[i] != MOD_WAITS)
                continue;
            waiting = 1;
            if (!waits_for(&o, &packages[i]->requires) &&
                !(soft && (waits_for(&o, &packages[i]->optional) || waits_for(&o, &packages[i]->after))))
                break;
        }
        if (!waiting)
            break;
        if (i < count) {
            o.state[i] = MOD_PLACED;
            order[used++] = i;
            soft = 1;
        } else if (soft) {
            /* A circle through "optional" or "after" is only a wish for the order. */
            soft = 0;
        } else {
            for (i = 0; i < count; i++)
                if (o.state[i] == MOD_WAITS)
                    leave_out(&o, i, "requires: circular dependency");
        }
    }
    used = drop_libraries(&o, order, used);
    free(o.state);
    return used;
}
