/* The table of the keys of a mod. One row (ModKey) says all about one key: its name, the kind of value, the unit, the limits, the default,
 * the side that gets it, the field of the record and a line of text. The reader (mod_records.h), the check of the host, the documentation
 * and the tests go through these rows, so a new key is one new row and no new code.
 *
 *   a new key        a row in the group of its part, and a field in the record
 *   a new part       a group of rows (mod_parts.h), and a line in the list of groups of each type that takes it
 *   a new type       a ModType, and a line in mod_types.c
 *   a new unit       a line in the table of units in mod_keys.c
 *   a new kind       a word in ModKeyKind, then a line in read_value, mod_key_expected and mod_key_kind_name (mod_keys.c)
 *
 * The code has no dependency on the game.
 */
#ifndef SR_MOD_KEYS_H
#define SR_MOD_KEYS_H

#include <stddef.h>
#include <stdint.h>

#include "mod_message.h"
#include "mod_names.h"

/* The version of the format of the files of a mod: the key "format" of mod.ini. */
#define MOD_FORMAT 2

/* The key of mod.ini, and of a record in the records file, for numbers past the limits with MOD_KEY_PLAY. */
#define MOD_UNSAFE_KEY "unsafe_limits"

/* The key of mod.ini for a mod that only helps other mods. It loads when another mod names it in "requires" or "optional". */
#define MOD_LIBRARY_KEY "library"

typedef enum ModKeyKind {
    MOD_KEY_NUMBER, /* float. With a unit: 1.5m, 400m/s, 90deg */
    MOD_KEY_WHOLE,  /* int */
    MOD_KEY_TIME,   /* int, in ticks: 10s, 350ms, 6 */
    MOD_KEY_VEC3,   /* float[3]: x, y, z */
    MOD_KEY_RANGE,  /* ModRange: one number, or two such as 0.3s..0.6s. Each use takes a number between them by chance */
    MOD_KEY_CURVE,  /* ModCurve: a value that changes over a life: 0 > 3m > 0. Each value can be a range */
    MOD_KEY_COLOR,  /* float[3]: #FF8000, or red, green, blue from 0 to 1 */
    MOD_KEY_COLORS, /* ModColors: a color that changes over a life: #FFFFFF > #FF8000 */
    MOD_KEY_BOOL, /* int: true, false */
    MOD_KEY_CHOICE, /* int, the place in "words" */
    MOD_KEY_WORDS,  /* a text with one or more of "words" */
    MOD_KEY_TEXT,   /* a text for the player: printable ASCII */
    MOD_KEY_POINT,  /* the name of a point of the thing */
    MOD_KEY_FILE,   /* the name of a file, with no folder and no extension: <name>, or <mod id>:<name>. "target" says the folder */
    MOD_KEY_FILES,  /* a list of names of files. "max" is the most files. mod_list_next reads it */
    MOD_KEY_NAME,   /* the name of a thing: <name>, <mod id>:<name> or overrosa:<name>. "target" says the kind of thing */
    MOD_KEY_NAMES,  /* a list of names. "max" is the most names. mod_list_next reads it. "words" are the words that are no name, or NULL */
    MOD_KEY_CHANGE, /* ModChanges: a change of a key of another thing. The name of the key ends with *, + or - when the author wrote *=, += or -= */
    MOD_KEY_CUSTOM  /* "read" takes the value */
} ModKeyKind;

typedef enum ModUnit { MOD_UNIT_NONE, MOD_UNIT_TIME, MOD_UNIT_SPEED, MOD_UNIT_LENGTH, MOD_UNIT_MASS, MOD_UNIT_ANGLE, MOD_UNIT_COUNT } ModUnit;

#define MOD_KEY_NEEDED 1u /* a section with no such key is an issue */
#define MOD_KEY_SERVER 2u /* only the server gets the value. The file that a client gets does not have the key */
#define MOD_KEY_GAME 4u   /* MOD_KEY_FILE and MOD_KEY_FILES: overrosa:<name> is good too */
#define MOD_KEY_OWN 8u    /* MOD_KEY_FILE: only a file of the same mod. For a key whose value becomes a path on the disk */
#define MOD_KEY_PLACE 16u /* a family with <n>: the number is a place in a list with no gap, so a key is good only after the ones before it */
#define MOD_KEY_HIDE 32u  /* a text, a file or an own form: "none" is a value of its own. With no flag it takes the value of the parent away */

#define MOD_KEY_PLAY 64u  /* the limits only keep the physics and the game stable. A mod with unsafe_limits=true can go past them (mod_key_open) */

#define MOD_KEY_FIXED 128u /* a key that a MOD_KEY_CHANGE cannot name: the whole type has one value of it */
#define MOD_KEY_OPEN 256u  /* MOD_KEY_CHANGE: the key that it changes has no limits of play. Only mod_key_open sets it */
#define MOD_KEY_WEIGHT 512u /* MOD_KEY_NAMES: a name can have its weight, such as name*3 (mod_name_weight) */
#define MOD_KEY_HOME 2048u   /* where the thing stands. In the file of a building or a block, a section with no such key gets the place of that file */
#define MOD_KEY_RECORD 1024u /* MOD_KEY_FILE: the name can be the one of a record of the target too. The record wins over a file with the same name */

typedef struct ModRange {
    float low, high;
} ModRange;

/* The values have the same time between them, from the start of the life to its end. A count of 0: the key has no value. */
#define MOD_CURVE_MAX 8
typedef struct ModCurve {
    int count;
    ModRange values[MOD_CURVE_MAX];
} ModCurve;

typedef struct ModColors {
    int count;
    float values[MOD_CURVE_MAX][3];
} ModColors;

/* The largest number of a key with no limit of its own. It keeps the numbers of the physics far from the end of a float. */
#define MOD_NUMBER_MAX 1e9
#define MOD_TICKS_DAY (24 * 60 * 60 * 60)

/* Read the value of a key of the kind MOD_KEY_CUSTOM. "field" is the place that the row names. "name" is the whole key, and "part" is the text
 * in the place of <name>, or an empty text. Return 1, or 0 for a wrong value. An empty "why" then gives the usual text with "expected". */
typedef int (*ModKeyRead)(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size);

/* A family whose names have more than one key each: mount.<name>, mount.<name>.accepts. The things of the family are in an array of the group, and
 * the offset of a row is in one of them. A thing starts with its name, char name[MOD_WORD_SIZE], and the first key with a new name makes it. */
#define MOD_WORD_SIZE 24
typedef struct ModList {
    size_t count; /* the place of the int with the count */
    size_t first, step;
    int max;
    const char *what; /* "mounts" */
    void (*start)(void *thing); /* gives a new thing its usual values. May be NULL */
} ModList;

typedef struct ModKey {
    /* One name, or a family of names with one <...>: "point.<name>", "<event>_effect", "hit<n>". <n> takes digits only. */
    const char *name;
    ModKeyKind kind;
    ModUnit unit;
    size_t offset; /* in the struct of the group */
    size_t size;   /* the room of a text */
    double min, max; /* in the unit of the game: ticks, meters for each tick */
    unsigned flags;
    ModTarget target;
    const char *const *words; /* ends with NULL */
    const char *standard;     /* the value of a section with no such key, as a mod writes it. NULL: zero, or an empty text */
    const char *expected;     /* MOD_KEY_CUSTOM: the words after "expected" */
    ModKeyRead read;
    const char *help;
    const ModList *list;
    /* MOD_KEY_CHANGE: the rows of the keys that it can name. */
    const struct ModKey *changes;
    int change_count;
} ModKey;

/* One change of a key of another thing. The value is a text, as the mod wrote it. */
#define MOD_CHANGES_MAX 16
#define MOD_CHANGE_GROUP 1024 /* the largest struct whose rows a MOD_KEY_CHANGE can name */
typedef struct ModChange {
    const ModKey *key;
    char op; /* '=', '*', '+' or '-' */
    char value[MOD_REF_SIZE];
} ModChange;

typedef struct ModChanges {
    int count;
    ModChange list[MOD_CHANGES_MAX];
} ModChanges;

/* The rows of one part, and the place of its struct in the record. More than one type can list the same rows. */
typedef struct ModKeyGroup {
    const ModKey *keys;
    int count;
    size_t base;
} ModKeyGroup;

#define MOD_KEYS_MAX 256 /* the keys of one type */
#define MOD_NAME_SIZE 64
#define MOD_TITLE_SIZE 32
#define MOD_LINE_MAX 1023 /* the tags of a list can become many names */

struct ModType;

/* The keys that a section has. A key has the number of its place in the type: the groups in order, and the rows of a group in order. */
typedef struct ModSeen {
    const struct ModType *type;
    uint32_t bits[MOD_KEYS_MAX / 32];
} ModSeen;

typedef struct ModType {
    const char *name; /* the value of the key "type" */
    size_t record_size;
    int max_sections; /* of one file */
    int max_records;  /* of all the mods together */
    int first_number; /* the number of the first record of a mod in the packets and in the file of the records */
    /* The things of the game that a patch can change: the names of this kind with the numbers 0 to game_count - 1. No name for 0. */
    ModTarget game;
    int game_count;
    const ModKeyGroup *groups;
    int group_count;
    /* The rules between keys, after the last key of a section. Return 1, or 0 with a text in "why". May be NULL. */
    int (*finish)(void *record, const ModSeen *seen, char *why, size_t why_size);
    /* The places of the table that a record can have, for a type whose records have more than one list of numbers. NULL: the whole table. */
    void (*room)(const void *record, int *start, int *count);
    /* What the author must know about a record next to the "count" records before it. Return 1 with a text in "why". May be NULL. */
    int (*review)(const void *records, int count, const void *record, char *why, size_t why_size);
    /* The keys of the record that a client uses in the place of one that it cannot read. NULL: the place stays empty. */
    const char *stand_in;
    /* A client gets a record of this type only when the record has one of these keys, with a space between them. A name with a dot at its end is a
     * family: each key that starts with it counts. NULL: every record. */
    const char *client_key;
    int server_only; /* 1: a client gets no record of this type */
    int last_wins;   /* 1: only the last record of all the mods counts, so a second one gives a warning */
    const char *help;
} ModType;

/* Every record starts with its name, char name[MOD_NAME_SIZE]. The reader fills it from the header of the section. */

/* The types in one list (mod_types.c). */
int mod_type_count(void);
const ModType *mod_type_at(int number);
const ModType *mod_type_find(const char *name);

/* The keys of a type. "base" gets the place of the group in the record, and may be NULL. */
int mod_key_count(const ModType *type);
const ModKey *mod_key_at(const ModType *type, int number, size_t *base);
/* The number of the key that takes a name (no case), or -1. A plain name wins over a family. "part" gets the text in the place of <...>. */
int mod_key_find(const ModType *type, const char *name, char *part, size_t part_size);

void mod_seen_add(ModSeen *seen, int number);
/* Say if the section has the key. For a family: if it has one of them. "name" is the name in the row. */
int mod_seen(const ModSeen *seen, const char *name);
/* The name in the row of the first key of the section that starts with "prefix", or NULL. */
const char *mod_seen_prefix(const ModSeen *seen, const char *prefix);

/* Read a value into the field of a key. Return 1, or 0 with a text in "why". */
int mod_key_read(const ModKey *key, void *group, const char *name, const char *part, const char *value, char *why, size_t why_size);

/* The row of a key for a mod with unsafe_limits=true. A key with MOD_KEY_PLAY gets the limit MOD_NUMBER_MAX in "room", and a lowest value of 0 or
 * more stays: no mass is 0. Any other key keeps its row. */
const ModKey *mod_key_open(const ModKey *key, ModKey *room);

/* The row of the key that a MOD_KEY_CHANGE names, or NULL. "part" is the text in the place of <key>. "op" gets the operator at its end, or '='. */
const ModKey *mod_key_changed(const ModKey *key, const char *part, char *op);

/* Do the changes with the operator "op" to the struct of the rows. "mod" is the mod that wrote them, for the names with no mod id. With "open" the
 * limits of play do not count. */
void mod_changes_apply(const ModChanges *changes, char op, void *group, const char *mod, int open);

/* Say if a part of a list of names is one of the words of the key, and not the name of a thing. */
int mod_key_is_word(const ModKey *key, const char *text);

#define MOD_COLOR_EXPECTED "a color such as #FF8000 or 1, 0.5, 0"

/* The words after "expected" for the value of a key. */
void mod_key_expected(const ModKey *key, char *out, size_t size);

/* A limit of a key as a mod writes it: "10s", "6000m/s", "0.5". */
void mod_key_limit(const ModKey *key, double value, char *out, size_t size);

/* The name of a kind, for a list of the keys. */
const char *mod_key_kind_name(ModKeyKind kind);

/* true or false. Return 1 or 0, or -1 for another text. mod.ini uses it too. */
int mod_bool(const char *text);

/* Three numbers with commas between them, each from "min" to "max". Return 1 when the text is good. */
int mod_read_vec3(const char *text, ModUnit unit, double min, double max, float out[3]);

/* One number, or two with ".." between them and the smaller one first. */
int mod_read_range(const char *text, ModUnit unit, double min, double max, ModRange *out);

/* 1 to MOD_CURVE_MAX ranges with ">" between them. */
int mod_read_curve(const char *text, ModUnit unit, double min, double max, ModCurve *out);

/* A color with "parts" numbers (3, or 4 with the alpha): #FF8000, or numbers from 0 to 1 with commas between them. */
int mod_read_color(const char *text, int parts, float *out);

/* The value at a part of the life, from 0 to 1. "chance" is a number from 0 to 1 that a thing keeps for its whole life. */
float mod_range_at(const ModRange *range, float chance);
float mod_curve_at(const ModCurve *curve, float part, float chance);
void mod_colors_at(const ModColors *colors, float part, float out[3]);

/* A number from "min" to "max". Return 1 when the text is good. */
int mod_read_number(const char *text, ModUnit unit, double min, double max, double *out);

#endif /* SR_MOD_KEYS_H */
