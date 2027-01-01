/* From the files of all the mods to flat records. See mod_resolve.h. */
#include "mod_resolve.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input_records.h"
#include "map_place.h"
#include "mod_condition.h"
#include "mod_lines.h"
#include "mod_parts.h"

/* ---- memory ---- */

/* All the texts live as long as the result, so they come from blocks that go away together. */
typedef struct Block {
    struct Block *next;
    size_t used, size;
    double data[1];
} Block;

#define BLOCK_BYTES 65536
#define MARKED_TEXT_SIZE 1024

typedef struct Entry {
    const char *key;
    const char *value;
    char op;  /* '=', '*', '+' or '-' */
    int mod;  /* the mod that wrote it, or GAME */
    int line;
} Entry;

typedef struct Entries {
    Entry *items;
    int count, room;
} Entries;

typedef enum SectionKind { SECTION_RECORD, SECTION_PATCH, SECTION_TAG } SectionKind;

#define GAME (-1)

typedef struct Section {
    SectionKind kind;
    const ModType *type; /* NULL for a patch and a tag */
    int mod, source, line;
    const char *name;
    Entries own;
    const char *parent, *patch, *members; /* the values of the keys with these names, or NULL */
    Entries tags;                         /* the keys "tags" */
    int template_, remove, skip_missing;
    int bad;     /* 1: a message told why, and the section is left out */
    int built;   /* "flat" is ready */
    int grouped; /* "groups" is ready */
    int removed, changed;
    int unsafe; /* a mod with unsafe_limits=true wrote it, its parent or a patch of it */
    int target; /* of a patch: the number of the record, or -1 for a group */
    int from;   /* the number of the parent, or -1 */
    Entries flat;
    const char *groups;
    int next; /* the next section with the same hash of the name, or -1 */
} Section;

#define NAME_LISTS 65536 /* a power of two */

/* One thing in one group. A thing of the game can be in a group and have no section. */
typedef struct Member {
    const char *tag, *mod, *name, *type;
} Member;

typedef struct Work {
    const ModResolveInput *input;
    ModResolved *out;
    Block *blocks;
    Section *sections;
    int section_count, section_room;
    int *first_by_name; /* NAME_LISTS numbers: the newest section with this hash of the name, or -1 */
    int *patches;       /* the sections that are patches */
    int patch_count, patch_room;
    Member *members;
    int member_count, member_room;
    /* The file that is open, when it is the one of a building or a block: its name, the place that it gives to a section, and the names of its
     * sections. A section [lamp] of bar1.sbb is the record bar1.lamp, so the files of two buildings can have the same names. */
    char file_name[MOD_NAME_SIZE], file_place[MOD_REF_SIZE];
    const char **own_names;
    int own_count, own_room;
    int too_many; /* the message about MOD_SECTIONS_MAX is there */
    int failed;   /* no memory */
} Work;

static void *take(Work *w, size_t size)
{
    Block *b = w->blocks;
    void *place;

    size = (size + 7) & ~(size_t)7;
    if (b == NULL || b->size - b->used < size) {
        const size_t room = size > BLOCK_BYTES ? size : BLOCK_BYTES;

        b = malloc(sizeof *b + room);
        if (b == NULL) {
            w->failed = 1;
            return NULL;
        }
        b->next = w->blocks;
        b->used = 0;
        b->size = room;
        w->blocks = b;
    }
    place = (char *)b->data + b->used;
    b->used += size;
    return place;
}

/* With no memory the result is an empty text, and the end of the work gives NULL. */
static const char *keep(Work *w, const char *text)
{
    const size_t size = strlen(text) + 1;
    char *copy = take(w, size);

    return copy != NULL ? memcpy(copy, text, size) : "";
}

/* Make room for one more element of an array. Return 0 with no memory. */
static int grow(Work *w, void **items, int count, int *room, size_t size)
{
    void *grown;
    const int wanted = *room == 0 ? 16 : *room * 2;

    if (count < *room)
        return 1;
    grown = realloc(*items, (size_t)wanted * size);
    if (grown == NULL) {
        w->failed = 1;
        return 0;
    }
    *items = grown;
    *room = wanted;
    return 1;
}

static void add_entry(Work *w, Entries *list, const Entry *entry)
{
    if (list->count >= list->room) {
        const int room = list->room == 0 ? 8 : list->room * 2;
        Entry *items = take(w, (size_t)room * sizeof *items);

        if (items == NULL)
            return;
        if (list->count > 0)
            memcpy(items, list->items, (size_t)list->count * sizeof *items);
        list->items = items;
        list->room = room;
    }
    list->items[list->count++] = *entry;
}

/* ---- messages ---- */

static const char *mod_id(const Work *w, int mod)
{
    return mod == GAME ? MOD_GAME : w->input->packages[mod]->id;
}

int mod_texts_add(ModTexts *list, const char *text)
{
    /* The room is a power of two, so the count says when it is full. */
    if ((list->count & (list->count - 1)) == 0) {
        void *grown = realloc(list->items, (size_t)(list->count == 0 ? 1 : list->count * 2) * sizeof list->items[0]);

        if (grown == NULL)
            return 0;
        list->items = grown;
    }
    snprintf(list->items[list->count++], sizeof list->items[0], "%s", text);
    return 1;
}

static void add_text(Work *w, ModTexts *list, const char *text)
{
    if (!mod_texts_add(list, text))
        w->failed = 1;
}

const char *mod_source_name(const ModSource *source)
{
    const char *name = source->file, *at = source->file;
    const char *const folder = source->text != NULL ? "data/" : MOD_FOLDER "/";

    while ((at = strstr(at, folder)) != NULL) {
        if (at == source->file || at[-1] == '/')
            name = at;
        at++;
    }
    return name;
}

static void tell(Work *w, ModTexts *list, const Section *s, int line, const char *text)
{
    char at[MOD_TABLE_ISSUE_SIZE], full[MOD_TABLE_ISSUE_SIZE];

    /* No file has the text of the game, so a line of it says nothing to a person. */
    message_line(at, sizeof at, s->mod != GAME ? line : 0, s->name, text);
    message_file(full, sizeof full, mod_id(w, s->mod), s->source >= 0 ? mod_source_name(&w->input->sources[s->source]) : "", at);
    add_text(w, list, full);
}

static void issue(Work *w, Section *s, int line, const char *text)
{
    s->bad = 1;
    tell(w, &w->out->issues, s, line, text);
}

static void warn(Work *w, const Section *s, int line, const char *text)
{
    tell(w, &w->out->warnings, s, line, text);
}

/* ---- names ---- */

static int is_none(const char *value)
{
    return mod_name_equal(value, MOD_NONE);
}

/* The kinds of thing that have a name in the game and that a group can hold. */
static int game_has(const char *type, const char *name)
{
    int target;

    for (target = MOD_TARGET_ITEM; target < MOD_TARGET_COUNT; target++)
        if (strcmp(mod_target_name((ModTarget)target), type) == 0)
            return mod_game_find((ModTarget)target, name) >= 0;
    return 0;
}

/* The type of the thing of the game with this name, or NULL. */
static const char *game_type(const char *name)
{
    int target;

    for (target = MOD_TARGET_ITEM; target < MOD_TARGET_COUNT; target++)
        if (mod_game_find((ModTarget)target, name) >= 0)
            return mod_target_name((ModTarget)target);
    return NULL;
}

/* The number of the list that holds a name. Names that differ only in their case are the same. */
static unsigned name_list(const char *name)
{
    unsigned hash = 2166136261u;

    for (; *name != 0; name++)
        hash = (hash ^ (unsigned char)(*name >= 'A' && *name <= 'Z' ? *name + 'a' - 'A' : *name)) * 16777619u;
    return (hash ^ hash >> 16) & (NAME_LISTS - 1);
}

/* The record <mod>:<name>. "type" may be NULL, and "twin" then says that more than one type has the name. */
static int find_record(const Work *w, const char *mod, const char *name, const ModType *type, int *twin)
{
    int i, found = -1;

    if (twin != NULL)
        *twin = 0;
    for (i = w->first_by_name[name_list(name)]; i >= 0; i = w->sections[i].next) {
        const Section *s = &w->sections[i];

        if (s->kind != SECTION_RECORD || (type != NULL && s->type != type) || !mod_name_equal(s->name, name) || !mod_name_equal(mod_id(w, s->mod), mod))
            continue;
        if (found >= 0 && twin != NULL)
            *twin = 1;
        /* The list starts with the newest section, and the first one of the files counts. */
        found = i;
    }
    return found;
}

/* The issue of a name that leads to no record, with the closest name of the same mod. */
static void not_found(Work *w, Section *s, int line, const char *key, const char *kind, const char *ref, const char *mod, const char *name,
                      const ModType *type)
{
    char problem[MESSAGE_SIZE], text[MESSAGE_SIZE + 32], full[MESSAGE_NAME_SIZE];
    MessageMatch match;
    int i;

    message_match_start(&match, name);
    for (i = 0; i < w->section_count; i++)
        if (w->sections[i].kind == SECTION_RECORD && (type == NULL || w->sections[i].type == type) && mod_name_equal(mod_id(w, w->sections[i].mod), mod))
            message_match_add(&match, w->sections[i].name);
    if (match.best[0] != 0 && strchr(ref, ':') != NULL) {
        snprintf(full, sizeof full, "%s:%s", mod, match.best);
        snprintf(match.best, sizeof match.best, "%s", full);
    }
    message_not_found(problem, sizeof problem, kind, ref, &match, NULL);
    snprintf(text, sizeof text, "%s: %s", key, problem);
    issue(w, s, line, text);
}

/* The full name of a group: "#rifle" of the mod demo is "demo:rifle". Return 0 for a text that names no group. */
static int tag_name(const Work *w, const char *text, int mod, char out[MOD_REF_SIZE])
{
    char id[MOD_REF_SIZE], name[MOD_REF_SIZE];

    if (!mod_ref_ok(text) || is_none(text) || !mod_ref_split(text, mod_id(w, mod), id, name, sizeof id) || strlen(id) + strlen(name) + 2 > MOD_REF_SIZE)
        return 0;
    snprintf(out, MOD_REF_SIZE, "%s:%s", id, name);
    return 1;
}

/* A text that grows up to the longest value of a line. */
typedef struct Text {
    char bytes[MOD_LINE_MAX + 1];
    size_t used;
    int full;
} Text;

static void put(Text *t, const char *text)
{
    const size_t n = strlen(text);

    if (t->used + n >= sizeof t->bytes) {
        t->full = 1;
        return;
    }
    memcpy(t->bytes + t->used, text, n + 1);
    t->used += n;
}

static void put_item(Text *t, const char *text)
{
    if (t->used > 0)
        put(t, ",");
    put(t, text);
}

/* ---- the row of a key ---- */

static const ModKey *row_of(const ModType *type, const char *name)
{
    char part[MOD_NAME_SIZE];
    const int number = mod_key_find(type, name, part, sizeof part);

    return number >= 0 ? mod_key_at(type, number, NULL) : NULL;
}

/* The row that says what a value means: for a change of a key of another thing it is the row of that key. */
static const ModKey *value_row(const ModType *type, const char *name)
{
    char part[MOD_NAME_SIZE], op;
    const int number = mod_key_find(type, name, part, sizeof part);
    const ModKey *row = number >= 0 ? mod_key_at(type, number, NULL) : NULL;

    return row != NULL && row->kind == MOD_KEY_CHANGE ? mod_key_changed(row, part, &op) : row;
}

/* Say if the operator after a key is a part of its name: the game does the change later, on another thing. */
static int keeps_operator(const char *name)
{
    int t;

    for (t = 0; t < mod_type_count(); t++) {
        const ModKey *row = row_of(mod_type_at(t), name);

        if (row != NULL && row->kind == MOD_KEY_CHANGE)
            return 1;
    }
    return 0;
}

static int is_script_key(const char *key)
{
    return (key[0] == 'x' || key[0] == 'X') && key[1] == '.' && key[2] != 0;
}

static int is_list(const ModKey *row)
{
    return row->kind == MOD_KEY_NAMES || row->kind == MOD_KEY_FILES || (row->kind == MOD_KEY_WORDS && row->max > 1.0);
}

/* Say if a value has one or more numbers that a change can count with. */
static int is_curve(const ModKey *row)
{
    return row->kind == MOD_KEY_RANGE || row->kind == MOD_KEY_CURVE;
}

static int is_number(const ModKey *row)
{
    return row->kind == MOD_KEY_NUMBER || row->kind == MOD_KEY_WHOLE || row->kind == MOD_KEY_TIME;
}

/* Say if "none" takes the value of the parent away. For a name, a list and a word it is a value of its own. */
static int none_clears(const ModKey *row)
{
    return is_number(row) || is_curve(row) || row->kind == MOD_KEY_VEC3 || row->kind == MOD_KEY_COLOR || row->kind == MOD_KEY_COLORS ||
           row->kind == MOD_KEY_POINT ||
           ((row->kind == MOD_KEY_TEXT || row->kind == MOD_KEY_FILE || row->kind == MOD_KEY_FILES) && (row->flags & MOD_KEY_HIDE) == 0) ||
           (row->kind == MOD_KEY_CUSTOM && row->target == MOD_TARGET_NONE && (row->flags & MOD_KEY_HIDE) == 0);
}

/* The same for the key of a section. A change follows the rule of the key that it changes. */
static int none_clears_key(const ModType *type, const char *name)
{
    const ModKey *row = value_row(type, name);

    return row != NULL && none_clears(row);
}

/* Check one value of a section against the row of its key. Return 1, or 0 with a text in "why". */
static int check_value(const ModType *type, const Entry *e, int unsafe, int may_clear, char *why, size_t why_size)
{
    char part[MOD_NAME_SIZE], plain[MOD_LINE_MAX + 2];
    const int number = mod_key_find(type, e->key, part, sizeof part);
    size_t base = 0, i, n = 0;
    const ModKey *row = number >= 0 ? mod_key_at(type, number, &base) : NULL;
    ModKey open;
    double value;
    char *scratch;
    int good;

    if (row == NULL)
        return 0;
    if (unsafe)
        row = mod_key_open(row, &open);
    if (e->op == '*') {
        if (!is_number(row) && !is_curve(row) && row->kind != MOD_KEY_VEC3) {
            snprintf(why, why_size, "%s: *= requires a number", e->key);
            return 0;
        }
        if (mod_read_number(e->value, MOD_UNIT_NONE, -1e9, 1e9, &value))
            return 1;
        message_value(why, why_size, e->key, e->value, "a number");
        return 0;
    }
    if (e->op != '=' && !is_list(row)) {
        if (!is_number(row) && !is_curve(row)) {
            snprintf(why, why_size, "%s: %c= requires a number or a list", e->key, e->op);
            return 0;
        }
        if (mod_read_number(e->value, row->kind == MOD_KEY_TIME ? MOD_UNIT_TIME : row->unit, -1e9, 1e9, &value))
            return 1;
        message_value(why, why_size, e->key, e->value, "a number");
        return 0;
    }
    if (e->op == '=' && may_clear && none_clears_key(type, e->key) && is_none(e->value))
        return 1;
    /* The name of a group follows the rule of a name. */
    for (i = 0; e->value[i] != 0 && n + 1 < sizeof plain; i++)
        if (e->value[i] != '#' || row->kind != MOD_KEY_NAMES || (i > 0 && e->value[i - 1] != ',' && e->value[i - 1] != ' '))
            plain[n++] = e->value[i];
    plain[n] = 0;
    scratch = calloc(1, type->record_size);
    if (scratch == NULL) {
        snprintf(why, why_size, "out of memory");
        return 0;
    }
    /* The parent can have the other places of a list. So the value is checked as the first one, and add_result checks the whole list. */
    good = mod_key_read(row, scratch + base, e->key, (row->flags & MOD_KEY_PLACE) != 0 ? "0" : part, plain, why, why_size);
    free(scratch);
    return good;
}

/* Give each name of a value the id of the mod that wrote it, when the record is of another mod. */
static const char *value_for(Work *w, const ModKey *row, const char *value, int from, int to)
{
    const char *at = value;
    char one[MOD_REF_SIZE], full[MOD_REF_SIZE * 2], condition[CONDITION_SIZE * 2];
    Text out = {0};

    /* A condition that gets too long keeps its text, and the reader tells about a name that leads to nothing. */
    if (from != to && row != NULL && row->read == condition_read_key)
        return condition_add_mod(value, mod_id(w, from), condition, sizeof condition) ? keep(w, condition) : value;
    if (from != to && row != NULL && row->kind == MOD_KEY_TEXT) {
        char text[MARKED_TEXT_SIZE];

        return input_marks_add_mod(value, mod_id(w, from), text, sizeof text) ? keep(w, text) : value;
    }
    if (from == to || row == NULL || row->target == MOD_TARGET_NONE || is_none(value))
        return value;
    while (mod_list_next(&at, one, sizeof one)) {
        const int tag = one[0] == '#';

        if (strchr(one, ':') != NULL || (row->kind == MOD_KEY_NAMES && mod_key_is_word(row, one)))
            snprintf(full, sizeof full, "%s", one);
        else
            snprintf(full, sizeof full, "%s%s:%s", tag ? "#" : "", mod_id(w, from), one + tag);
        put_item(&out, full);
    }
    return keep(w, out.bytes);
}

/* ---- the names in the file of a building or a block ---- */

static int by_name(const void *a, const void *b)
{
    const char *x = *(const char *const *)a, *y = *(const char *const *)b;
    int p, q;

    do {
        p = (unsigned char)*x++;
        q = (unsigned char)*y++;
        p = p >= 'A' && p <= 'Z' ? p + 'a' - 'A' : p;
        q = q >= 'A' && q <= 'Z' ? q + 'a' - 'A' : q;
    } while (p != 0 && p == q);
    return p - q;
}

static int is_own_name(const Work *w, const char *name)
{
    return w->own_count > 0 && bsearch(&name, w->own_names, (size_t)w->own_count, sizeof *w->own_names, by_name) != NULL;
}

/* A name with no mod id leads first to a section of the same file, so "lamp" is the lamp of this building. */
static const char *own_names(Work *w, const char *value)
{
    const char *at = value;
    char one[MOD_REF_SIZE], plain[MOD_REF_SIZE], full[MOD_REF_SIZE * 2];
    Text out = {0};
    int any = 0;

    while (mod_list_next(&at, one, sizeof one)) {
        const int tag = one[0] == '#';

        strcpy(plain, one + tag);
        mod_name_weight(plain);
        if (is_own_name(w, plain)) {
            snprintf(full, sizeof full, "%s%s.%s", tag ? "#" : "", w->file_name, one + tag);
            any = 1;
        } else
            snprintf(full, sizeof full, "%s", one);
        put_item(&out, full);
    }
    return any && !out.full ? keep(w, out.bytes) : value;
}

/* Say if the value of a key is a list of names. */
static int has_names(const Section *s, const char *key)
{
    const ModKey *row;

    if (s->kind == SECTION_PATCH)
        return mod_name_equal(key, "patch");
    if (s->kind == SECTION_TAG)
        return mod_name_equal(key, "members");
    if (mod_name_equal(key, "parent"))
        return 1;
    row = is_script_key(key) ? NULL : value_row(s->type, key);
    return row != NULL && (row->target != MOD_TARGET_NONE || row->read == map_location_read_key);
}

/* A section in the file of a building or a block stands in that building, unless it says something else. */
static void add_home(Work *w, Section *s, const Entries *raw)
{
    const ModKey *row = s->kind == SECTION_RECORD && w->file_place[0] != 0 ? row_of(s->type, "location") : NULL;
    Entry home = {0};
    int i;

    if (row == NULL || (row->flags & MOD_KEY_HOME) == 0)
        return;
    for (i = 0; i < raw->count; i++)
        if (mod_name_equal(raw->items[i].key, "location"))
            return;
    home.key = "location";
    home.value = keep(w, w->file_place);
    home.op = '=';
    home.mod = s->mod;
    home.line = s->line;
    add_entry(w, &s->own, &home);
}

/* ---- the sections of a file ---- */

static const ModPackage *package_of(const Work *w, const char *id)
{
    int i;

    for (i = 0; i < w->input->package_count; i++)
        if (mod_name_equal(w->input->packages[i]->id, id))
            return w->input->packages[i];
    return NULL;
}

/* Put the value of an option in the place of $<name>. A "$" with no name after it is only a sign. */
static void put_options(Work *w, Section *s, Entry *e)
{
    const ModPackage *package = s->mod != GAME ? w->input->packages[s->mod] : NULL;
    const char *name = e->value + 1;
    const ModOption *option;
    char problem[MESSAGE_SIZE], text[MESSAGE_SIZE + MOD_NAME_SIZE];
    MessageMatch match;
    int i;

    if (package == NULL || e->value[0] != '$' || !mod_word_ok(name, MOD_OPTION_NAME_SIZE) || (name[0] >= '0' && name[0] <= '9'))
        return;
    option = mod_option_find(package, name);
    if (option != NULL && !option->player) {
        e->value = option->value;
        return;
    }
    if (option != NULL) {
        snprintf(text, sizeof text, "%s: option \"%s\" has side=player and cannot change the game", e->key, name);
    } else {
        message_match_start(&match, name);
        for (i = 0; i < package->option_count; i++)
            message_match_add(&match, package->options[i].name);
        message_not_found(problem, sizeof problem, "option", name, &match, NULL);
        snprintf(text, sizeof text, "%s: %s", e->key, problem);
    }
    issue(w, s, e->line, text);
}

#define IF_KEY "if"
#define IF_OPTION "option."
#define IF_MOD "mod."
#define IF_EXPECTED "option.<name>, !option.<name>, option.<name>>=3 or mod.<mod id>"

static int starts_with(const char *text, const char *start)
{
    char head[16];

    snprintf(head, sizeof head, "%.*s", (int)strlen(start), text);
    return mod_name_equal(head, start);
}

/* A comparison with the value of an option. "sign" is the place of the operator in the text. */
static int option_compares(const ModOption *option, const char *text, const char *sign, char *why, size_t why_size)
{
    const int equal = sign[1] == '=', number = option->kind == MOD_OPTION_INT || option->kind == MOD_OPTION_NUMBER;
    const char *right = sign + 1 + equal + strspn(sign + 1 + equal, " ");
    double have, limit = 0.0;
    int order;

    if (sign[0] == '=' || (sign[0] == '!' && equal)) {
        const int same = number ? mod_read_number(right, MOD_UNIT_NONE, -DBL_MAX, DBL_MAX, &limit) && strtod(option->value, NULL) == limit
                                : mod_name_equal(option->value, right);

        return same == (sign[0] == '=');
    }
    if (sign[0] == '!' || !number || !mod_read_number(right, MOD_UNIT_NONE, -DBL_MAX, DBL_MAX, &limit)) {
        message_value(why, why_size, IF_KEY, text, IF_EXPECTED);
        return -1;
    }
    have = strtod(option->value, NULL);
    order = have < limit ? -1 : have > limit;
    return (equal && order == 0) || order == (sign[0] == '<' ? -1 : 1);
}

/* One part of the key "if": option.sell, !option.sell, option.price>=700, mod.demo.guns, !mod.demo.guns. Return 1 or 0, or -1 with a text in "why". */
static int if_term(const Work *w, const ModPackage *package, const char *text, char *why, size_t why_size)
{
    const int not = text[0] == '!';
    const char *name = text + not, *sign = strpbrk(name, "=!<>");
    char wanted[MOD_REF_SIZE];
    const ModOption *option;

    name += strspn(name, " ");
    if (starts_with(name, IF_MOD) && mod_id_ok(name + strlen(IF_MOD)))
        return (package_of(w, name + strlen(IF_MOD)) != NULL) != not;
    if (!starts_with(name, IF_OPTION) || (not && sign != NULL)) {
        message_value(why, why_size, IF_KEY, text, IF_EXPECTED);
        return -1;
    }
    name += strlen(IF_OPTION);
    snprintf(wanted, sizeof wanted, "%.*s", (int)(sign != NULL ? (size_t)(sign - name) : strlen(name)), name);
    while (wanted[0] != 0 && wanted[strlen(wanted) - 1] == ' ')
        wanted[strlen(wanted) - 1] = 0;
    option = package != NULL ? mod_option_find(package, wanted) : NULL;
    if (option == NULL) {
        MessageMatch match;
        int i;

        message_match_start(&match, wanted);
        for (i = 0; package != NULL && i < package->option_count; i++)
            message_match_add(&match, package->options[i].name);
        snprintf(why, why_size, IF_KEY ": ");
        message_not_found(why + strlen(why), why_size - strlen(why), "option", wanted, &match, NULL);
        return -1;
    }
    if (option->player) {
        message_value(why, why_size, IF_KEY, text, "an option with side=server");
        return -1;
    }
    if (sign != NULL)
        return option_compares(option, text, sign, why, why_size);
    if (option->kind != MOD_OPTION_BOOL) {
        message_value(why, why_size, IF_KEY, text, "a comparison, because the option is not kind=bool");
        return -1;
    }
    return mod_bool(option->value) != not;
}

/* The grammar is the one of mod_condition.h: commas are "and", and | is "or" inside one part. */
static int if_true(const Work *w, const ModPackage *package, const char *value, char *why, size_t why_size)
{
    const char *at = value;
    char part[MOD_REF_SIZE];
    int all = 1;

    while (mod_list_next(&at, part, sizeof part)) {
        char *one = part;
        int any = 0;

        while (one != NULL) {
            char *next = strchr(one, '|');
            int is;

            if (next != NULL)
                *next++ = 0;
            one += strspn(one, " ");
            while (one[0] != 0 && one[strlen(one) - 1] == ' ')
                one[strlen(one) - 1] = 0;
            is = if_term(w, package, one, why, why_size);
            if (is < 0)
                return -1;
            any = any || is;
            one = next;
        }
        all = all && any;
    }
    return all;
}

/* The key that turns a section on or off. Return 1 when the key is this one. "on" gets 0 for a section that does not count. */
static int read_condition(Work *w, Section *s, const Entry *e, int *on)
{
    char why[MESSAGE_SIZE] = "";
    int result;

    if (!mod_name_equal(e->key, IF_KEY))
        return 0;
    result = if_true(w, s->mod != GAME ? w->input->packages[s->mod] : NULL, e->value, why, sizeof why);
    if (result < 0 || e->op != '=')
        issue(w, s, e->line, why[0] != 0 ? why : "a condition takes = only");
    *on = *on && result > 0;
    return 1;
}

static void unknown_key(Work *w, Section *s, const Entry *e, const ModType *type)
{
    static const char *const common[] = {"parent", "template", "tags", IF_KEY};
    static const char *const of_patch[] = {"patch", "remove", "if_missing", "tags", IF_KEY};
    static const char *const of_tag[] = {"members", IF_KEY};
    const char *const *more = s->kind == SECTION_RECORD ? common : s->kind == SECTION_PATCH ? of_patch : of_tag;
    const int more_count = s->kind == SECTION_RECORD ? MOD_COUNT(common) : s->kind == SECTION_PATCH ? MOD_COUNT(of_patch) : MOD_COUNT(of_tag);
    char why[MESSAGE_SIZE];
    MessageMatch match;
    int k;

    message_match_start(&match, e->key);
    for (k = 0; k < more_count; k++)
        message_match_add(&match, more[k]);
    for (k = 0; type != NULL && k < mod_key_count(type); k++)
        if (strchr(mod_key_at(type, k, NULL)->name, '<') == NULL)
            message_match_add(&match, mod_key_at(type, k, NULL)->name);
    message_name(why, sizeof why, "unknown key", e->key, &match);
    issue(w, s, e->line, why);
}

static void read_flag(Work *w, Section *s, const Entry *e, int *flag)
{
    char why[MESSAGE_SIZE];
    const int yes = mod_bool(e->value);

    if (yes < 0) {
        message_value(why, sizeof why, e->key, e->value, MESSAGE_EXPECT_BOOL);
        issue(w, s, e->line, why);
    }
    *flag = yes == 1;
}

/* The keys that the resolver uses up. Return 1 when the key is one of them. */
static int read_structure(Work *w, Section *s, const Entry *e)
{
    char why[MESSAGE_SIZE], tag[MOD_REF_SIZE], ref[MOD_REF_SIZE], id[MOD_REF_SIZE], name[MOD_REF_SIZE];
    const int record = s->kind == SECTION_RECORD, patch = s->kind == SECTION_PATCH;

    if ((record || patch) && mod_name_equal(e->key, "tags")) {
        const char *at = e->value;

        while (e->op != '*' && !(e->op == '=' && is_none(e->value)) && mod_list_next(&at, ref, sizeof ref))
            if (!tag_name(w, ref, s->mod, tag)) {
                message_value(why, sizeof why, e->key, e->value, "names with commas between them, or none");
                issue(w, s, e->line, why);
                break;
            }
        if (e->op == '*')
            issue(w, s, e->line, "tags: *= requires a number");
        add_entry(w, &s->tags, e);
        return 1;
    }
    if (e->op != '=')
        return 0;
    if (record && mod_name_equal(e->key, "parent")) {
        /* A type with a key "parent" of its own names a thing of the game in it. find_parent takes the key away when the thing has a record. */
        if (row_of(s->type, "parent") != NULL && mod_ref_split(e->value, "", id, name, sizeof id) && mod_name_equal(id, MOD_GAME)) {
            s->parent = s->mod != GAME ? e->value : NULL;
            return 0;
        }
        if (!mod_ref_ok(e->value) || is_none(e->value)) {
            snprintf(ref, sizeof ref, "%s name, mod:name or overrosa:name", s->type->name);
            message_value(why, sizeof why, e->key, e->value, ref);
            issue(w, s, e->line, why);
        }
        s->parent = e->value;
        return 1;
    }
    if (record && mod_name_equal(e->key, "template")) {
        read_flag(w, s, e, &s->template_);
        return 1;
    }
    if (patch && mod_name_equal(e->key, "patch")) {
        if (!mod_ref_ok(e->value + (e->value[0] == '#')) || is_none(e->value)) {
            message_value(why, sizeof why, e->key, e->value, "name, mod:name, overrosa:name or #tag");
            issue(w, s, e->line, why);
        }
        s->patch = e->value;
        return 1;
    }
    if (patch && mod_name_equal(e->key, "remove")) {
        read_flag(w, s, e, &s->remove);
        return 1;
    }
    if (patch && mod_name_equal(e->key, "if_missing")) {
        s->skip_missing = mod_name_equal(e->value, "skip");
        if (!s->skip_missing && !mod_name_equal(e->value, "error")) {
            message_value(why, sizeof why, e->key, e->value, "error or skip");
            issue(w, s, e->line, why);
        }
        return 1;
    }
    if (s->kind == SECTION_TAG && mod_name_equal(e->key, "members")) {
        s->members = e->value;
        return 1;
    }
    return 0;
}

/* The kind and the type of a section. Return 0 when the key "type" is missing, wrong or there twice. */
static int read_type(Work *w, Section *s, const Entries *raw)
{
    const char *names[32];
    char expected[MESSAGE_SIZE], why[MESSAGE_SIZE];
    const Entry *type = NULL;
    int i, n = 0;

    for (i = 0; i < raw->count; i++) {
        if (!mod_name_equal(raw->items[i].key, "type"))
            continue;
        if (type != NULL) {
            issue(w, s, raw->items[i].line, "duplicate key \"type\"");
            return 0;
        }
        type = &raw->items[i];
    }
    if (type == NULL) {
        issue(w, s, s->line, "missing key \"type\"");
        return 0;
    }
    s->type = mod_type_find(type->value);
    if (s->type != NULL)
        s->kind = SECTION_RECORD;
    else if (mod_name_equal(type->value, "patch"))
        s->kind = SECTION_PATCH;
    else if (mod_name_equal(type->value, "tag"))
        s->kind = SECTION_TAG;
    else {
        for (i = 0; i < mod_type_count() && n < 30; i++)
            names[n++] = mod_type_at(i)->name;
        names[n++] = "patch";
        names[n++] = "tag";
        message_list(expected, sizeof expected, names, n);
        message_value(why, sizeof why, "type", type->value, expected);
        issue(w, s, type->line, why);
        return 0;
    }
    return 1;
}

/* A second section with the same name. The names of the patches, of the groups and of each type are lists of their own. */
static int is_duplicate(const Work *w, const Section *s)
{
    int i;

    for (i = w->first_by_name[name_list(s->name)]; i >= 0; i = w->sections[i].next) {
        const Section *other = &w->sections[i];

        if (other->mod == s->mod && other->kind == s->kind && other->type == s->type && mod_name_equal(other->name, s->name))
            return 1;
    }
    return 0;
}

/* Put a section that is whole in the list. The keys of a patch wait for the type of their target. */
static void add_section(Work *w, Section *s, const Entries *raw)
{
    char why[MESSAGE_SIZE];
    int i, k, on = 1;

    if (s->bad || !read_type(w, s, raw))
        return;
    /* The conditions come first: a section that does not count gives no message about its values. */
    for (i = 0; i < raw->count; i++)
        read_condition(w, s, &raw->items[i], &on);
    if (!on)
        return;
    for (i = 0; i < raw->count; i++) {
        Entry e = raw->items[i];

        for (k = 0; k < i; k++)
            if (raw->items[k].op == e.op && mod_name_equal(raw->items[k].key, e.key))
                break;
        if (k < i) {
            message_name(why, sizeof why, "duplicate key", e.key, NULL);
            issue(w, s, e.line, why);
            continue;
        }
        if (mod_name_equal(e.key, "type") || mod_name_equal(e.key, IF_KEY))
            continue;
        if (e.op != '=' && keeps_operator(e.key)) {
            snprintf(why, sizeof why, "%s%c", e.key, e.op);
            e.key = keep(w, why);
            e.op = '=';
        }
        put_options(w, s, &e);
        if (w->own_count > 0 && has_names(s, e.key))
            e.value = own_names(w, e.value);
        if (read_structure(w, s, &e))
            continue;
        if (s->kind == SECTION_TAG || (s->kind == SECTION_RECORD && !is_script_key(e.key) && row_of(s->type, e.key) == NULL)) {
            unknown_key(w, s, &e, s->type);
            continue;
        }
        if (s->kind == SECTION_RECORD && !is_script_key(e.key) && !check_value(s->type, &e, s->unsafe, 1, why, sizeof why))
            issue(w, s, e.line, why);
        add_entry(w, &s->own, &e);
    }
    add_home(w, s, raw);
    if (s->kind == SECTION_PATCH && s->patch == NULL)
        issue(w, s, s->line, "missing key \"patch\"");
    if (s->kind == SECTION_TAG && s->members == NULL)
        issue(w, s, s->line, "missing key \"members\"");
    if (is_duplicate(w, s)) {
        issue(w, s, s->line, "duplicate section name in this mod");
        return;
    }
    if (w->section_count >= MOD_SECTIONS_MAX) {
        if (!w->too_many)
            issue(w, s, s->line, "too many sections in the mods");
        w->too_many = 1;
        return;
    }
    if (!grow(w, (void **)&w->sections, w->section_count, &w->section_room, sizeof *w->sections) ||
        (s->kind == SECTION_PATCH && !grow(w, (void **)&w->patches, w->patch_count, &w->patch_room, sizeof *w->patches)))
        return;
    if (s->kind == SECTION_PATCH)
        w->patches[w->patch_count++] = w->section_count;
    s->next = w->first_by_name[name_list(s->name)];
    w->first_by_name[name_list(s->name)] = w->section_count;
    w->sections[w->section_count++] = *s;
}

static void start_section(Work *w, Section *s, int mod, int source, ModLine *line)
{
    const size_t n = strlen(line->text);
    char why[MESSAGE_SIZE], name[MOD_LINE_MAX + MOD_NAME_SIZE + 2];

    memset(s, 0, sizeof *s);
    s->mod = mod;
    s->unsafe = mod != GAME && w->input->packages[mod]->unsafe_limits;
    s->source = source;
    s->line = line->number;
    s->name = "";
    s->target = s->from = -1;
    if (line->problem) {
        issue(w, s, line->number, line->problem == 1 ? "line too long" : "line contains a null byte");
        return;
    }
    if (n < 3 || line->text[n - 1] != ']') {
        message_invalid(why, sizeof why, "section header", line->text, MESSAGE_EXPECT_HEADER);
        issue(w, s, line->number, why);
        return;
    }
    line->text[n - 1] = 0;
    snprintf(name, sizeof name, "%s%s%s", w->file_name, w->file_name[0] != 0 ? "." : "", line->text + 1);
    if (strlen(name) >= MOD_NAME_SIZE || !mod_name_ok(name) || !mod_name_ok(line->text + 1)) {
        message_invalid(why, sizeof why, "section name", line->text + 1, MESSAGE_EXPECT_NAME);
        issue(w, s, line->number, why);
        return;
    }
    s->name = keep(w, name);
}

/* Take the names of the sections before the keys, because a key can name a section that comes later. */
static void read_own_names(Work *w, const char *text, size_t length)
{
    ModLines lines = {0};
    ModLine line;

    lines.text = text;
    lines.length = length;
    w->own_count = 0;
    while (w->file_name[0] != 0 && mod_line_next(&lines, &line)) {
        const size_t n = strlen(line.text);

        if (!mod_line_is_header(&line) || line.problem || n < 3 || line.text[n - 1] != ']' || w->own_count >= MOD_SECTIONS_MAX)
            continue;
        line.text[n - 1] = 0;
        if (grow(w, (void **)&w->own_names, w->own_count, &w->own_room, sizeof *w->own_names))
            w->own_names[w->own_count++] = keep(w, line.text + 1);
    }
    if (w->own_count > 0)
        qsort(w->own_names, (size_t)w->own_count, sizeof *w->own_names, by_name);
}

static void read_file(Work *w, int mod, int source, const char *text, size_t length)
{
    ModLines lines = {0};
    ModLine line;
    Section s = {0};
    Entries raw = {0};
    int open = 0, outside = 0;

    s.mod = mod;
    s.source = source;
    s.name = "";
    lines.text = text;
    lines.length = length;
    w->file_name[0] = w->file_place[0] = 0;
    if (source >= 0 && w->input->sources[source].text != NULL && !map_file_place(w->input->sources[source].file, w->file_name, w->file_place)) {
        issue(w, &s, 0, "the name of a map file with records cannot have a space or a dot");
        return;
    }
    read_own_names(w, text, length);
    while (mod_line_next(&lines, &line)) {
        char why[MESSAGE_SIZE], shown[MOD_LINE_MAX + 2];
        Entry e = {0};
        char *value;
        size_t n;

        if (mod_line_is_header(&line)) {
            if (open)
                add_section(w, &s, &raw);
            memset(&raw, 0, sizeof raw);
            start_section(w, &s, mod, source, &line);
            open = 1;
            continue;
        }
        if (line.problem) {
            issue(w, &s, line.number, line.problem == 1 ? "line too long" : "line contains a null byte");
            continue;
        }
        if (mod_line_is_comment(line.text) || (open && s.bad))
            continue;
        if (!open) {
            if (!outside)
                issue(w, &s, line.number, "key outside of a section");
            outside = 1;
            continue;
        }
        strcpy(shown, line.text);
        value = mod_line_split(line.text);
        if (value == NULL || line.text[0] == 0) {
            message_invalid(why, sizeof why, "line", shown, MESSAGE_EXPECT_LINE);
            issue(w, &s, line.number, why);
            continue;
        }
        n = strlen(line.text);
        e.op = '=';
        if (n > 1 && (line.text[n - 1] == '*' || line.text[n - 1] == '+' || line.text[n - 1] == '-')) {
            e.op = line.text[n - 1];
            for (n--; n > 0 && (line.text[n - 1] == ' ' || line.text[n - 1] == '\t'); n--)
                ;
            line.text[n] = 0;
        }
        e.key = keep(w, line.text);
        e.value = keep(w, value);
        e.mod = mod;
        e.line = line.number;
        add_entry(w, &raw, &e);
    }
    if (open)
        add_section(w, &s, &raw);
}

/* ---- the groups ---- */

/* Change a list of names or of words: "=" gives a new list, "+=" adds and "-=" takes away. */
static const char *change_list(Work *w, const char *now, const char *value, char op, int *full)
{
    const char *at = op == '=' ? "" : is_none(now) ? "" : now;
    char one[MOD_REF_SIZE], other[MOD_REF_SIZE];
    Text out = {0};

    while (mod_list_next(&at, one, sizeof one)) {
        const char *in = value;
        char plain[MOD_REF_SIZE];
        int there = 0;

        /* A name goes away with its weight. */
        strcpy(plain, one);
        mod_name_weight(plain);
        while (op == '-' && mod_list_next(&in, other, sizeof other))
            there = there || mod_name_equal(one, other) || mod_name_equal(plain, other);
        if (!there)
            put_item(&out, one);
    }
    at = value;
    while (op != '-' && !is_none(value) && mod_list_next(&at, one, sizeof one)) {
        const char *in = out.bytes;
        int there = 0;

        while (mod_list_next(&in, other, sizeof other))
            there = there || mod_name_equal(one, other);
        if (!there)
            put_item(&out, one);
    }
    if (out.full && full != NULL)
        *full = 1;
    return keep(w, out.bytes);
}

static const char *full_tags(Work *w, const char *value, int mod)
{
    const char *at = value;
    char one[MOD_REF_SIZE], full[MOD_REF_SIZE];
    Text out = {0};

    while (!is_none(value) && mod_list_next(&at, one, sizeof one))
        if (tag_name(w, one, mod, full))
            put_item(&out, full);
    return keep(w, out.bytes);
}

static const char *change_tags(Work *w, const char *now, const Entries *changes)
{
    static const char order[] = "=+-";
    int i, k;

    for (k = 0; order[k] != 0; k++)
        for (i = 0; i < changes->count; i++)
            if (changes->items[i].op == order[k])
                now = change_list(w, now, full_tags(w, changes->items[i].value, changes->items[i].mod), order[k], NULL);
    return now;
}

static Entry *find_entry(const Entries *list, const char *key)
{
    int i;

    for (i = 0; i < list->count; i++)
        if (mod_name_equal(list->items[i].key, key))
            return &list->items[i];
    return NULL;
}

static void drop_entry(Entries *list, const char *key)
{
    Entry *e = find_entry(list, key);

    if (e == NULL)
        return;
    memmove(e, e + 1, (size_t)(list->items + list->count - (e + 1)) * sizeof *e);
    list->count--;
}

static void find_parent(Work *w, Section *s)
{
    char mod[MOD_REF_SIZE], name[MOD_REF_SIZE];
    int number;

    if (s->parent == NULL || s->bad || !mod_ref_split(s->parent, mod_id(w, s->mod), mod, name, sizeof mod))
        return;
    number = find_record(w, mod, name, s->type, NULL);
    if (number >= 0) {
        s->from = number;
        /* The value comes from the parent, with the changes of the patches. */
        drop_entry(&s->own, "parent");
    } else if (find_entry(&s->own, "parent") != NULL) {
        return;
    } else if (mod_name_equal(mod, MOD_GAME) && game_has(s->type->name, name)) {
        char why[MESSAGE_SIZE];

        snprintf(why, sizeof why, "parent: %s \"%s\" cannot be a parent", s->type->name, s->parent);
        issue(w, s, s->line, why);
    } else
        not_found(w, s, s->line, "parent", s->type->name, s->parent, mod, name, s->type);
}

/* Walk up from a record. After this check a visit of the parents has an end, and it is short. */
static void check_levels(Work *w, int number)
{
    int at = w->sections[number].from, level = 0;

    /* A thing of the game has no parent, and it is not a level. */
    for (; at >= 0 && at != number && w->sections[at].mod != GAME && level <= MOD_PARENT_LEVELS; at = w->sections[at].from)
        level++;
    if (at == number)
        issue(w, &w->sections[number], w->sections[number].line, "parent: circular reference");
    else if (level > MOD_PARENT_LEVELS)
        issue(w, &w->sections[number], w->sections[number].line, "parent: too many levels (max 4)");
}

/* The parent of a record, or NULL. A record with an issue has none, so a circle ends here. */
static Section *parent_of(const Work *w, const Section *s)
{
    return s->bad || s->from < 0 ? NULL : &w->sections[s->from];
}

/* The groups of a record: the ones of its parent, its own ones, and the changes of the patches that name it. */
static const char *groups_of(Work *w, Section *s)
{
    Section *parent;
    int i;

    if (s->grouped)
        return s->groups;
    parent = parent_of(w, s);
    s->groups = parent != NULL ? groups_of(w, parent) : "";
    s->groups = change_tags(w, s->groups, &s->tags);
    for (i = 0; i < w->patch_count; i++) {
        const Section *p = &w->sections[w->patches[i]];

        if (!p->bad && p->target >= 0 && &w->sections[p->target] == s)
            s->groups = change_tags(w, s->groups, &p->tags);
    }
    s->grouped = 1;
    return s->groups;
}

static void add_member(Work *w, const char *tag, const char *mod, const char *name, const char *type)
{
    int i;

    for (i = 0; i < w->member_count; i++)
        if (mod_name_equal(w->members[i].tag, tag) && mod_name_equal(w->members[i].name, name) && mod_name_equal(w->members[i].mod, mod) &&
            strcmp(w->members[i].type, type) == 0)
            return;
    if (grow(w, (void **)&w->members, w->member_count, &w->member_room, sizeof *w->members)) {
        Member *m = &w->members[w->member_count++];

        m->tag = keep(w, tag);
        m->mod = keep(w, mod);
        m->name = keep(w, name);
        m->type = type;
    }
}

/* The members of a section with type=tag. */
static void read_members(Work *w, Section *s)
{
    const char *at = s->members;
    char one[MOD_REF_SIZE], mod[MOD_REF_SIZE], name[MOD_REF_SIZE], tag[MOD_REF_SIZE], why[MESSAGE_SIZE];

    if (!tag_name(w, s->name, s->mod, tag))
        return;
    while (mod_list_next(&at, one, sizeof one)) {
        int twin, number;

        if (!mod_ref_ok(one) || is_none(one) || !mod_ref_split(one, mod_id(w, s->mod), mod, name, sizeof mod)) {
            message_value(why, sizeof why, "members", s->members, "names with commas between them");
            issue(w, s, s->line, why);
            return;
        }
        number = find_record(w, mod, name, NULL, &twin);
        if (twin) {
            snprintf(why, sizeof why, "members: \"%s\" is the name of more than one type", one);
            issue(w, s, s->line, why);
        } else if (number >= 0) {
            add_member(w, tag, mod, name, w->sections[number].type->name);
        } else if (mod_name_equal(mod, MOD_GAME) && game_type(name) != NULL) {
            add_member(w, tag, MOD_GAME, name, game_type(name));
        } else if (package_of(w, mod) != NULL || mod_name_equal(mod, MOD_GAME)) {
            /* A member of a mod that is not there is normal: the group can name things of many mods. */
            not_found(w, s, s->line, "members", "thing", one, mod, name, NULL);
        }
    }
}

static int in_group(const Work *w, const Section *s, const char *tag)
{
    int i;

    for (i = 0; i < w->member_count; i++)
        if (mod_name_equal(w->members[i].tag, tag) && mod_name_equal(w->members[i].name, s->name) && mod_name_equal(w->members[i].mod, mod_id(w, s->mod)) &&
            strcmp(w->members[i].type, s->type->name) == 0)
            return 1;
    return 0;
}

/* ---- the patches ---- */

/* Find the record of a patch that names one thing. */
static void find_target(Work *w, Section *p)
{
    char mod[MOD_REF_SIZE], name[MOD_REF_SIZE], why[MESSAGE_SIZE];
    int twin;

    if (p->patch[0] == '#' || !mod_ref_split(p->patch, mod_id(w, p->mod), mod, name, sizeof mod))
        return;
    p->target = find_record(w, mod, name, NULL, &twin);
    if (twin) {
        snprintf(why, sizeof why, "patch: \"%s\" is the name of more than one type", p->patch);
        issue(w, p, p->line, why);
    } else if (p->target < 0 && p->skip_missing) {
        p->bad = 1;
    } else if (p->target < 0 && mod_name_equal(mod, MOD_GAME) && game_type(name) != NULL) {
        snprintf(why, sizeof why, "patch: %s \"%s\" cannot be changed", game_type(name), p->patch);
        issue(w, p, p->line, why);
    } else if (p->target < 0) {
        not_found(w, p, p->line, "patch", "thing", p->patch, mod, name, NULL);
    } else if (w->sections[p->target].bad) {
        /* The message of the record is enough. */
        p->bad = 1;
    } else if (p->remove && w->sections[p->target].mod == GAME) {
        issue(w, p, p->line, "remove: a thing of the game cannot be removed, use shop=none to take it out of the shops");
    }
}

static int patch_matches(const Work *w, const Section *p, int record)
{
    char tag[MOD_REF_SIZE];

    if (p->kind != SECTION_PATCH || p->bad)
        return 0;
    if (p->target >= 0)
        return p->target == record;
    return p->patch[0] == '#' && tag_name(w, p->patch + 1, p->mod, tag) && in_group(w, &w->sections[record], tag);
}

/* Check the keys of a patch against the type of each record that it changes. */
static void check_patch(Work *w, int number)
{
    Section *p = &w->sections[number];
    char why[MESSAGE_SIZE];
    int i, k, any = 0;

    for (i = 0; i < w->section_count && !p->bad; i++) {
        const Section *s = &w->sections[i];

        if (s->kind != SECTION_RECORD || !patch_matches(w, p, i))
            continue;
        any = 1;
        for (k = 0; k < p->own.count && !p->bad; k++) {
            const Entry *e = &p->own.items[k];

            if (is_script_key(e->key))
                continue;
            if (row_of(s->type, e->key) == NULL)
                unknown_key(w, p, e, s->type);
            else if (!check_value(s->type, e, p->unsafe, 1, why, sizeof why))
                issue(w, p, e->line, why);
        }
    }
    if (p->bad || p->target >= 0)
        return;
    if (p->tags.count > 0)
        issue(w, p, p->tags.items[0].line, "tags: requires a patch of one thing, not of a tag");
    else if (!any && !p->skip_missing) {
        message_not_found(why, sizeof why, "tag", p->patch, NULL, NULL);
        snprintf(why + strlen(why), sizeof why - strlen(why), " or has no members");
        issue(w, p, p->line, why);
    }
}

/* ---- the values ---- */

static double limited(double value, const ModKey *row, int *over)
{
    if (value < row->min || value > row->max)
        *over = 1;
    return value < row->min ? row->min : value > row->max ? row->max : value;
}

/* The room of a changed value: a curve can have two numbers in each place. */
#define NUMBER_SIZE (MOD_CURVE_MAX * 40)

/* The same for each number of a range or a curve. */
static int change_curve(const ModKey *row, const char *now, char op, double by, char out[NUMBER_SIZE], int *over)
{
    ModCurve curve;
    size_t used = 0;
    int i, k;

    if (!mod_read_curve(now, row->unit, -1e9, 1e9, &curve))
        return 0;
    for (i = 0; i < curve.count; i++) {
        double ends[2] = {curve.values[i].low, curve.values[i].high};

        for (k = 0; k < 2; k++)
            ends[k] = limited(op == '*' ? ends[k] * by : op == '+' ? ends[k] + by : ends[k] - by, row, over);
        /* A factor below 0 turns the range around. */
        used += (size_t)snprintf(out + used, NUMBER_SIZE - used, "%s%.7g", i > 0 ? " > " : "", ends[0] < ends[1] ? ends[0] : ends[1]);
        if (ends[0] != ends[1])
            used += (size_t)snprintf(out + used, NUMBER_SIZE - used, "..%.7g", ends[0] < ends[1] ? ends[1] : ends[0]);
    }
    return 1;
}

/* Work out "*=", "+=" and "-=" of a number. The result has the unit of the game, which a number with no unit has. */
static int change_number(const ModKey *row, const char *now, const Entry *e, char out[NUMBER_SIZE], int *over)
{
    const ModUnit unit = row->kind == MOD_KEY_TIME ? MOD_UNIT_TIME : row->unit;
    double value, by;
    float three[3];

    if (!mod_read_number(e->value, e->op == '*' ? MOD_UNIT_NONE : unit, -1e9, 1e9, &by))
        return 0;
    if (is_curve(row))
        return change_curve(row, now, e->op, by, out, over);
    if (row->kind == MOD_KEY_VEC3) {
        if (!mod_read_vec3(now, unit, -1e9, 1e9, three))
            return 0;
        snprintf(out, NUMBER_SIZE, "%.9g, %.9g, %.9g", limited(three[0] * by, row, over), limited(three[1] * by, row, over), limited(three[2] * by, row, over));
        return 1;
    }
    if (!mod_read_number(now, unit, -1e9, 1e9, &value))
        return 0;
    value = e->op == '*' ? value * by : e->op == '+' ? value + by : value - by;
    if (row->kind != MOD_KEY_NUMBER)
        value = floor(value + 0.5);
    snprintf(out, NUMBER_SIZE, "%.9g", limited(value, row, over));
    return 1;
}

/* Say if a value of the game is past the limits of its row. */
static int past_limits(const ModKey *row, const char *value)
{
    const ModUnit unit = row->kind == MOD_KEY_TIME ? MOD_UNIT_TIME : row->unit;
    double number;

    return (row->flags & MOD_KEY_PLAY) != 0 && mod_read_number(value, unit, -MOD_NUMBER_MAX, MOD_NUMBER_MAX, &number) &&
           (number < row->min || number > row->max);
}

/* Put one change in the values of a record. "from" is the section that has the change. */
static void change(Work *w, const Section *s, Entries *list, const Section *from, const Entry *e)
{
    const ModKey *row = is_script_key(e->key) ? NULL : row_of(s->type, e->key);
    Entry *now = find_entry(list, e->key);
    const char *before = now != NULL ? now->value : row != NULL && row->standard != NULL ? row->standard : NULL;
    const char *value = value_for(w, row != NULL ? value_row(s->type, e->key) : NULL, e->value, e->mod, s->mod);
    char number[NUMBER_SIZE], why[MESSAGE_SIZE], expected[MESSAGE_SIZE];
    ModKey open;
    const ModKey *limits = row != NULL && s->unsafe ? mod_key_open(row, &open) : row;
    int over = 0, full = 0;

    if (e->op != '=') {
        if (row == NULL) {
            snprintf(why, sizeof why, "%s: a key of a script takes = only", e->key);
            warn(w, from, e->line, why);
            return;
        }
        if (is_list(row)) {
            value = change_list(w, before != NULL ? before : "", value, e->op, &full);
            if (value[0] == 0)
                value = MOD_NONE;
            if (full) {
                snprintf(why, sizeof why, "%s: the list is too long, the last names are left out", e->key);
                warn(w, from, e->line, why);
            }
        } else if (before == NULL || !change_number(limits, before, e, number, &over)) {
            /* A group can hold a thing with no such value. */
            if (from->kind == SECTION_PATCH && from->target < 0)
                return;
            snprintf(why, sizeof why, "%s: %c= requires a value in %s:%s", e->key, e->op, mod_id(w, s->mod), s->name);
            warn(w, from, e->line, why);
            return;
        } else {
            value = keep(w, number);
        }
        if (over) {
            mod_key_expected(limits, expected, sizeof expected);
            snprintf(why, sizeof why, "%s: the result for %s:%s is limited to %s, expected %.150s", e->key, mod_id(w, s->mod), s->name, value, expected);
            warn(w, from, e->line, why);
        }
    }
    /* The owner finds the mod that breaks the physics with this line. */
    if (row != NULL && s->unsafe && past_limits(row, value)) {
        mod_key_expected(row, expected, sizeof expected);
        snprintf(why, sizeof why, "%s: \"%.40s\" for %s:%s exceeds the limit (%.120s)", e->key, value, mod_id(w, s->mod), s->name, expected);
        warn(w, from, e->line, why);
    }
    if (from->kind == SECTION_PATCH && (before == NULL || strcmp(before, value) != 0)) {
        char text[MOD_TABLE_ISSUE_SIZE];

        snprintf(text, sizeof text, "%s: [%s] %s:%s: %s: %.100s to %.100s", mod_id(w, from->mod), from->name, mod_id(w, s->mod), s->name, e->key,
                 before != NULL ? before : MOD_NONE, value);
        add_text(w, &w->out->changes, text);
    }
    if (e->op == '=' && row != NULL && none_clears_key(s->type, e->key) && is_none(value)) {
        drop_entry(list, e->key);
        return;
    }
    if (now != NULL) {
        now->value = value;
        now->mod = s->mod;
        now->line = e->line;
    } else {
        Entry added = *e;

        added.op = '=';
        added.value = value;
        added.mod = s->mod;
        add_entry(w, list, &added);
    }
}

/* The keys that a record does not take from its parent. */
static int is_copied(const char *key)
{
    return !mod_name_equal(key, "title") && !mod_name_equal(key, "price") && !mod_name_equal(key, "shop");
}

/* Say if the value of a key already has the change of a patch, because it comes from a parent that has it. A group can hold a record and its
 * parent, and "*=2" must not count two times. */
static int has_change(const Work *w, int record, const Section *patch, const char *key)
{
    const Section *s = &w->sections[record];
    int i;

    if (s->from < 0 || !is_copied(key))
        return 0;
    for (i = 0; i < s->own.count; i++)
        if (s->own.items[i].op == '=' && mod_name_equal(s->own.items[i].key, key))
            return 0;
    return patch_matches(w, patch, s->from) || has_change(w, s->from, patch, key);
}

/* Put the changes of one patch or more in a record, in the order "=", "*=", "+=", "-=". */
static void change_all(Work *w, int record, Entries *list, const int *patches, int count)
{
    static const char order[] = "=*+-";
    const Section *s = &w->sections[record];
    int k, p, i;

    for (k = 0; order[k] != 0; k++)
        for (p = 0; p < count; p++) {
            const Section *from = &w->sections[patches[p]];

            for (i = 0; i < from->own.count; i++) {
                const Entry *e = &from->own.items[i];
                int q;

                if (e->op != order[k] || (from->kind == SECTION_PATCH && has_change(w, record, from, e->key)))
                    continue;
                for (q = 0; order[k] == '=' && q < p; q++) {
                    const Section *earlier = &w->sections[patches[q]];
                    const Entry *other = find_entry(&earlier->own, e->key);
                    char why[MESSAGE_SIZE];

                    if (other == NULL || other->op != '=' || earlier->mod == from->mod)
                        continue;
                    snprintf(why, sizeof why, "%s: mod \"%s\" also sets it for %s:%s, this value wins", e->key, mod_id(w, earlier->mod), mod_id(w, s->mod),
                             s->name);
                    warn(w, from, e->line, why);
                }
                change(w, s, list, from, e);
            }
        }
}

/* The values of a record with the ones of its parent and the changes of its patches. */
static void build(Work *w, int number)
{
    Section *s = &w->sections[number], *parent;
    int i, count = 0;
    int *patches;

    if (s->built || s->bad)
        return;
    parent = parent_of(w, s);
    if (parent != NULL) {
        build(w, s->from);
        /* The message about the parent is enough. */
        if (parent->bad)
            s->bad = 1;
        for (i = 0; !s->bad && i < parent->flat.count; i++) {
            Entry e = parent->flat.items[i];

            if (!is_copied(e.key))
                continue;
            e.value = value_for(w, is_script_key(e.key) ? NULL : value_row(s->type, e.key), e.value, parent->mod, s->mod);
            e.mod = s->mod;
            add_entry(w, &s->flat, &e);
        }
    }
    if (s->bad)
        return;
    if (parent != NULL && parent->unsafe)
        s->unsafe = 1;
    patches = malloc(((size_t)w->patch_count + 1) * sizeof *patches);
    if (patches == NULL) {
        w->failed = 1;
        return;
    }
    for (i = 0; i < w->patch_count; i++) {
        const Section *p = &w->sections[w->patches[i]];

        if (patch_matches(w, p, number)) {
            patches[count++] = w->patches[i];
            s->changed = 1;
            s->removed = s->removed || p->remove;
            s->unsafe = s->unsafe || p->unsafe;
        }
    }
    change_all(w, number, &s->flat, &number, 1);
    change_all(w, number, &s->flat, patches, count);
    free(patches);
    s->built = 1;
}

/* ---- the result ---- */

/* Say if a key takes the name of a thing of this type. */
static int takes_type(const ModKey *row, const char *type)
{
    ModTarget kind;
    int i;

    for (i = 0; (kind = mod_target_kind(row->target, i)) != MOD_TARGET_NONE; i++)
        if (strcmp(type, mod_target_name(kind)) == 0)
            return 1;
    return 0;
}

/* Write the names of a group in the place of #<tag>. */
static const char *open_groups(Work *w, const Section *s, const ModKey *row, const char *value)
{
    const char *at = value, *names = "";
    char one[MOD_REF_SIZE], tag[MOD_REF_SIZE], full[MOD_REF_SIZE * 2], why[MESSAGE_SIZE];
    int i, cut = 0;

    if (row == NULL || row->kind != MOD_KEY_NAMES || strchr(value, '#') == NULL)
        return value;
    while (mod_list_next(&at, one, sizeof one)) {
        int any = 0;

        if (one[0] != '#') {
            names = change_list(w, names, one, '+', &cut);
            continue;
        }
        if (!tag_name(w, one + 1, s->mod, tag))
            continue;
        for (i = 0; i < w->member_count; i++) {
            const Member *m = &w->members[i];
            const ModType *type = mod_type_find(m->type);
            const int number = type != NULL ? find_record(w, m->mod, m->name, type, NULL) : -1;

            if (!mod_name_equal(m->tag, tag) || !takes_type(row, m->type))
                continue;
            if (number >= 0 && (w->sections[number].bad || w->sections[number].template_ || w->sections[number].removed))
                continue;
            any = 1;
            snprintf(full, sizeof full, "%s%s%s", mod_name_equal(m->mod, mod_id(w, s->mod)) ? "" : m->mod,
                     mod_name_equal(m->mod, mod_id(w, s->mod)) ? "" : ":", m->name);
            names = change_list(w, names, full, '+', &cut);
        }
        if (!any) {
            snprintf(why, sizeof why, "%s: tag \"%s\" has no %s", row->name, one, mod_target_name(row->target));
            warn(w, s, s->line, why);
        }
    }
    if (cut) {
        snprintf(why, sizeof why, "%s: the list is too long, the last names are left out", row->name);
        warn(w, s, s->line, why);
    }
    return names[0] != 0 ? names : MOD_NONE;
}

/* The line of the file for an issue in line "line" of the text of a record: the line of its key, when the section itself has that key. */
static int line_of(const Section *s, int line)
{
    int i, at = 2; /* the header and the type */

    for (i = 0; i < s->flat.count; i++) {
        const Entry *own;

        if (is_script_key(s->flat.items[i].key) || ++at != line)
            continue;
        own = find_entry(&s->own, s->flat.items[i].key);
        return own != NULL ? own->line : s->line;
    }
    return s->line;
}

/* Write the section of a record and check it whole. The rules between the keys need all the values, so they can fail only here. */
static void add_result(Work *w, Section *s)
{
    ModResolvedRecord *r;
    ModParse parse = {0};
    ModIssue first = {0};
    size_t size = strlen(s->name) + strlen(s->type->name) + 16, used;
    char *text;
    int i;

    for (i = 0; i < s->flat.count; i++) {
        Entry *e = &s->flat.items[i];

        if (is_script_key(e->key))
            continue;
        e->value = open_groups(w, s, row_of(s->type, e->key), e->value);
        size += strlen(e->key) + strlen(e->value) + 2;
    }
    text = take(w, size);
    if (text == NULL)
        return;
    used = (size_t)snprintf(text, size, "[%s]\ntype=%s\n", s->name, s->type->name);
    for (i = 0; i < s->flat.count; i++)
        if (!is_script_key(s->flat.items[i].key))
            used += (size_t)snprintf(text + used, size - used, "%s=%s\n", s->flat.items[i].key, s->flat.items[i].value);
    parse.records = malloc(s->type->record_size);
    parse.max = 1;
    parse.issues = &first;
    parse.max_issues = 1;
    parse.unsafe = s->unsafe;
    if (parse.records == NULL) {
        w->failed = 1;
        return;
    }
    if (mod_records_parse(s->type, &parse, text, used) != 1)
        issue(w, s, line_of(s, first.line), first.text[0] != 0 ? first.text : "invalid section");
    free(parse.records);
    if (s->bad)
        return;
    r = &w->out->records[w->out->count++];
    r->type = s->type;
    r->mod = keep(w, mod_id(w, s->mod));
    r->name = s->name;
    r->source = s->source;
    r->line = s->line;
    r->tags = s->groups != NULL ? s->groups : "";
    r->text = text;
    r->length = used;
    r->unsafe = s->unsafe;
}

static void read_all(Work *w)
{
    const ModResolveInput *in = w->input;
    char *text = malloc(MOD_FILE_MAX_BYTES + 1);
    int i, m;

    if (text == NULL) {
        w->failed = 1;
        return;
    }
    if (in->game != NULL)
        read_file(w, GAME, -1, in->game, in->game_length);
    for (i = 0; i < in->source_count; i++) {
        Section file = {0};
        int length;

        for (m = 0; m < in->package_count && !mod_name_equal(in->packages[m]->id, in->sources[i].mod); m++)
            ;
        if (m == in->package_count)
            continue;
        if (in->sources[i].text != NULL) {
            read_file(w, m, i, in->sources[i].text, in->sources[i].length);
            continue;
        }
        length = in->read(in->context, in->sources[i].file, text, MOD_FILE_MAX_BYTES);
        file.mod = m;
        file.source = i;
        file.name = "";
        if (length < 0)
            issue(w, &file, 0, "cannot read file");
        else
            read_file(w, m, i, text, (size_t)length);
    }
    free(text);
}

static void work_out(Work *w)
{
    int i;

    for (i = 0; i < w->section_count; i++)
        if (w->sections[i].kind == SECTION_RECORD)
            find_parent(w, &w->sections[i]);
    for (i = 0; i < w->section_count; i++)
        if (w->sections[i].kind == SECTION_RECORD)
            check_levels(w, i);
    for (i = 0; i < w->section_count; i++)
        if (w->sections[i].kind == SECTION_PATCH && !w->sections[i].bad)
            find_target(w, &w->sections[i]);
    for (i = 0; i < w->section_count; i++) {
        Section *s = &w->sections[i];
        const char *at;
        char tag[MOD_REF_SIZE];

        if (s->kind != SECTION_RECORD || s->bad)
            continue;
        at = groups_of(w, s);
        while (!s->bad && mod_list_next(&at, tag, sizeof tag))
            add_member(w, tag, mod_id(w, s->mod), s->name, s->type->name);
    }
    for (i = 0; i < w->section_count; i++)
        if (w->sections[i].kind == SECTION_TAG && !w->sections[i].bad)
            read_members(w, &w->sections[i]);
    for (i = 0; i < w->section_count; i++)
        if (w->sections[i].kind == SECTION_PATCH && !w->sections[i].bad)
            check_patch(w, i);
    for (i = 0; i < w->section_count; i++)
        if (w->sections[i].kind == SECTION_RECORD)
            build(w, i);
    w->out->records = calloc((size_t)w->section_count + 1, sizeof *w->out->records);
    if (w->out->records == NULL)
        w->failed = 1;
    for (i = 0; i < w->section_count && !w->failed; i++) {
        Section *s = &w->sections[i];

        if (s->kind == SECTION_RECORD && s->built && !s->bad && !s->template_ && !s->removed && (s->mod != GAME || s->changed))
            add_result(w, s);
    }
}

ModResolved *mod_resolve(const ModResolveInput *input)
{
    Work w = {0};

    w.input = input;
    w.out = calloc(1, sizeof *w.out);
    if (w.out == NULL)
        return NULL;
    w.first_by_name = malloc(NAME_LISTS * sizeof *w.first_by_name);
    if (w.first_by_name == NULL) {
        w.failed = 1;
    } else {
        memset(w.first_by_name, 0xff, NAME_LISTS * sizeof *w.first_by_name);
        read_all(&w);
    }
    if (!w.failed)
        work_out(&w);
    w.out->memory = w.blocks;
    free(w.sections);
    free(w.first_by_name);
    free(w.patches);
    free((void *)w.own_names);
    free(w.members);
    if (w.failed) {
        mod_resolved_free(w.out);
        return NULL;
    }
    return w.out;
}

void mod_resolved_free(ModResolved *resolved)
{
    Block *b, *next;

    if (resolved == NULL)
        return;
    for (b = resolved->memory; b != NULL; b = next) {
        next = b->next;
        free(b);
    }
    free(resolved->records);
    free(resolved->issues.items);
    free(resolved->warnings.items);
    free(resolved->changes.items);
    free(resolved);
}

const ModResolvedRecord *mod_resolved_find(const ModResolved *resolved, const ModType *type, const char *mod, const char *name)
{
    int i;

    for (i = 0; i < resolved->count; i++) {
        const ModResolvedRecord *r = &resolved->records[i];

        if ((type == NULL || r->type == type) && mod_name_equal(r->mod, mod) && mod_name_equal(r->name, name))
            return r;
    }
    return NULL;
}
