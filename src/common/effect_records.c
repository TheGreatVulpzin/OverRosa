/* The reader of the effect records. See effect_records.h. */
#include "effect_records.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"

typedef enum KeyType { KEY_FLOAT, KEY_INT, KEY_VEC3, KEY_NAME, KEY_REF, KEY_MODEL, KEY_POINT, KEY_WITH } KeyType;

typedef struct Key {
    const char *name;
    KeyType type;
    size_t offset;
    double min, max;
} Key;

#define FIELD(f) offsetof(EffectRecord, f)

/* The limits keep an effect inside what a screen and a speaker can take. A server chooses these numbers. */
static const Key keys[] = {
    {"sound", KEY_NAME, FIELD(sound), 0, 0},
    {"texture", KEY_NAME, FIELD(texture), 0, 0},
    {"model", KEY_MODEL, FIELD(model), 0, 0},
    {"volume", KEY_FLOAT, FIELD(volume), 0.0, 4.0},
    {"pitch", KEY_FLOAT, FIELD(pitch), 0.25, 4.0},
    {"pitch_spread", KEY_FLOAT, FIELD(pitch_spread), 0.0, 1.0},
    {"count", KEY_INT, FIELD(count), 1, EFFECT_COUNT_MAX},
    {"life", KEY_INT, FIELD(life), 1, EFFECT_LIFE_MAX},
    {"size", KEY_FLOAT, FIELD(size), 0.01, 16.0},
    {"end_size", KEY_FLOAT, FIELD(end_size), 0.0, 16.0},
    {"fade", KEY_INT, FIELD(fade), 0, 1},
    {"glow", KEY_INT, FIELD(glow), 0, 1},
    {"follow", KEY_INT, FIELD(follow), 0, 1},
    {"color", KEY_VEC3, FIELD(color), 0, 1.0},
    {"velocity", KEY_VEC3, FIELD(velocity), 0, 4.0},
    {"spread", KEY_FLOAT, FIELD(spread), 0.0, 4.0},
    {"gravity", KEY_FLOAT, FIELD(gravity), -8.0, 8.0},
    {"at", KEY_POINT, FIELD(at), 0, 0},
    {"with", KEY_WITH, FIELD(with), 0, 0},
    {"on_land", KEY_REF, FIELD(on_land), 0, 0},
    {"on_end", KEY_REF, FIELD(on_end), 0, 0},
};

enum { KEY_COUNT = (int)(sizeof keys / sizeof keys[0]) };

typedef struct Reader {
    EffectParse *parse;
    EffectRecord cur;
    int open;
    int bad;
    int line;           /* the line of the header */
    unsigned long seen; /* the keys of the section that came */
    int added;
} Reader;

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int equal_no_case(const char *a, const char *b)
{
    for (; *a != 0 && lower((unsigned char)*a) == lower((unsigned char)*b); a++, b++)
        ;
    return lower((unsigned char)*a) == lower((unsigned char)*b);
}

static void issue(Reader *r, int line, const char *text)
{
    EffectParse *parse = r->parse;
    ItemIssue *it;

    r->bad = 1;
    if (parse->issues == NULL || parse->issue_count >= parse->max_issues)
        return;
    it = &parse->issues[parse->issue_count++];
    it->line = line;
    snprintf(it->section, sizeof it->section, "%s", r->cur.name);
    snprintf(it->text, sizeof it->text, "%s", text);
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

int effect_model_is_base(const char *model)
{
    return strcmp(model, EFFECT_MODEL_CASING) == 0 || strcmp(model, EFFECT_MODEL_DEBRIS) == 0;
}

/* A name of a section or of a file, with no space and no colon. */
static int name_ok(const char *name)
{
    return strlen(name) < EFFECT_RECORD_NAME_SIZE && sr_name_ok(name) && strchr(name, ' ') == NULL;
}

static int seen(const Reader *r, const char *name)
{
    int k;

    for (k = 0; k < KEY_COUNT; k++)
        if (strcmp(keys[k].name, name) == 0)
            return (r->seen & (1ul << k)) != 0;
    return 0;
}

static void start(Reader *r, int number)
{
    memset(&r->cur, 0, sizeof r->cur);
    r->cur.volume = 1.0f;
    r->cur.pitch = 1.0f;
    r->cur.count = 1;
    r->cur.size = 0.25f;
    r->cur.glow = 1;
    r->cur.follow = 1;
    r->cur.color[0] = r->cur.color[1] = r->cur.color[2] = 1.0f;
    r->open = 1;
    r->bad = 0;
    r->seen = 0;
    r->line = number;
}

/* Close the section that is open: a good one becomes a record. */
static void finish(Reader *r)
{
    EffectParse *parse = r->parse;
    EffectRecord *e = &r->cur;
    static const char *const picture_only[] = {"size", "end_size", "color", "fade", "glow", "follow"};
    int i;

    if (!r->open)
        return;
    r->open = 0;
    if (r->bad)
        return;
    if (e->sound[0] == 0 && e->texture[0] == 0 && e->model[0] == 0 && e->with_count == 0) {
        issue(r, r->line, "missing key, expected sound, texture, model or with");
        return;
    }
    for (i = 0; e->model[0] != 0 && i < (int)(sizeof picture_only / sizeof picture_only[0]); i++)
        if (seen(r, picture_only[i])) {
            char text[ITEM_ISSUE_TEXT_SIZE];

            snprintf(text, sizeof text, "%s: cannot be used with model", picture_only[i]);
            issue(r, r->line, text);
            return;
        }
    if (e->model[0] == 0 && e->on_land[0] != 0) {
        issue(r, r->line, "on_land: requires model");
        return;
    }
    if (!seen(r, "end_size"))
        e->end_size = e->size;
    if (!seen(r, "gravity"))
        e->gravity = e->model[0] != 0 ? 1.0f : 0.0f;
    for (i = 0; i < parse->count; i++)
        if (equal_no_case(parse->records[i].name, e->name)) {
            issue(r, r->line, "duplicate section name");
            return;
        }
    if (parse->count >= parse->max) {
        issue(r, r->line, "too many records");
        return;
    }
    parse->records[parse->count++] = *e;
    r->added++;
}

/* The list of "with": names with commas between them. */
static int read_with(EffectRecord *e, char *value)
{
    char *next;

    for (; value != NULL; value = next) {
        char *name;

        next = strchr(value, ',');
        if (next != NULL)
            *next++ = 0;
        name = trim(value);
        if (e->with_count >= EFFECT_WITH_MAX || !look_ref_ok(name))
            return 0;
        strcpy(e->with[e->with_count++], name);
    }
    return 1;
}

static int set_value(EffectRecord *e, const Key *key, char *value)
{
    char *field = (char *)e + key->offset;
    char *end;
    double v;

    switch (key->type) {
    case KEY_FLOAT:
    case KEY_INT:
        v = strtod(value, &end);
        if (end == value || *end != 0 || !isfinite(v) || v < key->min || v > key->max || (key->type == KEY_INT && v != floor(v)))
            return 0;
        if (key->type == KEY_INT)
            *(int *)field = (int)v;
        else
            *(float *)field = (float)v;
        return 1;
    case KEY_VEC3:
        return look_read_vec3(value, key->max, (float *)field);
    case KEY_NAME:
        if (!name_ok(value))
            return 0;
        break;
    case KEY_REF:
        if (!look_ref_ok(value))
            return 0;
        break;
    case KEY_MODEL:
        if (!effect_model_is_base(value) && !name_ok(value))
            return 0;
        break;
    case KEY_POINT:
        if (strlen(value) >= LOOK_NAME_SIZE || !name_ok(value))
            return 0;
        break;
    case KEY_WITH:
        return read_with(e, value);
    }
    strcpy(field, value);
    return 1;
}

/* The words after "expected" for the value of a key. */
static void expected_value(const Key *key, char *out, size_t size)
{
    switch (key->type) {
    case KEY_FLOAT:
    case KEY_INT:
        message_range(out, size, key->min, key->max, key->type == KEY_INT);
        break;
    case KEY_VEC3:
        message_vec3(out, size, -key->max, key->max);
        break;
    case KEY_NAME:
        snprintf(out, size, "%s", MESSAGE_EXPECT_FILE);
        break;
    case KEY_REF:
        snprintf(out, size, "%s", LOOK_EXPECT_REF);
        break;
    case KEY_MODEL:
        snprintf(out, size, "%s, %s or %s", MESSAGE_EXPECT_FILE, EFFECT_MODEL_CASING, EFFECT_MODEL_DEBRIS);
        break;
    case KEY_POINT:
        snprintf(out, size, "the name of a point");
        break;
    case KEY_WITH:
        snprintf(out, size, "1 to %d effect names with commas between them", EFFECT_WITH_MAX);
        break;
    }
}

/* The issue of a key that the reader does not know, with the closest key that it knows. */
static void unknown_key(char *out, size_t size, const char *name)
{
    MessageMatch match;
    int k;

    message_match_start(&match, name);
    for (k = 0; k < KEY_COUNT; k++)
        message_match_add(&match, keys[k].name);
    message_name(out, size, "unknown key", name, &match);
}

static void read_line(Reader *r, char *line, int number)
{
    char *s = trim(line), *eq, *name, *value;
    char text[ITEM_ISSUE_TEXT_SIZE], shown[MESSAGE_SHOWN_SIZE], expected[128];
    int k;

    if (*s == 0 || *s == ';' || *s == '#')
        return;
    if (*s == '[') {
        size_t n = strlen(s);

        finish(r);
        start(r, number);
        if (n < 3 || s[n - 1] != ']') {
            message_invalid(text, sizeof text, "section header", s, MESSAGE_EXPECT_HEADER);
            issue(r, number, text);
            return;
        }
        s[n - 1] = 0;
        if (!name_ok(s + 1)) {
            message_invalid(text, sizeof text, "section name", s + 1, MESSAGE_EXPECT_NAME);
            issue(r, number, text);
            return;
        }
        strcpy(r->cur.name, s + 1);
        return;
    }
    if (!r->open || r->bad)
        return;
    eq = strchr(s, '=');
    if (eq == NULL) {
        message_invalid(text, sizeof text, "line", s, MESSAGE_EXPECT_LINE);
        issue(r, number, text);
        return;
    }
    *eq = 0;
    name = trim(s);
    for (k = 0; k < KEY_COUNT; k++)
        if (equal_no_case(keys[k].name, name))
            break;
    if (k == KEY_COUNT) {
        unknown_key(text, sizeof text, name);
        issue(r, number, text);
        return;
    }
    if (r->seen & (1ul << k)) {
        message_name(text, sizeof text, "duplicate key", name, NULL);
        issue(r, number, text);
        return;
    }
    r->seen |= 1ul << k;
    value = trim(eq + 1);
    /* A list loses its commas when it is read. */
    message_shown(shown, value);
    if (!set_value(&r->cur, &keys[k], value)) {
        expected_value(&keys[k], expected, sizeof expected);
        message_value(text, sizeof text, keys[k].name, shown, expected);
        issue(r, number, text);
    }
}

int effect_records_parse(EffectParse *parse, const char *text, size_t length)
{
    Reader r;
    size_t pos = 0;
    int number = 0;

    if (parse == NULL || text == NULL || length > ITEM_FILE_MAX_BYTES)
        return -1;
    memset(&r, 0, sizeof r);
    r.parse = parse;
    while (pos < length) {
        char line[ITEM_LINE_MAX + 1];
        const size_t first = pos;
        size_t n;

        while (pos < length && text[pos] != '\n')
            pos++;
        n = pos - first;
        if (pos < length)
            pos++;
        number++;
        if (n > ITEM_LINE_MAX || memchr(text + first, 0, n) != NULL) {
            issue(&r, number, "line too long or contains a null byte");
            continue;
        }
        memcpy(line, text + first, n);
        line[n] = 0;
        read_line(&r, line, number);
    }
    finish(&r);
    return r.added;
}

const char *effect_records_check(const char *text, size_t length, char *why, size_t why_size)
{
    EffectRecord *records = (EffectRecord *)calloc(EFFECT_FILE_MAX_SECTIONS, sizeof *records);
    ItemIssue issues[1];
    EffectParse parse = {0};
    int added;

    if (records == NULL)
        return "out of memory";
    parse.records = records;
    parse.max = EFFECT_FILE_MAX_SECTIONS;
    parse.issues = issues;
    parse.max_issues = 1;
    added = effect_records_parse(&parse, text, length);
    free(records);
    if (added < 0)
        return "file too large";
    if (parse.issue_count > 0) {
        if (why != NULL && why_size > 0)
            message_line(why, why_size, issues[0].line, issues[0].section, issues[0].text);
        return "invalid section";
    }
    return added == 0 ? "file has no sections" : NULL;
}
