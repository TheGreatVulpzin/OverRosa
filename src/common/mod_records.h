/* The one reader of the records of a mod.
 *
 * A file content/<file>.ini holds sections [<name>] of more than one type. The key "type" of a section says which record it is. The reader here
 * works for every type of the table (mod_keys.h): it checks each line, and it puts each value in the field that the row names. It has no
 * dependency on the game, so the server, the client, the host and the pack tool read the same record from the same text.
 *
 * The game does not read these files one by one. The server makes one text of all the mods, the records file (mod_build.h):
 *
 *   format=1
 *
 *   [demo.guns:nailgun]
 *   type=item
 *   number=27
 *   mass=2.4
 *   ...
 *
 * Each record has its number in it, so nobody counts and the two sides cannot disagree. A client gets the text with no keys of the server
 * (MOD_KEY_SERVER). A record of a mod with unsafe_limits=true has that line after its number, and then the reader takes its values past the limits
 * with MOD_KEY_PLAY. The reader of this text is tolerant, because it can come from a newer server: a type or a key that it does not know is left
 * out, and a record that it cannot read does not move the others.
 */
#ifndef SR_MOD_RECORDS_H
#define SR_MOD_RECORDS_H

#include <stddef.h>

#include "mod_keys.h"

#define MOD_FOLDER "content"
#define MOD_FILE_MAX_BYTES (256u * 1024u)
#define MOD_ISSUE_TEXT_SIZE MESSAGE_SIZE

typedef struct ModIssue {
    int line;
    char section[MOD_NAME_SIZE];
    char text[MOD_ISSUE_TEXT_SIZE];
} ModIssue;

typedef struct ModParse {
    void *records; /* room for "max" records of the type */
    int max;
    int count;
    ModIssue *issues; /* room for "max_issues" issues */
    int max_issues;
    int issue_count; /* all the issues, also those with no room */
    int unsafe;      /* 1: take values past the limits with MOD_KEY_PLAY */
} ModParse;

/* Read the sections of one type of a file. A good section adds a record. A bad section adds an issue and no record, and the other sections stay.
 * Return the number of records that the call added, or -1 for a file over the limit or no memory. */
int mod_records_parse(const ModType *type, ModParse *parse, const char *text, size_t length);

/* ---- the records of all the mods ---- */

#define MOD_SOURCE_PATH_SIZE 192
#define MOD_TABLE_ISSUES 8
#define MOD_TABLE_ISSUE_SIZE (MESSAGE_SIZE + 128)

/* A file of records of a mod: a file of content/, or the text in the file of a city, a building or a block (map_check.h). */
typedef struct ModSource {
    char mod[MOD_NAME_SIZE];
    char file[MOD_SOURCE_PATH_SIZE]; /* where the bytes are: a path for the read function */
    const char *text;                /* of a map file: its records, or an empty text. NULL for a file of content/ */
    size_t length;
} ModSource;

/* Read a file into "buffer" (at most "size" bytes). Return the length, or -1 when it cannot be read. */
typedef int (*ModReadFn)(void *context, const char *file, char *buffer, size_t size);

#define MOD_SECTIONS_MAX 65536 /* of all the mods together */
#define MOD_RECORDS_FORMAT 1
#define MOD_RECORDS_NAME "records.ini"

/* The entries of a catalog. Every entry is a struct with "char mod[MOD_NAME_SIZE]" first and then the record. The place of a thing of a mod is its
 * number less the first number of the type. The things of the game that a patch changed come after the last place of the mods. An entry with an
 * empty "mod" holds nothing: the text has no record with that number.
 *
 * A type with many possible numbers and no things of the game can have a table that grows. Then "entries" is NULL or comes from malloc, "room" is its
 * number of entries, and only the places below "count" are there. */
typedef struct ModTable {
    const ModType *type;
    void *entries; /* room for mod_type_places(type), or for "room" when the table grows */
    int grows;
    int room;
    size_t entry_size;
    size_t record_at; /* the place of the record in an entry */
    size_t unsafe_at; /* the place of an int in an entry that gets 1 for a record with unsafe_limits, or 0 for no such int */
    int count;        /* one more than the last place that holds a record of a mod */
    int issue_count;
    char (*issues)[MOD_TABLE_ISSUE_SIZE]; /* room for MOD_TABLE_ISSUES */
} ModTable;

/* All the places of a table: type->max_records for the mods, and then type->game_count for the game. */
int mod_type_places(const ModType *type);
/* The number of a place, and the place of a number or -1. */
int mod_type_number(const ModType *type, int place);
int mod_type_place(const ModType *type, int number);

/* The number of the thing <mod>:<name> (no case), or -1. A thing of the game always has its number, also when no patch changed it. */
int mod_table_number(const ModTable *table, const char *mod, const char *name);

/* Fill a table from a records file. No text gives an empty table. A record that cannot be read is an issue, and the stand-in of its type takes its
 * place. Return "count". */
int mod_table_read(ModTable *table, const char *text, size_t length);

/* The place of the record <mod>:<name> of a mod (no case), or -1. */
int mod_table_find(const ModTable *table, const char *mod, const char *name);

#endif /* SR_MOD_RECORDS_H */
