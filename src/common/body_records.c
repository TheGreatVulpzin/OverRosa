/* The records of the body of the humans. See body_records.h. */
#include "body_records.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "item_records.h"

typedef struct Reader {
    BodyParse *parse;
    BodyRecord cur;
    char section[BODY_RECORD_NAME_SIZE];
    int open, bad, line, added;
    unsigned long seen_hit; /* a bit for each hit key */
    int seen_model, seen_mode, seen_unworn, seen_first, seen_hands, seen_shoulder, seen_scale, seen_skinning, seen_for;
} Reader;

static void issue(BodyParse *parse, int line, const char *section, const char *text)
{
    if (parse->issue_count < parse->max_issues) {
        BodyIssue *i = &parse->issues[parse->issue_count];

        i->line = line;
        snprintf(i->section, sizeof i->section, "%s", section);
        snprintf(i->text, sizeof i->text, "%s", text);
    }
    parse->issue_count++;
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

/* A name is a short word of letters, digits, _ and -. It goes into a file path, so it has no dot and no slash. */
static int name_ok(const char *name)
{
    size_t i, n = strlen(name);

    if (n == 0 || n >= BODY_RECORD_NAME_SIZE)
        return 0;
    for (i = 0; i < n; i++) {
        const unsigned char c = (unsigned char)name[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return 0;
    }
    return 1;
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

/* A list of words from a fixed set, joined by commas. Copy it into "out". */
static int words_ok(const char *text, const char *const *allowed, int count, char *out)
{
    char word[16];
    size_t n = 0;
    const char *at;

    if (strlen(text) == 0 || strlen(text) >= BODY_WORDS_SIZE)
        return 0;
    for (at = text;; at++) {
        if (*at == ',' || *at == 0) {
            int k, found = 0;

            word[n] = 0;
            for (k = 0; k < count; k++)
                if (!strcmp(word, allowed[k]))
                    found = 1;
            if (!found)
                return 0;
            n = 0;
            if (*at == 0)
                break;
        } else if (n + 1 < sizeof word) {
            word[n++] = *at;
        } else {
            return 0;
        }
    }
    strcpy(out, text);
    return 1;
}

static void finish(Reader *r)
{
    BodyParse *parse = r->parse;

    if (!r->open)
        return;
    r->open = 0;
    if (r->bad)
        return;
    if (!r->seen_model) {
        issue(parse, r->line, r->section, "the key model is missing");
        return;
    }
    if (r->cur.hit_mode == BODY_HIT_MANUAL && r->seen_hit == 0) {
        issue(parse, r->line, r->section, "hit_mode=manual needs at least one key hit<n>");
        return;
    }
    if (r->cur.hit_mode != BODY_HIT_MANUAL && r->seen_hit != 0) {
        issue(parse, r->line, r->section, "the keys hit<n> need hit_mode=manual");
        return;
    }
    if (parse->count >= parse->max) {
        issue(parse, r->line, r->section, "too many records");
        return;
    }
    snprintf(r->cur.name, sizeof r->cur.name, "%s", r->section);
    if (r->cur.entity == 0)
        r->cur.entity = BODY_FOR_HUMAN;
    parse->records[parse->count++] = r->cur;
    r->added++;
}

static void set_key(Reader *r, const char *name, char *value, int number)
{
    BodyParse *parse = r->parse;
    static const char *const first_words[] = {"full", "arms", "legs", "torso", "head", "none"};
    static const char *const hands_words[] = {"follow", "fit", "none"};
    double v;
    int bone;

#define FAIL(text)                                                                                                                                  \
    do {                                                                                                                                            \
        r->bad = 1;                                                                                                                                 \
        issue(parse, number, r->section, text);                                                                                                     \
        return;                                                                                                                                     \
    } while (0)
#define ONCE(flag)                                                                                                                                  \
    do {                                                                                                                                            \
        if (flag)                                                                                                                                   \
            FAIL("the key comes twice");                                                                                                            \
        flag = 1;                                                                                                                                   \
    } while (0)

    if (equal_no_case(name, "model")) {
        ONCE(r->seen_model);
        if (!name_ok(value))
            FAIL("the name of the model is wrong");
        strcpy(r->cur.model, value);
    } else if (equal_no_case(name, "hit_mode")) {
        ONCE(r->seen_mode);
        if (equal_no_case(value, "base"))
            r->cur.hit_mode = BODY_HIT_BASE;
        else if (equal_no_case(value, "model"))
            r->cur.hit_mode = BODY_HIT_MODEL;
        else if (equal_no_case(value, "manual"))
            r->cur.hit_mode = BODY_HIT_MANUAL;
        else
            FAIL("hit_mode is base, model or manual");
    } else if (equal_no_case(name, "unworn")) {
        const char *at;

        ONCE(r->seen_unworn);
        if (*value == 0)
            FAIL("the list is empty");
        for (at = value; *at != 0; at++) {
            if (*at >= '0' && *at < '0' + BODY_PARTS)
                r->cur.unworn |= 1u << (*at - '0');
            else if (*at != ',')
                FAIL("the list of parts is wrong");
        }
        r->cur.has |= BODY_HAS_UNWORN;
    } else if (equal_no_case(name, "first_person")) {
        ONCE(r->seen_first);
        if (!words_ok(value, first_words, 6, r->cur.first_person))
            FAIL("the words of first_person are wrong");
        r->cur.has |= BODY_HAS_FIRST_PERSON;
    } else if (equal_no_case(name, "hands")) {
        ONCE(r->seen_hands);
        if (!words_ok(value, hands_words, 3, r->cur.hands) || strchr(value, ','))
            FAIL("hands is follow, fit or none");
        r->cur.has |= BODY_HAS_HANDS;
    } else if (equal_no_case(name, "for")) {
        ONCE(r->seen_for);
        if (equal_no_case(value, "human"))
            r->cur.entity = BODY_FOR_HUMAN;
        else if (equal_no_case(value, "item"))
            r->cur.entity = BODY_FOR_ITEM;
        else if (equal_no_case(value, "object"))
            r->cur.entity = BODY_FOR_OBJECT;
        else
            FAIL("for is human, item or object");
    } else if (equal_no_case(name, "skinning")) {
        ONCE(r->seen_skinning);
        if (equal_no_case(value, "dual"))
            r->cur.dual = 1;
        else if (!equal_no_case(value, "linear"))
            FAIL("skinning is linear or dual");
        r->cur.has |= BODY_HAS_SKINNING;
    } else if (equal_no_case(name, "shoulder")) {
        ONCE(r->seen_shoulder);
        if (!read_number(value, 0.0, 1.0, &v))
            FAIL("shoulder is 0 to 1");
        r->cur.shoulder = (float)v;
        r->cur.has |= BODY_HAS_SHOULDER;
    } else if (equal_no_case(name, "scale")) {
        ONCE(r->seen_scale);
        if (!read_number(value, BODY_SCALE_MIN, BODY_SCALE_MAX, &v))
            FAIL("scale is 0.5 to 2");
        r->cur.scale = (float)v;
        r->cur.has |= BODY_HAS_SCALE;
    } else if (!strncmp(name, "hit", 3) && name[3] >= '0' && name[3] <= '9') {
        char *end;
        const long n = strtol(name + 3, &end, 10);

        bone = (int)n;
        if (*end != 0 || n < 0 || n >= BODY_BONES || (name[3] == '0' && name[4] != 0))
            FAIL("the bone of a key hit<n> is 0 to 14");
        if (r->seen_hit & (1ul << bone))
            FAIL("the key comes twice");
        if (!read_number(value, BODY_HIT_MIN, BODY_HIT_MAX, &v))
            FAIL("a hit radius is 0.05 to 0.75");
        r->seen_hit |= 1ul << bone;
        r->cur.hit[bone] = (float)v;
    } else {
        FAIL("the key is unknown");
    }
#undef FAIL
#undef ONCE
}

static void read_line(Reader *r, char *line, int number)
{
    BodyParse *parse = r->parse;
    char *s = trim(line), *eq;

    if (*s == 0 || *s == ';' || *s == '#')
        return;
    if (*s == '[') {
        const size_t n = strlen(s);

        finish(r);
        r->open = 1;
        r->line = number;
        memset(&r->cur, 0, sizeof r->cur);
        r->seen_hit = 0;
        r->seen_model = r->seen_mode = r->seen_unworn = r->seen_first = r->seen_hands = r->seen_shoulder = r->seen_scale = r->seen_skinning = r->seen_for = 0;
        r->bad = 0;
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
    set_key(r, trim(s), trim(eq + 1), number);
}

int body_records_parse(BodyParse *parse, const char *text, size_t length)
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
        const size_t start = pos;
        size_t n;
        const char *first;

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
        first = line;
        while (*first == ' ' || *first == '\t')
            first++;
        if (*first == '[' && ++sections > BODY_FILE_MAX_SECTIONS) {
            issue(parse, number, "", "too many sections in a file");
            finish(&r);
            return r.added;
        }
        read_line(&r, line, number);
    }
    finish(&r);
    return r.added;
}

const char *body_records_check(const char *text, size_t length, char *why, size_t why_size)
{
    BodyRecord *records = (BodyRecord *)calloc(BODY_FILE_MAX_SECTIONS, sizeof *records);
    BodyIssue issues[4];
    BodyParse parse;
    int added;

    if (records == NULL)
        return "no memory";
    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = BODY_FILE_MAX_SECTIONS;
    parse.issues = issues;
    parse.max_issues = 4;
    added = body_records_parse(&parse, text, length);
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
