/* The one reader of the records of a mod. See mod_records.h. */
#include "mod_records.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One line of a file. */
typedef struct Line {
    const char *raw; /* the whole line, with its end */
    size_t raw_length;
    int number;
    int problem;  /* 1: too long, 2: a null byte. The text is then empty */
    char text[MOD_LINE_MAX + 2]; /* with no space at both ends */
} Line;

typedef struct Lines {
    const char *text;
    size_t length, pos;
    int number;
} Lines;

static int next_line(Lines *lines, Line *line)
{
    const char *start = lines->text + lines->pos, *text = start;
    size_t left = lines->length - lines->pos, n = 0;

    if (left == 0)
        return 0;
    while (n < left && start[n] != '\n')
        n++;
    line->raw = start;
    line->raw_length = n < left ? n + 1 : n;
    line->number = ++lines->number;
    line->problem = n > MOD_LINE_MAX ? 1 : memchr(start, 0, n) != NULL ? 2 : 0;
    lines->pos += line->raw_length;
    while (n > 0 && (*text == ' ' || *text == '\t')) {
        text++;
        n--;
    }
    while (n > 0 && (text[n - 1] == ' ' || text[n - 1] == '\t' || text[n - 1] == '\r'))
        n--;
    if (line->problem)
        n = 0;
    memcpy(line->text, text, n);
    line->text[n] = 0;
    return 1;
}

/* A bad line starts a section too, when its first byte says so. Without this rule its keys would go to the section before it. */
static int is_header(const Line *line)
{
    size_t i = 0;

    while (i < line->raw_length && (line->raw[i] == ' ' || line->raw[i] == '\t'))
        i++;
    return i < line->raw_length && line->raw[i] == '[';
}

/* Split "key=value" in place. Return the value, or NULL for a line with no "=". */
static char *split_key(char *text)
{
    char *equals = strchr(text, '='), *end, *value;

    if (equals == NULL)
        return NULL;
    for (end = equals; end > text && (end[-1] == ' ' || end[-1] == '\t'); end--)
        ;
    *end = 0;
    for (value = equals + 1; *value == ' ' || *value == '\t'; value++)
        ;
    return value;
}

static int is_comment(const char *text)
{
    return *text == 0 || *text == ';' || *text == '#';
}

typedef struct Reader {
    const ModType *type;
    ModParse *parse;
    char *record;  /* the record of the section */
    char *scratch; /* the values that a client must drop go here */
    char section[MOD_NAME_SIZE];
    ModSeen seen;
    int open, bad, line, added, sections;
} Reader;

static void issue(Reader *r, int line, const char *text)
{
    ModParse *parse = r->parse;

    r->bad = 1;
    if (parse->issue_count < parse->max_issues) {
        ModIssue *it = &parse->issues[parse->issue_count];

        it->line = line;
        snprintf(it->section, sizeof it->section, "%s", r->section);
        snprintf(it->text, sizeof it->text, "%s", text);
    }
    parse->issue_count++;
}

static char *record_at(const Reader *r, int number)
{
    return (char *)r->parse->records + (size_t)number * r->type->record_size;
}

/* An empty record with the standard value of each key. */
static void start_record(Reader *r)
{
    const int count = mod_key_count(r->type);
    int k;

    memset(r->record, 0, r->type->record_size);
    memset(&r->seen, 0, sizeof r->seen);
    r->seen.type = r->type;
    r->seen.client = r->parse->client;
    for (k = 0; k < count; k++) {
        size_t base = 0;
        const ModKey *key = mod_key_at(r->type, k, &base);
        char why[MESSAGE_SIZE];

        if (key->standard != NULL)
            mod_key_read(key, r->record + base, key->name, "", key->standard, why, sizeof why);
    }
}

/* Close the section that is open. A good one becomes a record. */
static void finish(Reader *r)
{
    const int count = mod_key_count(r->type);
    ModParse *parse = r->parse;
    char why[MESSAGE_SIZE];
    int k;

    if (!r->open)
        return;
    r->open = 0;
    if (r->bad)
        return;
    for (k = 0; k < count; k++) {
        const ModKey *key = mod_key_at(r->type, k, NULL);

        if ((key->flags & MOD_KEY_NEEDED) != 0 && !mod_seen(&r->seen, key->name)) {
            message_name(why, sizeof why, "missing key", key->name, NULL);
            issue(r, r->line, why);
            return;
        }
    }
    memcpy(r->record, r->section, sizeof r->section);
    why[0] = 0;
    if (r->type->finish != NULL && !r->type->finish(r->record, &r->seen, why, sizeof why)) {
        issue(r, r->line, why);
        return;
    }
    for (k = 0; k < parse->count; k++)
        if (mod_name_equal(record_at(r, k), r->section)) {
            issue(r, r->line, "duplicate section name");
            return;
        }
    if (parse->count >= parse->max) {
        issue(r, r->line, "too many records");
        return;
    }
    memcpy(record_at(r, parse->count++), r->record, r->type->record_size);
    r->added++;
}

static void read_header(Reader *r, Line *line)
{
    char why[MESSAGE_SIZE];
    char *s = line->text;
    const size_t n = strlen(s);

    finish(r);
    r->open = 1;
    r->bad = 0;
    r->line = line->number;
    memset(r->section, 0, sizeof r->section);
    start_record(r);
    if (++r->sections > r->type->max_sections) {
        if (r->sections == r->type->max_sections + 1)
            issue(r, line->number, "too many sections");
        r->bad = 1;
        return;
    }
    if (line->problem)
        return;
    if (n < 3 || s[n - 1] != ']') {
        message_invalid(why, sizeof why, "section header", s, MESSAGE_EXPECT_HEADER);
        issue(r, line->number, why);
        return;
    }
    s[n - 1] = 0;
    if (n - 2 >= sizeof r->section || !mod_name_ok(s + 1)) {
        message_invalid(why, sizeof why, "section name", s + 1, MESSAGE_EXPECT_NAME);
        issue(r, line->number, why);
        return;
    }
    strcpy(r->section, s + 1);
}

/* The issue of a key that the type does not have, with the closest key that it has. */
static void unknown_key(Reader *r, int number, const char *name)
{
    const int count = mod_key_count(r->type);
    char why[MESSAGE_SIZE];
    MessageMatch match;
    int k;

    message_match_start(&match, name);
    for (k = 0; k < count; k++) {
        const char *known = mod_key_at(r->type, k, NULL)->name;

        if (strchr(known, '<') == NULL)
            message_match_add(&match, known);
    }
    message_name(why, sizeof why, "unknown key", name, &match);
    issue(r, number, why);
}

static void read_key(Reader *r, Line *line)
{
    char why[MESSAGE_SIZE], part[MOD_NAME_SIZE], shown[MOD_LINE_MAX + 2];
    char *value;
    const ModKey *key;
    size_t base = 0;
    char *record = r->record;
    int number;

    snprintf(shown, sizeof shown, "%s", line->text);
    value = split_key(line->text);
    if (value == NULL) {
        message_invalid(why, sizeof why, "line", shown, MESSAGE_EXPECT_LINE);
        issue(r, line->number, why);
        return;
    }
    number = mod_key_find(r->type, line->text, part, sizeof part);
    if (number < 0) {
        if (!mod_name_equal(line->text, "type"))
            unknown_key(r, line->number, line->text);
        return;
    }
    key = mod_key_at(r->type, number, &base);
    /* A family checks its own names, because each name is another key. */
    if (part[0] == 0 && mod_seen(&r->seen, key->name)) {
        message_name(why, sizeof why, "duplicate key", line->text, NULL);
        issue(r, line->number, why);
        return;
    }
    /* A client checks a value of the server and drops it. */
    if (r->parse->client && (key->flags & MOD_KEY_SERVER) != 0) {
        memcpy(r->scratch, r->record, r->type->record_size);
        record = r->scratch;
    }
    if (!mod_key_read(key, record + base, line->text, part, value, why, sizeof why)) {
        issue(r, line->number, why);
        return;
    }
    mod_seen_add(&r->seen, number);
}

/* ---- the type of a section ---- */

/* The type of the section that starts at the header "header". Return NULL when the key "type" is missing, wrong or there twice, with the line
 * and a text of the reason. "after" is the place after the header. */
static const ModType *section_type(const Lines *after, int header, int *reason_line, char *why, size_t why_size)
{
    Lines lines = *after;
    const ModType *type = NULL;
    Line line;

    *reason_line = header;
    snprintf(why, why_size, "missing key \"type\"");
    while (next_line(&lines, &line) && !is_header(&line)) {
        char *value;

        if (is_comment(line.text))
            continue;
        value = split_key(line.text);
        if (value == NULL || !mod_name_equal(line.text, "type"))
            continue;
        *reason_line = line.number;
        if (type != NULL) {
            message_name(why, why_size, "duplicate key", "type", NULL);
            return NULL;
        }
        type = mod_type_find(value);
        if (type == NULL) {
            const char *names[32];
            char expected[MESSAGE_SIZE];
            int i, n = 0;

            for (i = 0; i < mod_type_count() && n < 32; i++)
                names[n++] = mod_type_at(i)->name;
            message_list(expected, sizeof expected, names, n);
            message_value(why, why_size, "type", value, expected);
            return NULL;
        }
    }
    return type;
}

/* The issues of the types and of the lines before the first section come one time: the first type of the list tells them. */
static int tells_types(const ModType *type)
{
    return type == mod_type_at(0);
}

int mod_records_parse(const ModType *type, ModParse *parse, const char *text, size_t length)
{
    Lines lines = {0};
    Reader r = {0};
    Line line;
    int mine = 0, any = 0;

    if (type == NULL || parse == NULL || text == NULL || length > MOD_FILE_MAX_BYTES)
        return -1;
    r.type = type;
    r.parse = parse;
    r.record = malloc(type->record_size);
    r.scratch = malloc(type->record_size);
    if (r.record == NULL || r.scratch == NULL) {
        free(r.record);
        free(r.scratch);
        return -1;
    }
    lines.text = text;
    lines.length = length;
    while (next_line(&lines, &line)) {
        if (is_header(&line)) {
            char why[MESSAGE_SIZE];
            int reason_line;
            const ModType *found = section_type(&lines, line.number, &reason_line, why, sizeof why);

            finish(&r);
            any = 1;
            mine = found == type;
            if (mine) {
                read_header(&r, &line);
            } else if (found == NULL && tells_types(type)) {
                const size_t n = strlen(line.text);
                char name[MOD_LINE_MAX + 2] = "", shown[MESSAGE_SHOWN_SIZE];

                if (n > 2)
                    snprintf(name, sizeof name, "%.*s", (int)(n - (line.text[n - 1] == ']' ? 2 : 1)), line.text + 1);
                snprintf(r.section, sizeof r.section, "%s", message_shown(shown, name));
                issue(&r, reason_line, why);
            }
            if (!line.problem)
                continue;
        }
        if (line.problem) {
            if (mine || (!any && tells_types(type)))
                issue(&r, line.number, line.problem == 1 ? "line too long" : "line contains a null byte");
            continue;
        }
        if (is_comment(line.text))
            continue;
        if (!any) {
            if (tells_types(type))
                issue(&r, line.number, "key outside of a section");
        } else if (mine && r.open && !r.bad) {
            read_key(&r, &line);
        }
    }
    finish(&r);
    free(r.record);
    free(r.scratch);
    return r.added;
}

int mod_records_sections(const ModType *type, const char *text, size_t length)
{
    Lines lines = {0};
    Line line;
    int count = 0;

    lines.text = text;
    lines.length = length;
    while (next_line(&lines, &line)) {
        char why[MESSAGE_SIZE];
        int reason_line;

        if (is_header(&line) && section_type(&lines, line.number, &reason_line, why, sizeof why) == type)
            count++;
    }
    return count;
}

const char *mod_records_check(const char *text, size_t length, char *why, size_t why_size)
{
    const char *problem = NULL;
    int t, total = 0;

    if (length > MOD_FILE_MAX_BYTES)
        return "file too large";
    for (t = 0; t < mod_type_count() && problem == NULL; t++) {
        const ModType *type = mod_type_at(t);
        const int sections = mod_records_sections(type, text, length);
        const int room = sections < type->max_sections ? sections : type->max_sections;
        ModIssue first;
        ModParse parse = {0};

        /* The first type also tells a wrong type, so it reads each file. */
        if (sections == 0 && !tells_types(type))
            continue;
        parse.records = malloc((size_t)(room + 1) * type->record_size);
        parse.max = room;
        parse.issues = &first;
        parse.max_issues = 1;
        if (parse.records == NULL || mod_records_parse(type, &parse, text, length) < 0) {
            problem = "out of memory";
        } else if (parse.issue_count > 0) {
            if (why != NULL && why_size > 0)
                message_line(why, why_size, first.line, first.section, first.text);
            problem = "invalid section";
        }
        free(parse.records);
        total += sections;
    }
    return problem == NULL && total == 0 ? "file has no sections" : problem;
}

/* Say if a line must not go to a client. "type" is the type of its section. A section with no good type loses the server keys of every type. */
static int is_server_line(const ModType *type, char *text)
{
    char part[MOD_NAME_SIZE];
    int t;

    if (is_comment(text) || split_key(text) == NULL)
        return 0;
    for (t = 0; t < mod_type_count(); t++) {
        const ModType *each = type != NULL ? type : mod_type_at(t);
        const int number = mod_key_find(each, text, part, sizeof part);

        if (number >= 0 && (mod_key_at(each, number, NULL)->flags & MOD_KEY_SERVER) != 0)
            return 1;
    }
    return 0;
}

/* Say if the server takes the section from "start" to the next header. */
static int section_good(const ModType *type, const char *start, const Lines *after)
{
    Lines lines = *after;
    const char *end = lines.text + lines.pos;
    ModParse parse = {0};
    Line line;
    int count;

    while (next_line(&lines, &line) && !is_header(&line))
        end = line.raw + line.raw_length;
    parse.records = malloc(type->record_size);
    parse.max = 1;
    if (parse.records == NULL)
        return 1;
    count = mod_records_parse(type, &parse, start, (size_t)(end - start));
    free(parse.records);
    return count == 1;
}

/* A server refuses a section with a wrong key of the server, but a client would not see that key and would take the section. The two sides then
 * have other numbers for the records that follow. So a section that the server refuses does not go to a client. */
int mod_records_shared(const char *text, size_t length, char *out, size_t size)
{
    Lines lines = {0};
    const ModType *type = NULL;
    size_t used = 0;
    int skip = 0;
    Line line;

    lines.text = text;
    lines.length = length;
    while (next_line(&lines, &line)) {
        if (is_header(&line)) {
            char why[MESSAGE_SIZE];
            int reason_line;

            type = section_type(&lines, line.number, &reason_line, why, sizeof why);
            skip = type != NULL && !section_good(type, line.raw, &lines);
        }
        if (skip || (!is_header(&line) && is_server_line(type, line.text)))
            continue;
        if (used + line.raw_length + 1 > size)
            return -1;
        memcpy(out + used, line.raw, line.raw_length);
        used += line.raw_length;
    }
    if (used + 1 > size)
        return -1;
    out[used] = 0;
    return (int)used;
}

/* ---- the records of all the mods ---- */

static char *entry_at(const ModTable *table, int number)
{
    return (char *)table->entries + (size_t)number * table->entry_size;
}

static void note(ModTable *table, const char *mod, const char *file, const char *text)
{
    if (table->issue_count < MOD_TABLE_ISSUES)
        message_file(table->issues[table->issue_count], sizeof table->issues[0], mod, file, text);
    table->issue_count++;
}

int mod_table_find(const ModTable *table, const char *mod, const char *name)
{
    int i;

    if (mod == NULL || name == NULL)
        return -1;
    for (i = 0; i < table->count; i++)
        if (mod_name_equal(entry_at(table, i), mod) && mod_name_equal(entry_at(table, i) + table->record_at, name))
            return i;
    return -1;
}

/* Put the records of one file in the table. Return the number of good records with no room. */
static int add_records(ModTable *table, const ModSource *source, char *records, int count)
{
    int i, over = 0;

    for (i = 0; i < count; i++) {
        char *record = records + (size_t)i * table->type->record_size, why[MESSAGE_SIZE] = "";
        int good = 1;

        if (mod_table_find(table, source->mod, record) >= 0) {
            snprintf(why, sizeof why, "[%s] duplicate section name in this mod", record);
            good = 0;
        } else if (table->accept != NULL) {
            good = table->accept(table, record, why, sizeof why);
        }
        if (why[0] != 0)
            note(table, source->mod, source->file, why);
        if (!good)
            continue;
        if (table->count >= table->max) {
            over++;
            continue;
        }
        snprintf(entry_at(table, table->count), MOD_NAME_SIZE, "%s", source->mod);
        memcpy(entry_at(table, table->count) + table->record_at, record, table->type->record_size);
        table->count++;
    }
    return over;
}

int mod_table_load(ModTable *table, const ModSource *sources, int count, ModReadFn read, void *context, int client)
{
    char *text = malloc(MOD_FILE_MAX_BYTES + 1);
    int s, over = 0;

    memset(table->entries, 0, (size_t)table->max * table->entry_size);
    table->count = table->full = table->issue_count = 0;
    for (s = 0; s < count && text != NULL && read != NULL; s++) {
        ModIssue issues[MOD_TABLE_ISSUES];
        ModParse parse = {0};
        const int length = read(context, sources[s].file, text, MOD_FILE_MAX_BYTES);
        int sections, k;

        if (length < 0) {
            if (tells_types(table->type))
                note(table, sources[s].mod, sources[s].file, "cannot read file");
            continue;
        }
        sections = mod_records_sections(table->type, text, (size_t)length);
        if (sections == 0 && !tells_types(table->type))
            continue;
        parse.records = malloc((size_t)(sections + 1) * table->type->record_size);
        parse.max = sections;
        parse.issues = issues;
        parse.max_issues = MOD_TABLE_ISSUES;
        parse.client = client;
        if (parse.records == NULL || mod_records_parse(table->type, &parse, text, (size_t)length) < 0) {
            note(table, sources[s].mod, sources[s].file, "out of memory");
            free(parse.records);
            continue;
        }
        for (k = 0; k < parse.issue_count && k < MOD_TABLE_ISSUES; k++) {
            char why[MOD_TABLE_ISSUE_SIZE];

            message_line(why, sizeof why, issues[k].line, issues[k].section, issues[k].text);
            note(table, sources[s].mod, sources[s].file, why);
        }
        over += add_records(table, &sources[s], parse.records, parse.count);
        free(parse.records);
    }
    free(text);
    if (over > 0) {
        char why[MESSAGE_SIZE];

        memset(table->entries, 0, (size_t)table->max * table->entry_size);
        snprintf(why, sizeof why, "too many sections with type=%s (%d, max %d), none were loaded", table->type->name, table->count + over, table->max);
        table->count = 0;
        table->full = 1;
        note(table, "", "", why);
    }
    return table->count;
}
