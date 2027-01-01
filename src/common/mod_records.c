/* The one reader of the records of a mod. See mod_records.h. */
#include "mod_records.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "content_limits.h"
#include "mod_lines.h"

typedef struct Reader {
    const ModType *type;
    ModParse *parse;
    char *record; /* the record of the section */
    char section[MOD_NAME_SIZE];
    ModSeen seen;
    int open, bad, line, added, sections;
    int unsafe;   /* 1: the section takes values past the limits with MOD_KEY_PLAY */
    int tolerant; /* 1: a key that the type does not have is left out */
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
    for (k = 0; k < count; k++) {
        size_t base = 0;
        const ModKey *key = mod_key_at(r->type, k, &base);
        char why[MESSAGE_SIZE];

        if (key->standard != NULL && key->list == NULL)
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

        /* A client gets no key of the server. */
        if (r->tolerant && (key->flags & MOD_KEY_SERVER) != 0)
            continue;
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

static void read_header(Reader *r, ModLine *line)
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

static void read_key(Reader *r, ModLine *line)
{
    char why[MESSAGE_SIZE], part[MOD_NAME_SIZE], shown[MOD_LINE_MAX + 2];
    char *value;
    const ModKey *key;
    ModKey open;
    size_t base = 0;
    int number;

    snprintf(shown, sizeof shown, "%s", line->text);
    value = mod_line_split(line->text);
    if (value == NULL) {
        message_invalid(why, sizeof why, "line", shown, MESSAGE_EXPECT_LINE);
        issue(r, line->number, why);
        return;
    }
    number = mod_key_find(r->type, line->text, part, sizeof part);
    if (number < 0) {
        if (!r->tolerant && !mod_name_equal(line->text, "type"))
            unknown_key(r, line->number, line->text);
        return;
    }
    key = mod_key_at(r->type, number, &base);
    if (r->unsafe)
        key = mod_key_open(key, &open);
    /* A family checks its own names, because each name is another key. */
    if (part[0] == 0 && mod_seen(&r->seen, key->name)) {
        message_name(why, sizeof why, "duplicate key", line->text, NULL);
        issue(r, line->number, why);
        return;
    }
    if (!mod_key_read(key, r->record + base, line->text, part, value, why, sizeof why)) {
        issue(r, line->number, why);
        return;
    }
    mod_seen_add(&r->seen, number);
}

/* ---- the type of a section ---- */

/* The type of the section that starts at the header "header". Return NULL when the key "type" is missing, wrong or there twice, with the line
 * and a text of the reason. "after" is the place after the header. */
static const ModType *section_type(const ModLines *after, int header, int *reason_line, char *why, size_t why_size)
{
    ModLines lines = *after;
    const ModType *type = NULL;
    ModLine line;

    *reason_line = header;
    snprintf(why, why_size, "missing key \"type\"");
    while (mod_line_next(&lines, &line) && !mod_line_is_header(&line)) {
        char *value;

        if (mod_line_is_comment(line.text))
            continue;
        value = mod_line_split(line.text);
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
    ModLines lines = {0};
    Reader r = {0};
    ModLine line;
    int mine = 0, any = 0;

    if (type == NULL || parse == NULL || text == NULL || length > MOD_FILE_MAX_BYTES)
        return -1;
    r.type = type;
    r.parse = parse;
    r.unsafe = parse->unsafe;
    r.record = malloc(type->record_size);
    if (r.record == NULL)
        return -1;
    lines.text = text;
    lines.length = length;
    while (mod_line_next(&lines, &line)) {
        if (mod_line_is_header(&line)) {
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
        if (mod_line_is_comment(line.text))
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
    return r.added;
}

/* ---- the records of all the mods ---- */

static char *entry_at(const ModTable *table, int number)
{
    return (char *)table->entries + (size_t)number * table->entry_size;
}

int mod_type_places(const ModType *type)
{
    return type->max_records + type->game_count;
}

int mod_type_number(const ModType *type, int place)
{
    return place < type->max_records ? type->first_number + place : place - type->max_records;
}

int mod_type_place(const ModType *type, int number)
{
    if (number >= 0 && number < type->game_count)
        return type->max_records + number;
    return number >= type->first_number && number < type->first_number + type->max_records ? number - type->first_number : -1;
}

/* Make room for a place. Return 0 for no memory. */
static int make_room(ModTable *table, int place)
{
    int room = table->room > 0 ? table->room : 16;
    char *entries;

    if (!table->grows || place < table->room)
        return 1;
    while (room <= place)
        room *= 2;
    if (room > table->type->max_records)
        room = table->type->max_records;
    entries = realloc(table->entries, (size_t)room * table->entry_size);
    if (entries == NULL)
        return 0;
    memset(entries + (size_t)table->room * table->entry_size, 0, (size_t)(room - table->room) * table->entry_size);
    table->entries = entries;
    table->room = room;
    return 1;
}

int mod_table_number(const ModTable *table, const char *mod, const char *name)
{
    int number;

    if (mod == NULL || name == NULL)
        return -1;
    if (mod_name_equal(mod, MOD_GAME)) {
        number = mod_game_find(table->type->game, name);
        return number < table->type->game_count ? number : -1;
    }
    number = mod_table_find(table, mod, name);
    return number >= 0 ? table->type->first_number + number : -1;
}

static void note(ModTable *table, int line, const char *section, const char *text)
{
    if (table->issue_count < MOD_TABLE_ISSUES) {
        char at[MOD_TABLE_ISSUE_SIZE];

        message_line(at, sizeof at, line, section, text);
        message_file(table->issues[table->issue_count], sizeof table->issues[0], "", MOD_RECORDS_NAME, at);
    }
    table->issue_count++;
}

int mod_table_find(const ModTable *table, const char *mod, const char *name)
{
    int i;

    if (mod == NULL || mod[0] == 0 || name == NULL)
        return -1;
    for (i = 0; i < table->count; i++)
        if (mod_name_equal(entry_at(table, i), mod) && mod_name_equal(entry_at(table, i) + table->record_at, name))
            return i;
    return -1;
}

/* Check the lines before the first section. Return 1 when the text has the format of this build. */
static int format_good(ModTable *table, ModLines lines)
{
    char why[MESSAGE_SIZE], expected[16];
    ModLine line;

    while (mod_line_next(&lines, &line) && !mod_line_is_header(&line)) {
        const char *value;

        if (line.problem || mod_line_is_comment(line.text))
            continue;
        value = mod_line_split(line.text);
        if (value == NULL || !mod_name_equal(line.text, "format"))
            continue;
        snprintf(expected, sizeof expected, "%d", MOD_RECORDS_FORMAT);
        if (strcmp(value, expected) == 0)
            return 1;
        message_value(why, sizeof why, "format", value, expected);
        note(table, line.number, "", why);
        return 0;
    }
    message_name(why, sizeof why, "missing key", "format", NULL);
    note(table, 0, "", why);
    return 0;
}

/* The section of a records file that is open. */
typedef struct Flat {
    Reader reader;
    ModParse parse;
    ModIssue first;
    ModTable *table;
    char mod[MOD_REF_SIZE], name[MOD_REF_SIZE], shown[MOD_REF_SIZE * 2];
    int number, has_number;
    int *seen; /* SEEN_MAX places of the records so far plus 1, each one at the hash of its name or after it. 0 is free */
} Flat;

#define SEEN_MAX 131072 /* a power of two, and more than the records of a type */

/* Remember a record of a mod. Return 0 when the mod already has a record with this name. */
static int is_new(Flat *f, int place)
{
    const char *name;
    unsigned at = 2166136261u;

    for (name = f->name; *name != 0; name++)
        at = (at ^ (unsigned char)(*name >= 'A' && *name <= 'Z' ? *name + 'a' - 'A' : *name)) * 16777619u;
    for (at = (at ^ at >> 16) % SEEN_MAX; f->seen[at] != 0; at = (at + 1) % SEEN_MAX) {
        const char *entry = entry_at(f->table, f->seen[at] - 1);

        if (mod_name_equal(entry, f->mod) && mod_name_equal(entry + f->table->record_at, f->name))
            return 0;
    }
    f->seen[at] = place + 1;
    return 1;
}

static void flat_open(Flat *f, ModLine *line)
{
    Reader *r = &f->reader;
    char why[MESSAGE_SIZE];
    char *s = line->text;
    const size_t n = strlen(s);

    f->has_number = 0;
    f->shown[0] = 0;
    r->unsafe = 0;
    f->parse.count = f->parse.issue_count = 0;
    r->open = r->bad = r->added = 0;
    r->line = line->number;
    if (n > 2 && s[n - 1] == ']')
        s[n - 1] = 0;
    else
        s[0] = 0;
    if (s[0] == 0 || strchr(s, ':') == NULL || !mod_ref_ok(s + 1) || !mod_ref_split(s + 1, "", f->mod, f->name, MOD_NAME_SIZE)) {
        message_invalid(why, sizeof why, "section header", s, "[mod:name]");
        note(f->table, line->number, "", why);
        return;
    }
    snprintf(f->shown, sizeof f->shown, "%s:%s", f->mod, f->name);
    memset(r->section, 0, sizeof r->section);
    snprintf(r->section, sizeof r->section, "%.*s", MOD_NAME_SIZE - 1, f->name);
    r->open = 1;
    start_record(r);
}

/* The lines about the record itself: its number, and the mark for values past the limits. Return 1 when the line is one of these. */
static int flat_mark(Flat *f, const ModLine *line)
{
    char text[MOD_LINE_MAX + 2], why[MESSAGE_SIZE], expected[MESSAGE_SIZE], *value, *end;
    const ModType *type = f->reader.type;
    long number;

    strcpy(text, line->text);
    value = mod_line_split(text);
    if (value != NULL && mod_name_equal(text, MOD_UNSAFE_KEY)) {
        f->reader.unsafe = mod_bool(value) == 1;
        return 1;
    }
    if (value == NULL || !mod_name_equal(text, "number"))
        return 0;
    number = strtol(value, &end, 10);
    if (f->has_number || value[0] < '0' || value[0] > '9' || *end != 0 || number > INT_MAX || mod_type_place(type, (int)number) < 0) {
        message_range(expected, sizeof expected, type->first_number, type->first_number + type->max_records - 1, 1);
        message_value(why, sizeof why, "number", value, expected);
        note(f->table, line->number, f->shown, why);
        f->reader.open = 0;
        return 1;
    }
    f->number = (int)number;
    f->has_number = 1;
    return 1;
}

/* Read the stand-in of the type in the place of the record. */
static void flat_stand_in(Flat *f)
{
    Reader *r = &f->reader;
    ModLines lines = {0};
    ModLine line;

    if (r->type->stand_in == NULL)
        return;
    lines.text = r->type->stand_in;
    lines.length = strlen(lines.text);
    r->open = 1;
    r->bad = r->unsafe = 0;
    start_record(r);
    while (mod_line_next(&lines, &line))
        read_key(r, &line);
    finish(r);
}

static void flat_close(Flat *f)
{
    Reader *r = &f->reader;
    ModTable *table = f->table;
    const ModType *type = r->type;
    const int game = mod_name_equal(f->mod, MOD_GAME);
    int start = 0, room = type->max_records, place;
    char *entry;

    if (!r->open)
        return;
    if (!f->has_number) {
        r->open = 0;
        note(table, r->line, f->shown, "missing key \"number\"");
        return;
    }
    finish(r);
    if (r->added == 0) {
        note(table, f->first.line, f->shown, f->first.text);
        /* A thing of the game stays as it is. */
        if (!game)
            flat_stand_in(f);
        if (r->added == 0)
            return;
    }
    place = mod_type_place(type, f->number);
    if (game) {
        start = mod_type_place(type, mod_table_number(table, f->mod, f->name));
        room = 1;
    } else if (type->room != NULL) {
        type->room(r->record, &start, &room);
    }
    if (start < 0 || place < start || place >= start + room) {
        note(table, r->line, f->shown, "number: not a number of this kind of record");
        return;
    }
    if (!make_room(table, place)) {
        note(table, r->line, f->shown, "out of memory");
        return;
    }
    entry = entry_at(table, place);
    if (entry[0] != 0 || (!game && !is_new(f, place))) {
        note(table, r->line, f->shown, entry[0] != 0 ? "number: another record already has it" : "duplicate section name");
        return;
    }
    strcpy(entry, f->mod);
    memcpy(entry + table->record_at, r->record, type->record_size);
    if (table->unsafe_at != 0)
        memcpy(entry + table->unsafe_at, &r->unsafe, sizeof r->unsafe);
    if (!game && place >= table->count)
        table->count = place + 1;
}

int mod_table_read(ModTable *table, const char *text, size_t length)
{
    const ModType *type = table->type;
    ModLines lines = {0};
    ModLine line;
    Flat f = {0};

    if (table->grows) {
        free(table->entries);
        table->entries = NULL;
        table->room = 0;
    } else {
        memset(table->entries, 0, (size_t)mod_type_places(type) * table->entry_size);
    }
    table->count = table->issue_count = 0;
    if (text == NULL || length == 0)
        return 0;
    if (length > CONTENT_RECORDS_MAX_BYTES) {
        note(table, 0, "", "file too large");
        return 0;
    }
    lines.text = text;
    lines.length = length;
    if (!format_good(table, lines))
        return 0;
    f.table = table;
    f.parse.records = malloc(type->record_size);
    f.parse.max = 1;
    f.parse.issues = &f.first;
    f.parse.max_issues = 1;
    f.reader.type = type;
    f.reader.parse = &f.parse;
    f.reader.record = malloc(type->record_size);
    f.reader.tolerant = 1;
    f.seen = calloc(SEEN_MAX, sizeof *f.seen);
    if (f.parse.records == NULL || f.reader.record == NULL || f.seen == NULL)
        note(table, 0, "", "out of memory");
    while (f.parse.records != NULL && f.reader.record != NULL && f.seen != NULL && mod_line_next(&lines, &line)) {
        if (mod_line_is_header(&line)) {
            char why[MESSAGE_SIZE];
            int reason_line;

            flat_close(&f);
            if (section_type(&lines, line.number, &reason_line, why, sizeof why) == type)
                flat_open(&f, &line);
        } else if (f.reader.open && line.problem) {
            issue(&f.reader, line.number, line.problem == 1 ? "line too long" : "line contains a null byte");
        } else if (f.reader.open && !mod_line_is_comment(line.text) && !flat_mark(&f, &line) && !f.reader.bad) {
            read_key(&f.reader, &line);
        }
    }
    flat_close(&f);
    free(f.seen);
    free(f.parse.records);
    free(f.reader.record);
    return table->count;
}
