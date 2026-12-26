/* The values that the owner of a server gives to the options of the mods (mod_package.h).
 *
 *   ; overrosa/mod_options.ini
 *   [demo.guns]
 *   rifle_price=500
 *
 * The section is the id of the mod, and the key is the name of the option. The file is never in the folder of a mod, so an update of the mod
 * leaves the values alone. A server that keeps the values in its own store, as SubVulpes does for the settings of a plugin, gives the same list
 * with no file (HostConfig.mod_options).
 *
 * A wrong value never stops a mod: the option keeps its default, and the owner gets a text. A value for a mod or an option that is not there does
 * nothing, so it can wait for a mod that is off.
 *
 * The code has no dependency on the game, and it never writes to a disk.
 */
#ifndef SR_MOD_OPTIONS_H
#define SR_MOD_OPTIONS_H

#include <stddef.h>

#include "mod_package.h"
#include "mod_resolve.h"

#define MOD_OPTIONS_FILE "mod_options.ini"
#define MOD_OPTIONS_FILE_MAX_BYTES (256 * 1024)
/* The most values in the file. */
#define MOD_OPTION_VALUES_MAX 4096

/* One value of the owner. The texts belong to the one that makes the list. */
typedef struct ModOptionValue {
    const char *mod;    /* the id of the mod (no case) */
    const char *option; /* the name of the option */
    const char *value;
} ModOptionValue;

/* The values of a file. */
typedef struct ModOptionFile {
    ModOptionValue *values;
    int count;
    ModTexts problems; /* a line that is left out */
    char *memory;      /* the texts of the values */
} ModOptionFile;

/* Read the file of the owner. Return 0 with no memory: the list is then empty. */
int mod_options_read(const char *text, size_t length, ModOptionFile *out);

void mod_options_free(ModOptionFile *file);

typedef void (*ModOptionTell)(void *user, const char *text);

/* Put the values of the list that name this mod into its options. The last value of an option counts. "tell" gets a text for each value that the
 * mod does not take, with no id of the mod in it, and it can be NULL. */
void mod_options_apply(ModPackage *package, const ModOptionValue *values, int count, ModOptionTell tell, void *user);

#endif /* SR_MOD_OPTIONS_H */
