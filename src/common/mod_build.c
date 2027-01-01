/* The records file of all the mods. See mod_build.h. */
#include "mod_build.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "content_limits.h"
#include "game_records.h"
#include "mod_manifest.h"

#define TYPES_MAX 32

/* The numbers of one type that have a record. */
typedef struct Numbers {
    char *records; /* the good records so far for ModType.review, or NULL when the type has none */
    int count;
    unsigned char *taken; /* one byte for each place of the table */
    const ModResolvedRecord *last; /* for a type with only one record that counts */
} Numbers;

typedef struct Work {
    const ModBuildInput *input;
    ModBuild *out;
    ModPackage *packages; /* one for each mod of the input */
    int *good;            /* the numbers of the mods with a good mod.ini */
    int good_count;
    Numbers numbers[TYPES_MAX];
    size_t server_room, client_room;
    int failed; /* no memory */
} Work;

static void add(Work *w, ModTexts *list, const char *mod, const char *file, const char *text)
{
    char full[MOD_TABLE_ISSUE_SIZE];

    message_file(full, sizeof full, mod, file, text);
    if (!mod_texts_add(list, full))
        w->failed = 1;
}

/* ---- the texts ---- */

static void put(Work *w, ModBuildText *text, size_t *room, const char *bytes, size_t length)
{
    if (w->failed)
        return;
    if (text->length + length + 1 > *room) {
        size_t wanted = *room == 0 ? 4096 : *room * 2;
        char *grown;

        while (wanted < text->length + length + 1)
            wanted *= 2;
        grown = realloc(text->bytes, wanted);
        if (grown == NULL) {
            w->failed = 1;
            return;
        }
        text->bytes = grown;
        *room = wanted;
    }
    memcpy(text->bytes + text->length, bytes, length);
    text->length += length;
    text->bytes[text->length] = 0;
}

static void put_both(Work *w, const char *bytes)
{
    put(w, &w->out->server, &w->server_room, bytes, strlen(bytes));
    put(w, &w->out->client, &w->client_room, bytes, strlen(bytes));
}

/* Say if the line "key=value" is for the server only. */
static int is_server_line(const ModType *type, const char *line)
{
    char key[MOD_LINE_MAX + 1], part[MOD_NAME_SIZE];
    const size_t n = strcspn(line, "=");
    int number;

    if (n >= sizeof key)
        return 0;
    memcpy(key, line, n);
    key[n] = 0;
    number = mod_key_find(type, key, part, sizeof part);
    return number >= 0 && (mod_key_at(type, number, NULL)->flags & MOD_KEY_SERVER) != 0;
}

/* Say if a client gets the record. */
static int is_for_client(const ModResolvedRecord *r)
{
    const char *line, *word = r->type->client_key;

    if (r->type->server_only)
        return 0;
    if (word == NULL)
        return 1;
    for (; *word != 0; word += strspn(word, " ")) {
        const size_t n = strcspn(word, " ");

        /* A word with a dot at its end is the start of a family of keys. */
        for (line = r->text; *line != 0; line += strcspn(line, "\n") + 1)
            if (strncmp(line, word, n) == 0 && (word[n - 1] == '.' || line[n] == '='))
                return 1;
        word += n;
    }
    return 0;
}

static void put_record(Work *w, const ModResolvedRecord *r, int number)
{
    const int shared = is_for_client(r);
    char head[MOD_REF_SIZE + 96];
    const char *line = r->text;
    int skip;

    snprintf(head, sizeof head, "\n[%s:%s]\ntype=%s\nnumber=%d\n%s", r->mod, r->name, r->type->name, number,
             r->unsafe ? MOD_UNSAFE_KEY "=true\n" : "");
    put(w, &w->out->server, &w->server_room, head, strlen(head));
    if (shared)
        put(w, &w->out->client, &w->client_room, head, strlen(head));
    /* The first two lines of the text are the header and the type. */
    for (skip = 0; skip < 2; skip++)
        line += strcspn(line, "\n") + 1;
    while (*line != 0) {
        const size_t n = strcspn(line, "\n") + 1;

        put(w, &w->out->server, &w->server_room, line, n);
        if (shared && !is_server_line(r->type, line))
            put(w, &w->out->client, &w->client_room, line, n);
        line += n;
    }
}

/* ---- the numbers ---- */

static Numbers *numbers_of(Work *w, const ModType *type)
{
    Numbers *n;
    int t;

    for (t = 0; t < TYPES_MAX && mod_type_at(t) != type; t++)
        ;
    if (t == TYPES_MAX) {
        w->failed = 1;
        return NULL;
    }
    n = &w->numbers[t];
    if (n->taken == NULL) {
        n->records = type->review != NULL ? malloc((size_t)mod_type_places(type) * type->record_size) : NULL;
        n->taken = calloc((size_t)mod_type_places(type), 1);
        if ((type->review != NULL && n->records == NULL) || n->taken == NULL) {
            w->failed = 1;
            return NULL;
        }
    }
    return n;
}

static void add_record(Work *w, const ModResolvedRecord *r, const char *file)
{
    Numbers *n = numbers_of(w, r->type);
    char why[MESSAGE_SIZE] = "", at[MOD_TABLE_ISSUE_SIZE];
    ModParse parse = {0};
    int start = 0, room = r->type->max_records, place;
    char *record;
    const char *free_place;

    if (n == NULL)
        return;
    record = malloc(r->type->record_size);
    if (record == NULL) {
        w->failed = 1;
        return;
    }
    parse.records = record;
    parse.max = 1;
    parse.unsafe = r->unsafe;
    /* mod_resolve gives only text that this reader takes. */
    if (mod_records_parse(r->type, &parse, r->text, r->length) == 1) {
        if (mod_name_equal(r->mod, MOD_GAME)) {
            /* A thing of the game keeps its number. */
            start = mod_type_place(r->type, mod_game_find(r->type->game, r->name));
            room = 1;
        } else if (r->type->room != NULL) {
            r->type->room(record, &start, &room);
        }
        free_place = room > 0 ? memchr(n->taken + start, 0, (size_t)room) : NULL;
        place = free_place != NULL ? (int)(free_place - (const char *)n->taken) : start + room;
        if (place == start + room)
            snprintf(why, sizeof why, "too many records with type=%s (max %d)", r->type->name, room);
        else if (w->out->server.length + r->length + MOD_REF_SIZE + 96 > CONTENT_RECORDS_MAX_BYTES)
            snprintf(why, sizeof why, "too many records in all the mods (max %d MB)", CONTENT_RECORDS_MAX_BYTES >> 20);
        if (why[0] != 0) {
            message_line(at, sizeof at, r->line, r->name, why);
            add(w, &w->out->issues, r->mod, file, at);
        } else {
            if (r->type->review != NULL && r->type->review(n->records, n->count, record, why, sizeof why)) {
                message_line(at, sizeof at, r->line, r->name, why);
                add(w, &w->out->warnings, r->mod, file, at);
            }
            if (r->type->last_wins && n->last != NULL) {
                snprintf(why, sizeof why, "mod \"%s\" also has type=%s in [%s], this record wins for all mods", n->last->mod, r->type->name, n->last->name);
                message_line(at, sizeof at, r->line, r->name, why);
                add(w, &w->out->warnings, r->mod, file, at);
            }
            n->last = r;
            if (n->records != NULL)
                memcpy(n->records + (size_t)n->count++ * r->type->record_size, record, r->type->record_size);
            n->taken[place] = 1;
            if (w->out->count++ == 0)
                put_both(w, "; The records of all the mods of this server. OverRosa makes this file.\nformat=1\n");
            put_record(w, r, mod_type_number(r->type, place));
        }
    }
    free(record);
}

/* ---- the values of the owner ---- */

typedef struct OptionTell {
    Work *w;
    const char *mod;
} OptionTell;

static void tell_option(void *user, const char *text)
{
    const OptionTell *t = user;

    add(t->w, &t->w->out->warnings, t->mod, "", text);
}

/* Tell about a value for a mod that is not there, one time for each section of the file. */
static void find_lost_options(Work *w)
{
    const ModBuildInput *in = w->input;
    int v, m;

    for (v = 0; v < in->option_count; v++) {
        const char *mod = in->options[v].mod;
        char why[MESSAGE_SIZE];
        MessageMatch match;

        if (mod == NULL || (v > 0 && in->options[v - 1].mod != NULL && strcmp(in->options[v - 1].mod, mod) == 0))
            continue;
        message_match_start(&match, mod);
        for (m = 0; m < in->mod_count && !mod_name_equal(in->mods[m].mod, mod); m++)
            message_match_add(&match, in->mods[m].mod);
        if (m < in->mod_count)
            continue;
        message_not_found(why, sizeof why, "mod options: mod", mod, &match, NULL);
        add(w, &w->out->warnings, "", "", why);
    }
}

/* ---- the mods ---- */

static void tell_order(void *user, int package, const char *text)
{
    Work *w = user;

    add(w, &w->out->issues, w->packages[w->good[package]].id, "mod.ini", text);
}

/* Say if a good mod has the id already. Two folders can have names that differ only in case on a disk of Linux. */
static int id_taken(const Work *w, const char *id)
{
    int i;

    for (i = 0; i < w->good_count; i++)
        if (mod_name_equal(w->packages[w->good[i]].id, id))
            return 1;
    return 0;
}

static void read_packages(Work *w)
{
    const ModBuildInput *in = w->input;
    char *text = malloc(MOD_INI_MAX_BYTES + 1);
    int m;

    if (text == NULL) {
        w->failed = 1;
        return;
    }
    for (m = 0; m < in->mod_count; m++) {
        const int length = in->read(in->context, in->mods[m].file, text, MOD_INI_MAX_BYTES);

        if (id_taken(w, in->mods[m].mod)) {
            add(w, &w->out->issues, in->mods[m].mod, "mod.ini", "id: another mod already has it");
        } else if (length < 0) {
            add(w, &w->out->issues, in->mods[m].mod, "mod.ini", "cannot read file");
        } else if (!mod_package_read(text, (size_t)length, &w->packages[m])) {
            add(w, &w->out->issues, in->mods[m].mod, "mod.ini", w->packages[m].wrong);
        } else {
            /* The name of the folder is the id that the rest of the program uses. */
            OptionTell told = {w, in->mods[m].mod};

            snprintf(w->packages[m].id, sizeof w->packages[m].id, "%s", in->mods[m].mod);
            mod_options_apply(&w->packages[m], in->options, in->option_count, tell_option, &told);
            w->packages[m].library &= !in->keep_libraries;
            w->good[w->good_count++] = m;
        }
    }
    free(text);
}

static int place_of(const ModBuildInput *in, const char *mod)
{
    int i;

    for (i = 0; i < in->mod_count && strcmp(in->mods[i].mod, mod) != 0; i++)
        ;
    return i;
}

/* Say if the records of a map file count. The game reads only one file with a name, the one of the last mod, and so does this. */
static int is_used(const ModBuildInput *in, const ModSource *source)
{
    const int mine = source->text != NULL ? place_of(in, source->mod) : 0;
    int s;

    if (source->text == NULL)
        return 1;
    if (source->length == 0)
        return 0;
    for (s = 0; s < in->source_count; s++) {
        const ModSource *other = &in->sources[s];

        if (other->text != NULL && mod_name_equal(mod_source_name(other), mod_source_name(source)) && place_of(in, other->mod) > mine)
            return 0;
    }
    return 1;
}

static void build(Work *w)
{
    const ModBuildInput *in = w->input;
    const ModPackage **list = calloc((size_t)in->mod_count + 1, sizeof *list);
    const ModPackage **ordered = calloc((size_t)in->mod_count + 1, sizeof *ordered);
    int *order = calloc((size_t)in->mod_count + 1, sizeof *order);
    ModSource *sources = calloc((size_t)in->source_count + 1, sizeof *sources);
    ModResolveInput resolve = {0};
    ModResolved *resolved = NULL;
    int i, s, count = -1;

    if (list != NULL && ordered != NULL && order != NULL && sources != NULL) {
        for (i = 0; i < w->good_count; i++)
            list[i] = &w->packages[w->good[i]];
        count = mod_package_order(list, w->good_count, order, tell_order, w);
    }
    for (i = 0; i < count; i++) {
        int told = 0;

        ordered[i] = list[order[i]];
        for (s = 0; s < in->source_count; s++) {
            if (strcmp(in->sources[s].mod, ordered[i]->id) != 0 || !is_used(in, &in->sources[s]))
                continue;
            /* A mod that only replaces files can have a space in its id. The name of a record cannot. */
            if (mod_name_ok(ordered[i]->id)) {
                sources[resolve.source_count++] = in->sources[s];
            } else if (!told) {
                char why[MESSAGE_SIZE];

                told = 1;
                message_value(why, sizeof why, "id", ordered[i]->id, "an id with no space for a mod with records");
                add(w, &w->out->issues, ordered[i]->id, "mod.ini", why);
            }
        }
    }
    if (count >= 0) {
        resolve.packages = ordered;
        resolve.package_count = count;
        resolve.sources = sources;
        resolve.read = in->read;
        resolve.context = in->context;
        resolve.game = game_records(&resolve.game_length);
        resolved = mod_resolve(&resolve);
    }
    if (resolved == NULL) {
        w->failed = 1;
    } else {
        for (i = 0; i < resolved->issues.count; i++)
            w->failed |= !mod_texts_add(&w->out->issues, resolved->issues.items[i]);
        for (i = 0; i < resolved->warnings.count; i++)
            w->failed |= !mod_texts_add(&w->out->warnings, resolved->warnings.items[i]);
        w->out->changes = resolved->changes;
        memset(&resolved->changes, 0, sizeof resolved->changes);
        for (i = 0; i < resolved->count && !w->failed; i++) {
            const ModResolvedRecord *r = &resolved->records[i];

            add_record(w, r, r->source >= 0 ? mod_source_name(&sources[r->source]) : "");
        }
        mod_resolved_free(resolved);
    }
    free(sources);
    free(order);
    free((void *)ordered);
    free((void *)list);
}

ModBuild *mod_build(const ModBuildInput *input)
{
    Work w = {0};
    int t;

    w.input = input;
    w.out = calloc(1, sizeof *w.out);
    w.packages = calloc((size_t)input->mod_count + 1, sizeof *w.packages);
    w.good = calloc((size_t)input->mod_count + 1, sizeof *w.good);
    w.failed = w.out == NULL || w.packages == NULL || w.good == NULL;
    if (!w.failed)
        read_packages(&w);
    if (!w.failed)
        find_lost_options(&w);
    if (!w.failed)
        build(&w);
    for (t = 0; t < TYPES_MAX; t++) {
        free(w.numbers[t].records);
        free(w.numbers[t].taken);
    }
    free(w.packages);
    free(w.good);
    if (w.failed) {
        mod_build_free(w.out);
        return NULL;
    }
    return w.out;
}

void mod_build_free(ModBuild *build)
{
    if (build == NULL)
        return;
    free(build->server.bytes);
    free(build->client.bytes);
    free(build->issues.items);
    free(build->warnings.items);
    free(build->changes.items);
    free(build);
}
