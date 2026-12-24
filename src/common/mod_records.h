/* The one reader of the records of a mod.
 *
 * A file content/<file>.ini holds sections [<name>] of more than one type. The key "type" of a section says which record it is. The reader here
 * works for every type of the table (mod_keys.h): it checks each line, and it puts each value in the field that the row names. It has no
 * dependency on the game, so the server, the client, the host and the pack tool read the same record from the same text.
 *
 * A key with the flag MOD_KEY_SERVER is for the server only. mod_records_shared cuts it out of the file that a client gets, and the reader of a
 * client drops it.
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
    int client;      /* 1 for a client: the keys of the server keep their standard value */
} ModParse;

/* Read the sections of one type of a file. A good section adds a record. A bad section adds an issue and no record, and the other sections stay.
 * Return the number of records that the call added, or -1 for a file over the limit or no memory. */
int mod_records_parse(const ModType *type, ModParse *parse, const char *text, size_t length);

/* Check a whole file, with the sections of every type. Return NULL when it is good and has a section. Else return a text, and put the first issue
 * with its line in "why". */
const char *mod_records_check(const char *text, size_t length, char *why, size_t why_size);

/* The number of sections of one type. */
int mod_records_sections(const ModType *type, const char *text, size_t length);

/* The file as a client gets it: the keys of the server left out, and the sections that the server refuses left out. "out" gets a text with a final 0. Return the length, or -1 when it does not
 * fit. */
int mod_records_shared(const char *text, size_t length, char *out, size_t size);

/* ---- the records of all the mods ---- */

#define MOD_SOURCE_PATH_SIZE 192
#define MOD_TABLE_ISSUES 8
#define MOD_TABLE_ISSUE_SIZE (MESSAGE_SIZE + 128)

/* A file of records of a mod. */
typedef struct ModSource {
    char mod[MOD_NAME_SIZE];
    char file[MOD_SOURCE_PATH_SIZE]; /* where the bytes are: a path for the read function */
} ModSource;

/* Read a file into "buffer" (at most "size" bytes). Return the length, or -1 when it cannot be read. */
typedef int (*ModReadFn)(void *context, const char *file, char *buffer, size_t size);

/* The entries of a catalog. Every entry is a struct with "char mod[MOD_NAME_SIZE]" first and then the record. */
typedef struct ModTable {
    const ModType *type;
    void *entries;
    size_t entry_size;
    size_t record_at; /* the place of the record in an entry */
    int max;
    int count;
    int full; /* 1: there were more records than the table holds, so it took none. The two sides then still agree on the numbers */
    int issue_count;
    char (*issues)[MOD_TABLE_ISSUE_SIZE]; /* room for MOD_TABLE_ISSUES */
    /* A rule between the records, or NULL. Return 0 with a text in "why" to leave the record out. A text with the return value 1 is only told. */
    int (*accept)(const struct ModTable *table, void *record, char *why, size_t why_size);
} ModTable;

/* Fill a table from the files, in order. The place of a record in the table is its number, so both sides must give the same files in the same
 * order. A bad record and a name that comes twice in a mod give an issue and take no number. Return the number of records. */
int mod_table_load(ModTable *table, const ModSource *sources, int count, ModReadFn read, void *context, int client);

/* The place of the record <mod>:<name> (no case), or -1. */
int mod_table_find(const ModTable *table, const char *mod, const char *name);

#endif /* SR_MOD_RECORDS_H */
