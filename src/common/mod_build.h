/* The records file: the text with all the records of all the mods, each with its number (the form is in mod_records.h).
 *
 * The server makes it one time from the mod.ini files and the files of content/. It puts the mods in the order of their needs (mod_package.h),
 * works out parents, patches, tags and options (mod_resolve.h), and gives each record its number. There are two texts with the same records and
 * the same numbers. The game of the server reads the full one. A client gets the other one, which has no key of the server.
 *
 * One file for the whole server, and a number in each section, is what other engines do too (docs/modular.md, S14). A patch can change a
 * thing of another mod, so a file for each mod would not be the file that the author wrote.
 *
 * The code has no dependency on the game, and it never writes to a disk.
 */
#ifndef SR_MOD_BUILD_H
#define SR_MOD_BUILD_H

#include <stddef.h>

#include "mod_options.h"
#include "mod_resolve.h"

typedef struct ModBuildInput {
    const ModSource *mods; /* the id of each mod and the path of its mod.ini. The needs of the mods can change the order */
    int mod_count;
    const ModSource *sources; /* the files of content/ and every map file of the mods. The files of one mod keep their order */
    int source_count;
    const ModOptionValue *options; /* the values of the owner for the options of the mods, or NULL */
    int option_count;
    int keep_libraries; /* 1: a library stays with no mod that needs it, for a tool that checks it */
    ModReadFn read;
    void *context;
} ModBuildInput;

typedef struct ModBuildText {
    char *bytes; /* with a final 0 */
    size_t length;
} ModBuildText;

typedef struct ModBuild {
    int count; /* the records. With no record the two texts are empty */
    ModBuildText server;
    ModBuildText client;
    ModTexts issues;   /* a mod or a section that is left out */
    ModTexts warnings; /* what the author or the owner must look at */
    ModTexts changes;  /* each key that a patch changed */
} ModBuild;

/* Return NULL when the memory is missing. */
ModBuild *mod_build(const ModBuildInput *input);

void mod_build_free(ModBuild *build);

#endif /* SR_MOD_BUILD_H */
