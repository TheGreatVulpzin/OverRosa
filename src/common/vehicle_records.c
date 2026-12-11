/* The reader of the vehicle records. See vehicle_records.h and docs/modular.md (S4). */
#include "vehicle_records.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"
#include "item_records.h"

const char *const vehicle_base_names[VEHICLE_BASES] = {"town", "town2", "metro", "limo", "turbo", "turbo_s", "beamer", "van", "minivan", "truck"};

/* The size of the body of each base: width, height and length in meters. The key "size" gives a scale from them. A test compares
 * these numbers with the particles of the game. */
const float vehicle_base_size[VEHICLE_BASES][3] = {
    {2.0f, 0.875f, 5.6875f}, {2.0f, 0.875f, 5.6875f}, {2.0f, 0.875f, 4.59375f}, {2.0f, 0.875f, 7.4375f}, {2.0f, 0.765625f, 4.59375f},
    {2.0f, 0.765625f, 4.59375f}, {2.0f, 0.7875f, 4.5f}, {2.25f, 1.25f, 5.25f}, {2.0f, 0.9f, 4.75f}, {2.25f, 2.375f, 4.5f}};

#define SCALE_MIN 0.5
#define SCALE_MAX 2.0

typedef enum KeyType { KEY_FLOAT, KEY_INT, KEY_BOOL, KEY_VEC3, KEY_TITLE, KEY_BASE, KEY_NAME } KeyType;

typedef struct Key {
    const char *name;
    KeyType type;
    size_t offset;
    double min, max;
    int server;
    int required;
} Key;

#define FIELD(f) offsetof(VehicleRecord, f)

/* The limits keep the car inside what the physics of the game handles: a scale of 0.5 to 2 and a mass of 100 kg to 20 t. */
static const Key keys[] = {
    {"base", KEY_BASE, FIELD(base), 0, 0, 0, 1},
    {"title", KEY_TITLE, FIELD(title), 0, 0, 0, 0},
    {"mass", KEY_FLOAT, FIELD(mass), 100.0, 20000.0, 0, 0},
    {"power", KEY_FLOAT, FIELD(power), 0.1, 4.0, 0, 0},
    {"scale", KEY_VEC3, FIELD(scale), SCALE_MIN, SCALE_MAX, 0, 0},
    {"size", KEY_VEC3, FIELD(size), 0.25, 16.0, 0, 0},
    {"wheel_mass", KEY_FLOAT, FIELD(wheel_mass), 4.0, 200.0, 0, 0},
    {"wheel_radius", KEY_FLOAT, FIELD(wheel_radius), 0.2, 1.0, 0, 0},
    {"cabin", KEY_INT, FIELD(cabin), 1, VEHICLE_CABINS, 0, 0},
    {"body", KEY_INT, FIELD(body), 1, VEHICLE_BODIES, 0, 0},
    {"model", KEY_NAME, FIELD(model), 0, 0, 0, 0},
    {"texture", KEY_NAME, FIELD(texture), 0, 0, 0, 0},
    {"wheel_model", KEY_NAME, FIELD(wheel_model), 0, 0, 0, 0},
    {"wheel_texture", KEY_NAME, FIELD(wheel_texture), 0, 0, 0, 0},
    {"price", KEY_INT, FIELD(price), 1, 10000000, 1, 0},
    {"shop", KEY_BOOL, FIELD(shop), 0, 1, 1, 0},
    {"traffic", KEY_BOOL, FIELD(traffic), 0, 1, 1, 0},
};

enum { KEY_COUNT = (int)(sizeof keys / sizeof keys[0]) };

typedef struct Reader {
    VehicleParse *parse;
    VehicleRecord cur;
    char section[VEHICLE_RECORD_NAME_SIZE];
    int open, bad, line, key_line;
    unsigned long seen;
    int added;
} Reader;

static void issue(VehicleParse *parse, int line, const char *section, const char *text)
{
    VehicleIssue *it;

    if (parse->issues == NULL || parse->issue_count >= parse->max_issues)
        return;
    it = &parse->issues[parse->issue_count++];
    it->line = line;
    snprintf(it->section, sizeof it->section, "%s", section);
    snprintf(it->text, sizeof it->text, "%s", text);
}

static int equal_no_case(const char *a, const char *b)
{
    for (;; a++, b++) {
        unsigned char x = (unsigned char)*a, y = (unsigned char)*b;

        if (x >= 'A' && x <= 'Z')
            x = (unsigned char)(x + 32);
        if (y >= 'A' && y <= 'Z')
            y = (unsigned char)(y + 32);
        if (x != y)
            return 0;
        if (x == 0)
            return 1;
    }
}

/* A name of a section: it passes the file name rule of the game and has no space or colon. */
static int name_ok(const char *name)
{
    return sr_name_ok(name) && strchr(name, ' ') == NULL && strchr(name, ':') == NULL;
}

static void reset_record(Reader *r)
{
    int axis;

    memset(&r->cur, 0, sizeof r->cur);
    for (axis = 0; axis < 3; axis++)
        r->cur.scale[axis] = 1.0f;
    r->seen = 0;
    r->bad = 0;
}

int vehicle_record_scale(const VehicleRecord *record, float scale[3])
{
    int axis;

    for (axis = 0; axis < 3; axis++) {
        float v = record->size[axis] > 0.0f ? record->size[axis] / vehicle_base_size[record->base][axis] : record->scale[axis];

        if (!(v >= SCALE_MIN && v <= SCALE_MAX))
            return 0;
        scale[axis] = v;
    }
    return 1;
}

/* A rule between keys: the text of the problem, or NULL. The keys "key_bit" are the bits of r->seen in the order of the table. */
static const char *record_problem(const Reader *r)
{
    float scale[3];
    int k, size_bit = -1, scale_bit = -1, cabin_bit = -1, body_bit = -1;

    for (k = 0; k < KEY_COUNT; k++) {
        if (strcmp(keys[k].name, "size") == 0)
            size_bit = k;
        else if (strcmp(keys[k].name, "scale") == 0)
            scale_bit = k;
        else if (strcmp(keys[k].name, "cabin") == 0)
            cabin_bit = k;
        else if (strcmp(keys[k].name, "body") == 0)
            body_bit = k;
    }
    if ((r->seen & (1ul << size_bit)) && (r->seen & (1ul << scale_bit)))
        return "the keys size and scale are both there";
    if (r->cur.base >= VEHICLE_BASE_CARS && ((r->seen & (1ul << cabin_bit)) || (r->seen & (1ul << body_bit))))
        return "cabin and body need a base car, not a van";
    if (!vehicle_record_scale(&r->cur, scale))
        return "the size is out of the range of the base car";
    return NULL;
}

static void finish(Reader *r)
{
    VehicleParse *parse = r->parse;
    int k, i;

    if (!r->open)
        return;
    r->open = 0;
    if (r->bad)
        return;
    for (k = 0; k < KEY_COUNT; k++)
        if (keys[k].required && !(r->seen & (1ul << k))) {
            char text[VEHICLE_ISSUE_TEXT_SIZE];

            snprintf(text, sizeof text, "the key %s is missing", keys[k].name);
            issue(parse, r->line, r->section, text);
            return;
        }
    {
        const char *why = record_problem(r);

        if (why != NULL) {
            issue(parse, r->line, r->section, why);
            return;
        }
    }
    for (i = 0; i < parse->count; i++)
        if (equal_no_case(parse->records[i].name, r->section)) {
            issue(parse, r->line, r->section, "the name is in the file twice");
            return;
        }
    if (parse->count >= parse->max) {
        issue(parse, r->line, r->section, "too many records");
        return;
    }
    snprintf(r->cur.name, sizeof r->cur.name, "%s", r->section);
    if (r->cur.title[0] == 0)
        snprintf(r->cur.title, sizeof r->cur.title, "%.*s", VEHICLE_RECORD_TITLE_SIZE - 1, r->section);
    parse->records[parse->count++] = r->cur;
    r->added++;
}

static char *trim(char *s)
{
    char *end;

    while (*s == ' ' || *s == '\t')
        s++;
    end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r'))
        end--;
    *end = 0;
    return s;
}

static int read_number(const char *text, double min, double max, double *out)
{
    char *end;
    double v;

    if (*text == 0)
        return 0;
    v = strtod(text, &end);
    if (*end != 0 || !isfinite(v) || v < min || v > max)
        return 0;
    *out = v;
    return 1;
}

/* The title is plain text for the player: printable ASCII only. */
static int title_ok(const char *text)
{
    size_t i, n = strlen(text);

    if (n == 0 || n >= VEHICLE_RECORD_TITLE_SIZE)
        return 0;
    for (i = 0; i < n; i++)
        if ((unsigned char)text[i] < 32 || (unsigned char)text[i] > 126)
            return 0;
    return 1;
}

static void set_value(Reader *r, const Key *key, int index, char *value)
{
    char *base = (char *)&r->cur + key->offset;
    double v;

    switch (key->type) {
    case KEY_FLOAT:
        if (!read_number(value, key->min, key->max, &v))
            goto bad_value;
        *(float *)base = (float)v;
        break;
    case KEY_INT:
    case KEY_BOOL:
        if (!read_number(value, key->min, key->max, &v) || v != floor(v))
            goto bad_value;
        *(int *)base = (int)v;
        break;
    case KEY_VEC3: {
        char *part = value;
        int axis;

        for (axis = 0; axis < 3; axis++) {
            char *comma = strchr(part, ',');

            if ((comma == NULL) != (axis == 2))
                goto bad_value;
            if (comma != NULL)
                *comma = 0;
            if (!read_number(trim(part), key->min, key->max, &v))
                goto bad_value;
            ((float *)base)[axis] = (float)v;
            part = comma + 1;
        }
        break;
    }
    case KEY_NAME:
        if (strlen(value) >= VEHICLE_RECORD_NAME_SIZE || !name_ok(value))
            goto bad_value;
        strcpy(base, value);
        break;
    case KEY_TITLE:
        if (!title_ok(value))
            goto bad_value;
        strcpy(base, value);
        break;
    case KEY_BASE: {
        int b;

        for (b = 0; b < VEHICLE_BASES; b++)
            if (equal_no_case(vehicle_base_names[b], value))
                break;
        if (b == VEHICLE_BASES)
            goto bad_value;
        *(int *)base = b;
        break;
    }
    }
    r->seen |= 1ul << index;
    return;
bad_value: {
    char text[VEHICLE_ISSUE_TEXT_SIZE];

    snprintf(text, sizeof text, "the value of %s is wrong", key->name);
    issue(r->parse, r->key_line, r->section, text);
    r->bad = 1;
}
}

static void read_line(Reader *r, char *line, int number)
{
    VehicleParse *parse = r->parse;
    char *s = trim(line), *eq, *name, *value;
    int k;

    if (*s == 0 || *s == ';' || *s == '#')
        return;
    if (*s == '[') {
        size_t n = strlen(s);

        finish(r);
        r->open = 1;
        r->line = number;
        reset_record(r);
        r->section[0] = 0;
        if (s[n - 1] != ']' || n < 3 || n - 2 >= sizeof r->section) {
            r->bad = 1;
            issue(parse, number, "", "the header of a section is wrong");
            return;
        }
        s[n - 1] = 0;
        s++;
        if (!name_ok(s)) {
            r->bad = 1;
            issue(parse, number, "", "the name of a section is wrong");
            return;
        }
        strcpy(r->section, s);
        return;
    }
    if (!r->open) {
        issue(parse, number, "", "a key comes before the first section");
        return;
    }
    if (r->bad)
        return;
    eq = strchr(s, '=');
    if (eq == NULL) {
        r->bad = 1;
        issue(parse, number, r->section, "a line has no =");
        return;
    }
    *eq = 0;
    name = trim(s);
    value = trim(eq + 1);
    for (k = 0; k < KEY_COUNT; k++)
        if (equal_no_case(keys[k].name, name))
            break;
    if (k == KEY_COUNT) {
        r->bad = 1;
        issue(parse, number, r->section, "the key is unknown");
        return;
    }
    if (r->seen & (1ul << k)) {
        r->bad = 1;
        issue(parse, number, r->section, "the key comes twice");
        return;
    }
    if (parse->client && keys[k].server) {
        /* A client must not use a value of the server group. It checks the value and drops it. */
        double v;

        if (!read_number(value, keys[k].min, keys[k].max, &v)) {
            r->bad = 1;
            issue(parse, number, r->section, "the value is wrong");
            return;
        }
        r->seen |= 1ul << k;
        return;
    }
    r->key_line = number;
    set_value(r, &keys[k], k, value);
}

int vehicle_records_parse(VehicleParse *parse, const char *text, size_t length)
{
    Reader r;
    size_t pos = 0;
    int number = 0, sections = 0;
    char line[ITEM_LINE_MAX + 2];

    if (parse == NULL || text == NULL || length > ITEM_FILE_MAX_BYTES)
        return -1;
    memset(&r, 0, sizeof r);
    r.parse = parse;
    while (pos < length) {
        size_t start = pos, n;

        while (pos < length && text[pos] != '\n')
            pos++;
        n = pos - start;
        if (pos < length)
            pos++;
        number++;
        if (n > ITEM_LINE_MAX) {
            issue(parse, number, r.section, "a line is too long");
            r.bad = 1;
            continue;
        }
        memcpy(line, text + start, n);
        line[n] = 0;
        if (strlen(line) != n) {
            issue(parse, number, r.section, "a line has a zero byte");
            r.bad = 1;
            continue;
        }
        {
            const char *first = line;

            while (*first == ' ' || *first == '\t')
                first++;
            if (*first == '[' && ++sections > VEHICLE_FILE_MAX_SECTIONS) {
                issue(parse, number, "", "too many sections in a file");
                finish(&r);
                return r.added;
            }
        }
        read_line(&r, line, number);
    }
    finish(&r);
    return r.added;
}

const char *vehicle_records_check(const char *text, size_t length, char *why, size_t why_size)
{
    VehicleRecord *records = (VehicleRecord *)calloc(VEHICLE_FILE_MAX_SECTIONS, sizeof *records);
    VehicleIssue issues[4];
    VehicleParse parse;
    int added;

    if (records == NULL)
        return "no memory";
    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = VEHICLE_FILE_MAX_SECTIONS;
    parse.issues = issues;
    parse.max_issues = 4;
    added = vehicle_records_parse(&parse, text, length);
    free(records);
    if (added < 0)
        return "the file is too long";
    if (parse.issue_count > 0) {
        if (why != NULL && why_size > 0)
            snprintf(why, why_size, "line %d, %s: %s", issues[0].line, issues[0].section, issues[0].text);
        return "a section is wrong";
    }
    if (added == 0)
        return "the file has no section";
    return NULL;
}
