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
    int seen_model, seen_mode, seen_default, seen_first, seen_hands, seen_shoulder, seen_scale, seen_skinning, seen_for;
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

/* The name of a group or of a variant, up to "end": a to z, 0 to 9 and "_". */
static int group_name(char out[BODY_GROUP_NAME_SIZE], const char *text, const char *end)
{
    const size_t n = (size_t)(end - text);
    size_t i;

    if (n == 0 || n >= BODY_GROUP_NAME_SIZE)
        return 0;
    for (i = 0; i < n; i++)
        if (!((text[i] >= 'a' && text[i] <= 'z') || (text[i] >= '0' && text[i] <= '9') || text[i] == '_'))
            return 0;
    memcpy(out, text, n);
    out[n] = 0;
    return 1;
}

static uint32_t group_parts(const BodyGroup *group)
{
    uint32_t parts = 0;
    int v;

    for (v = 0; v < group->count; v++)
        parts |= group->variants[v].parts;
    return parts;
}

/* Read "long:1,short:2+3,none" as a new group of the record. "key" is the whole key. Return 1, or 0 with the text of the issue in "why". */
static int read_group(BodyRecord *record, const char *key, const char *value, char *why, size_t why_size)
{
    const char *name = key + 6;
    BodyGroup *group;
    const char *at = value;
    char expected[128];
    uint32_t parts;
    int g;

    snprintf(expected, sizeof expected, "variants as name:part+part or none, with parts from 0 to %d", BODY_PARTS - 1);
    if (record->group_count >= BODY_GROUPS) {
        snprintf(why, why_size, "too many groups (max %d)", BODY_GROUPS);
        return 0;
    }
    group = &record->groups[record->group_count];
    memset(group, 0, sizeof *group);
    if (!group_name(group->name, name, name + strlen(name))) {
        message_invalid(why, why_size, "key", key, "group.<name> with a-z, 0-9 and _");
        return 0;
    }
    for (g = 0; g < record->group_count; g++)
        if (!strcmp(record->groups[g].name, group->name)) {
            message_name(why, why_size, "duplicate key", key, NULL);
            return 0;
        }
    for (;;) {
        const char *end = at + strcspn(at, ","), *colon = memchr(at, ':', (size_t)(end - at));
        BodyVariant *variant = &group->variants[group->count];
        int v;

        if (group->count >= BODY_VARIANTS) {
            snprintf(why, why_size, "%s: too many variants (max %d)", key, BODY_VARIANTS);
            return 0;
        }
        if (!group_name(variant->name, at, colon != NULL ? colon : end) || (colon == NULL) != !strcmp(variant->name, "none")) {
            message_value(why, why_size, key, value, expected);
            return 0;
        }
        for (v = 0; v < group->count; v++)
            if (!strcmp(group->variants[v].name, variant->name)) {
                snprintf(why, why_size, "%s: duplicate variant \"%s\"", key, variant->name);
                return 0;
            }
        while (colon != NULL && colon < end) {
            const char *digit = colon + 1;
            unsigned part = 0;

            while (digit < end && *digit >= '0' && *digit <= '9' && digit - colon <= 2)
                part = part * 10 + (unsigned)(*digit++ - '0');
            if (digit == colon + 1 || part >= BODY_PARTS || (digit < end && *digit != '+') || (variant->parts >> part & 1u)) {
                message_value(why, why_size, key, value, expected);
                return 0;
            }
            variant->parts |= (uint32_t)1 << part;
            colon = digit;
        }
        group->count++;
        if (*end == 0)
            break;
        at = end + 1;
    }
    parts = group_parts(group);
    for (g = 0; g < record->group_count; g++)
        if (group_parts(&record->groups[g]) & parts) {
            snprintf(why, why_size, "%s: a part is already in group.%s", key, record->groups[g].name);
            return 0;
        }
    record->group_count++;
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
        issue(parse, r->line, r->section, "missing key \"model\"");
        return;
    }
    if (r->cur.hit_mode == BODY_HIT_MANUAL && r->seen_hit == 0) {
        issue(parse, r->line, r->section, "hit_mode: manual requires at least one hit<n> key");
        return;
    }
    if (r->cur.hit_mode != BODY_HIT_MANUAL && r->seen_hit != 0) {
        issue(parse, r->line, r->section, "hit<n>: requires hit_mode=manual");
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
    static const char *const mode_words[] = {"base", "model", "manual"};
    static const char *const answer_words[] = {"yes", "no"};
    static const char *const entity_words[] = {"human", "item", "object"};
    static const char *const skinning_words[] = {"linear", "dual"};
    static const char *const names[] = {"model", "hit_mode", "default", "first_person", "hands", "for", "skinning", "shoulder", "scale", "group."};
    char text[BODY_ISSUE_TEXT_SIZE], expected[128];
    double v;
    int bone;

#define FAIL()                                                                                                                                  \
    do {                                                                                                                                            \
        r->bad = 1;                                                                                                                                 \
        issue(parse, number, r->section, text);                                                                                                     \
        return;                                                                                                                                     \
    } while (0)
/* A wrong value: one of a list of words, or a number in a range. */
#define WRONG_WORD(before, words)                                                                                                                   \
    do {                                                                                                                                            \
        const size_t used = strlen(before);                                                                                                         \
                                                                                                                                                    \
        strcpy(expected, before);                                                                                                                   \
        message_list(expected + used, sizeof expected - used, words, (int)(sizeof words / sizeof words[0]));                                        \
        message_value(text, sizeof text, name, value, expected);                                                                                    \
        FAIL();                                                                                                                                     \
    } while (0)
#define WRONG_NUMBER(min, max)                                                                                                                      \
    do {                                                                                                                                            \
        message_range(expected, sizeof expected, min, max, 0);                                                                                      \
        message_value(text, sizeof text, name, value, expected);                                                                                    \
        FAIL();                                                                                                                                     \
    } while (0)
#define ONCE(flag)                                                                                                                                  \
    do {                                                                                                                                            \
        if (flag) {                                                                                                                                 \
            message_name(text, sizeof text, "duplicate key", name, NULL);                                                                           \
            FAIL();                                                                                                                                 \
        }                                                                                                                                           \
        flag = 1;                                                                                                                                   \
    } while (0)

    if (equal_no_case(name, "model")) {
        ONCE(r->seen_model);
        if (!name_ok(value)) {
            message_value(text, sizeof text, name, value, MESSAGE_EXPECT_FILE);
            FAIL();
        }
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
            WRONG_WORD("", mode_words);
    } else if (equal_no_case(name, "default")) {
        ONCE(r->seen_default);
        if (equal_no_case(value, "yes"))
            r->cur.is_default = 1;
        else if (!equal_no_case(value, "no"))
            WRONG_WORD("", answer_words);
    } else if (!strncmp(name, "group.", 6)) {
        if (!read_group(&r->cur, name, value, text, sizeof text))
            FAIL();
    } else if (equal_no_case(name, "first_person")) {
        ONCE(r->seen_first);
        if (!words_ok(value, first_words, 6, r->cur.first_person))
            WRONG_WORD("one or more of ", first_words);
        r->cur.has |= BODY_HAS_FIRST_PERSON;
    } else if (equal_no_case(name, "hands")) {
        ONCE(r->seen_hands);
        if (!words_ok(value, hands_words, 3, r->cur.hands) || strchr(value, ','))
            WRONG_WORD("", hands_words);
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
            WRONG_WORD("", entity_words);
    } else if (equal_no_case(name, "skinning")) {
        ONCE(r->seen_skinning);
        if (equal_no_case(value, "dual"))
            r->cur.dual = 1;
        else if (!equal_no_case(value, "linear"))
            WRONG_WORD("", skinning_words);
        r->cur.has |= BODY_HAS_SKINNING;
    } else if (equal_no_case(name, "shoulder")) {
        ONCE(r->seen_shoulder);
        if (!read_number(value, 0.0, 1.0, &v))
            WRONG_NUMBER(0.0, 1.0);
        r->cur.shoulder = (float)v;
        r->cur.has |= BODY_HAS_SHOULDER;
    } else if (equal_no_case(name, "scale")) {
        ONCE(r->seen_scale);
        if (!read_number(value, BODY_SCALE_MIN, BODY_SCALE_MAX, &v))
            WRONG_NUMBER(BODY_SCALE_MIN, BODY_SCALE_MAX);
        r->cur.scale = (float)v;
        r->cur.has |= BODY_HAS_SCALE;
    } else if (!strncmp(name, "hit", 3) && name[3] >= '0' && name[3] <= '9') {
        char *end;
        const long n = strtol(name + 3, &end, 10);

        bone = (int)n;
        if (*end != 0 || n < 0 || n >= BODY_BONES || (name[3] == '0' && name[4] != 0)) {
            snprintf(expected, sizeof expected, "hit0 to hit%d", BODY_BONES - 1);
            message_invalid(text, sizeof text, "key", name, expected);
            FAIL();
        }
        if (r->seen_hit & (1ul << bone)) {
            message_name(text, sizeof text, "duplicate key", name, NULL);
            FAIL();
        }
        if (!read_number(value, BODY_HIT_MIN, BODY_HIT_MAX, &v))
            WRONG_NUMBER(BODY_HIT_MIN, BODY_HIT_MAX);
        r->seen_hit |= 1ul << bone;
        r->cur.hit[bone] = (float)v;
    } else {
        MessageMatch match;
        size_t k;

        message_match_start(&match, name);
        for (k = 0; k < sizeof names / sizeof names[0]; k++)
            message_match_add(&match, names[k]);
        message_name(text, sizeof text, "unknown key", name, &match);
        FAIL();
    }
#undef FAIL
#undef WRONG_WORD
#undef WRONG_NUMBER
#undef ONCE
}

static void read_line(Reader *r, char *line, int number)
{
    char text[BODY_ISSUE_TEXT_SIZE];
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
        r->seen_model = r->seen_mode = r->seen_default = r->seen_first = r->seen_hands = r->seen_shoulder = r->seen_scale = r->seen_skinning = r->seen_for = 0;
        r->bad = 0;
        r->section[0] = 0;
        if (s[n - 1] != ']' || n < 3 || n - 2 >= sizeof r->section) {
            r->bad = 1;
            message_invalid(text, sizeof text, "section header", s, MESSAGE_EXPECT_HEADER);
            issue(parse, number, "", text);
            return;
        }
        s[n - 1] = 0;
        s++;
        if (!name_ok(s)) {
            r->bad = 1;
            message_invalid(text, sizeof text, "section name", s, "letters, digits, _ and -");
            issue(parse, number, "", text);
            return;
        }
        strcpy(r->section, s);
        return;
    }
    if (!r->open) {
        issue(parse, number, "", "key outside of a section");
        return;
    }
    if (r->bad)
        return;
    eq = strchr(s, '=');
    if (eq == NULL) {
        r->bad = 1;
        message_invalid(text, sizeof text, "line", s, MESSAGE_EXPECT_LINE);
        issue(parse, number, r->section, text);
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
            issue(parse, number, r.section, "line too long");
            r.bad = 1;
            continue;
        }
        memcpy(line, text + start, n);
        line[n] = 0;
        if (strlen(line) != n) {
            issue(parse, number, r.section, "line contains a null byte");
            r.bad = 1;
            continue;
        }
        first = line;
        while (*first == ' ' || *first == '\t')
            first++;
        if (*first == '[' && ++sections > BODY_FILE_MAX_SECTIONS) {
            issue(parse, number, "", "too many sections");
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
        return "out of memory";
    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = BODY_FILE_MAX_SECTIONS;
    parse.issues = issues;
    parse.max_issues = 4;
    added = body_records_parse(&parse, text, length);
    free(records);
    if (added < 0)
        return "file too large";
    if (parse.issue_count > 0) {
        if (why != NULL && why_size > 0)
            message_line(why, why_size, issues[0].line, issues[0].section, issues[0].text);
        return "invalid section";
    }
    if (added == 0)
        return "file has no sections";
    return NULL;
}

uint32_t body_record_default_parts(const BodyRecord *record)
{
    uint32_t parts = 0xffffffffu;
    int g;

    for (g = 0; g < record->group_count; g++)
        parts = (parts & ~group_parts(&record->groups[g])) | record->groups[g].variants[0].parts;
    return parts;
}

int body_record_choose(const BodyRecord *record, const char *choice, uint32_t *parts, char *why, size_t why_size)
{
    uint32_t shown = body_record_default_parts(record);
    unsigned seen = 0;
    char nothing[1];

    if (why == NULL || why_size == 0) {
        why = nothing;
        why_size = sizeof nothing;
    }
    if (choice == NULL)
        choice = "";
    for (;;) {
        char name[BODY_GROUP_NAME_SIZE], variant[BODY_GROUP_NAME_SIZE];
        const char *end, *equals;
        MessageMatch match;
        int g, v;

        choice += strspn(choice, " ");
        if (*choice == 0)
            break;
        end = choice + strcspn(choice, " ");
        equals = memchr(choice, '=', (size_t)(end - choice));
        if (equals == NULL || !group_name(name, choice, equals) || !group_name(variant, equals + 1, end)) {
            message_invalid(why, why_size, "choice", choice, "group=variant");
            return 0;
        }
        message_match_start(&match, name);
        for (g = 0; g < record->group_count && strcmp(record->groups[g].name, name) != 0; g++)
            message_match_add(&match, record->groups[g].name);
        if (g == record->group_count) {
            message_not_found(why, why_size, "group", name, &match, NULL);
            return 0;
        }
        if (seen >> g & 1u) {
            message_name(why, why_size, "duplicate group", name, NULL);
            return 0;
        }
        seen |= 1u << g;
        message_match_start(&match, variant);
        for (v = 0; v < record->groups[g].count && strcmp(record->groups[g].variants[v].name, variant) != 0; v++)
            message_match_add(&match, record->groups[g].variants[v].name);
        if (v == record->groups[g].count) {
            message_not_found(why, why_size, "variant", variant, &match, NULL);
            return 0;
        }
        shown = (shown & ~group_parts(&record->groups[g])) | record->groups[g].variants[v].parts;
        choice = end;
    }
    *parts = shown;
    return 1;
}

static uint64_t vertices_of(uint32_t mask, const uint32_t *vertices, int parts)
{
    uint64_t sum = 0;
    int p;

    for (p = 0; p < parts; p++)
        if (mask >> p & 1u)
            sum += vertices[p];
    return sum;
}

const char *body_record_fits(const BodyRecord *record, const uint32_t *vertices, int parts)
{
    const uint32_t exist = parts >= 32 ? 0xffffffffu : ((uint32_t)1 << parts) - 1u;
    uint32_t grouped = 0;
    uint64_t largest = 0;
    int g, v;

    for (g = 0; record != NULL && g < record->group_count; g++) {
        const uint32_t mask = group_parts(&record->groups[g]);
        uint64_t most = 0;

        if (mask & ~exist)
            return "group uses a part that the model does not have";
        grouped |= mask;
        for (v = 0; v < record->groups[g].count; v++) {
            const uint64_t size = vertices_of(record->groups[g].variants[v].parts, vertices, parts);

            most = size > most ? size : most;
        }
        largest += most;
    }
    largest += vertices_of(exist & ~grouped, vertices, parts);
    if (largest > BODY_MAX_VERTICES)
        return "visible parts have too many vertices (max 20000)";
    if (vertices_of(exist, vertices, parts) > BODY_MAX_VERTICES_ALL)
        return "model has too many vertices (max 60000)";
    return NULL;
}
