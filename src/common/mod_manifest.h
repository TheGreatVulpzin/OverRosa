/* The manifest of a mod (mod.ini). The client and the host read it with the same code. See mod_manifest.c. */
#ifndef SR_MOD_MANIFEST_H
#define SR_MOD_MANIFEST_H

#include <stddef.h>

#include "mod_message.h"

/* The most bytes of mod.ini. The tools of SubVulpes have the same limit. */
#define MOD_INI_MAX_BYTES 65536

typedef struct ModManifest {
    char id[64];
    char name[65];
    char version[32];
    /* The version of the format of the files (MOD_FORMAT in mod_keys.h). 0: the key is missing or wrong. */
    int format;
    /* The key "required" is for the host: true or false, and has_required says if the key is there. */
    int required;
    int has_required;
    int library;        /* 1: the mod loads only when another mod needs it (MOD_LIBRARY_KEY) */
    char requires[640]; /* the text of the key, for a caller that must find the libraries. mod_package.h checks it */
    char optional[640];
    char wrong[MESSAGE_SIZE]; /* the message about the first value that the reader cannot take, or an empty text */
} ModManifest;

/* Read the text of a manifest. The text is changed. A line is key=value. A line that starts with # or
 * ; is a comment. Spaces around the key and the value are cut. Keys that the reader does not know
 * are ignored. The first section ends the manifest: the options (mod_package.h) come after it. Return 0 when a text is longer than its
 * field. */
int mod_manifest_parse(char *text, ModManifest *out);

/* Say why the values of a manifest are wrong for a mod in the folder "folder". Return NULL when they are good. "newer" (may be NULL) gets 1 when
 * the mod is for a newer version of the program. */
const char *mod_manifest_problem(const ModManifest *manifest, const char *folder, char *why, size_t why_size, int *newer);

#endif /* SR_MOD_MANIFEST_H */
