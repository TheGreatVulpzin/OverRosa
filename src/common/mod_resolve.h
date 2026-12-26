/* From the files of all the mods to flat records.
 *
 * A file of a mod can say more than the values of one thing: a record starts from its parent, a patch changes a thing of another mod, a tag
 * names a group, a condition turns a section off, and an option of the owner gives a value. The code here works all of that out one time, on
 * the server. What is left is a list of records with plain values, which the reader of mod_records.h takes. No client does this work.
 *
 * The rules (docs/mod-design.md, section 2):
 *   - The conditions and the options come first, then the parent, then the patches of the record.
 *   - A record takes the keys of its parent, with the patches of the parent, but not the title, the price, the shop and the mark "template".
 *     A patch of a group that holds both counts one time.
 *   - The number of a key is the last "=", then every "*=", then every "+=" and "-=". So the order of two mods does not matter for these.
 *     Two "=" on one key are a conflict. The later mod wins, and a warning names both.
 *   - A name with no mod id is a thing of the mod that wrote it, also when the record of another mod takes the value.
 *
 * The code works in memory only. It never writes to the folder of a mod, because a package of the Workshop has a hash for each file.
 * It has no dependency on the game.
 */
#ifndef SR_MOD_RESOLVE_H
#define SR_MOD_RESOLVE_H

#include <stddef.h>

#include "mod_package.h"
#include "mod_records.h"

#define MOD_PARENT_LEVELS 4
#define MOD_SECTIONS_MAX 8192 /* of all the mods together */

typedef struct ModResolveInput {
    const ModPackage *const *packages; /* in the order of the load (mod_package_order), with the values of the options */
    int package_count;
    const ModSource *sources; /* the files of content/, mod by mod in the same order. "mod" is the id of a package */
    int source_count;
    ModReadFn read;
    void *context;
    /* The things of the game as sections of a file, or NULL. A record can start from one of them, and a patch can change one. */
    const char *game;
    size_t game_length;
} ModResolveInput;

typedef struct ModResolvedRecord {
    const ModType *type;
    const char *mod; /* the id of the mod, or MOD_GAME */
    const char *name;
    int source;       /* the number of the file, or -1 for a thing of the game */
    int line;
    const char *tags; /* "mod:tag,mod:tag", or an empty text */
    const char *text; /* the section, with its header, its type and its keys. The keys of a script (x.<name>) are not in it */
    size_t length;
    int unsafe; /* 1: a mod with unsafe_limits=yes made the record or changed it, so its values can be past the limits */
} ModResolvedRecord;

typedef struct ModTexts {
    int count;
    char (*items)[MOD_TABLE_ISSUE_SIZE];
} ModTexts;

/* Add a text to a list. Return 0 with no memory. */
int mod_texts_add(ModTexts *list, const char *text);

/* The file of a source as a message shows it: content/<file>.ini, with no folder of the disk. */
const char *mod_source_name(const ModSource *source);

typedef struct ModResolved {
    /* In the order of the files. A thing of the game is here only when a patch changed it, and these come first. */
    ModResolvedRecord *records;
    int count;
    ModTexts issues;   /* a section that is left out */
    ModTexts warnings; /* what the author or the owner must look at */
    ModTexts changes;  /* each key that a patch changed */
    void *memory;
} ModResolved;

/* Return NULL when the memory is missing. */
ModResolved *mod_resolve(const ModResolveInput *input);

void mod_resolved_free(ModResolved *resolved);

/* The record <mod>:<name> of a type (no case), or NULL. "type" may be NULL. */
const ModResolvedRecord *mod_resolved_find(const ModResolved *resolved, const ModType *type, const char *mod, const char *name);

#endif /* SR_MOD_RESOLVE_H */
