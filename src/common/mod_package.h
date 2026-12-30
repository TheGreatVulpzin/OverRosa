/* What a mod needs from other mods, and the options that it gives to the owner of a server. Both are in mod.ini.
 *
 *   requires=demo.guns 1.2, lib.sounds     mods that must be there. They come first
 *   optional=demo.medkit 1.0               mods that come first when they are there
 *   after=city.shops                       the order only
 *   conflicts=old.guns                     mods that cannot run together with this one
 *   library=true                            this mod only helps other mods. It loads when another mod names it in requires or optional
 *
 *   [option.rifle_price]                   a value that the owner of the server can change
 *   title=Price of the rifle
 *   kind=int
 *   default=700
 *
 * SubVulpes has the same list for its mods and its plugins, and its plugins have settings. The form of a need, the rule of a version, and the
 * limits of an option are the ones of SubVulpes, so one mod works in its Workshop and in a folder with no change. The names map one to one:
 * kind bool, int, number, text and choice are the types flag, int, float, text and choice of a setting. title is label, and description is help.
 *
 * The code has no dependency on the game.
 */
#ifndef SR_MOD_PACKAGE_H
#define SR_MOD_PACKAGE_H

#include <stddef.h>

#include "mod_keys.h"

/* The limits of SubVulpes, with the end of the text. */
#define MOD_ID_SIZE 48
#define MOD_VERSION_SIZE 24
#define MOD_NEEDS_MAX 8
#define MOD_OPTIONS_MAX 32
#define MOD_OPTION_NAME_SIZE 33
#define MOD_OPTION_VALUE_SIZE 64
#define MOD_OPTION_CHOICES_MAX 8
#define MOD_OPTION_CHOICE_SIZE 24

typedef struct ModNeed {
    char id[MOD_ID_SIZE];
    char version[MOD_VERSION_SIZE]; /* the lowest version, or an empty text */
} ModNeed;

typedef struct ModNeeds {
    int count;
    ModNeed items[MOD_NEEDS_MAX];
} ModNeeds;

typedef enum ModOptionKind { MOD_OPTION_BOOL, MOD_OPTION_INT, MOD_OPTION_NUMBER, MOD_OPTION_TEXT, MOD_OPTION_CHOICE } ModOptionKind;

typedef struct ModOption {
    char name[MOD_OPTION_NAME_SIZE];
    char title[64];
    char description[128];
    int kind;   /* ModOptionKind */
    int player; /* 1: each player sets it, and it never changes the game */
    int has_min, has_max;
    double min, max;
    int choice_count;
    char choices[MOD_OPTION_CHOICES_MAX][MOD_OPTION_CHOICE_SIZE];
    char default_value[MOD_OPTION_VALUE_SIZE];
    char value[MOD_OPTION_VALUE_SIZE]; /* the default, or the value of the owner (mod_options.h) */
} ModOption;

typedef struct ModPackage {
    char id[MOD_NAME_SIZE];
    char version[32];
    ModNeeds requires, optional, after, conflicts;
    int unsafe_limits; /* 1: the numbers of the mod can go past the limits with MOD_KEY_PLAY. The owner of a server must allow it (HostConfig) */
    int library; /* 1: mod_package_order leaves the mod out, with no message, when no other mod needs it */
    int option_count;
    ModOption options[MOD_OPTIONS_MAX];
    char wrong[MESSAGE_SIZE]; /* the first problem, with its line. The mod must stay out. Or an empty text */
    char note[MESSAGE_SIZE];  /* the first thing that the author must look at. The mod can run. Or an empty text */
} ModPackage;

/* Read mod.ini. Return 1 when "wrong" is empty. */
int mod_package_read(const char *text, size_t length, ModPackage *out);

/* Say if an id is good for the Workshop: a-z, 0-9, _, - and ., from 1 to 47 of them. */
int mod_id_ok(const char *id);

/* Say if the version "have" is "want" or a later one. Only the groups of digits at the start count, so 1.2.0-beta is 1.2.0. */
int mod_version_at_least(const char *have, const char *want);

/* The option with a name, or NULL. */
const ModOption *mod_option_find(const ModPackage *package, const char *name);

/* Give an option a value. Return 1, or 0 with a text in "why" for a value that the option does not take. The text starts with "key". */
int mod_option_set(ModOption *option, const char *key, const char *value, char *why, size_t why_size);

/* Tell why a mod stays out. "package" is its number. */
typedef void (*ModPackageTell)(void *user, int package, const char *text);

/* Put the mods in the order of the load: each mod comes after the mods that it names, and the rest keeps the order that the caller gives. A mod
 * with a need that is missing or too old stays out, and so does each mod that needs it. A library that no mod needs stays out too. "order" gets the numbers of the mods that stay.
 * Return how many there are, or -1 with no memory. */
int mod_package_order(const ModPackage *const *packages, int count, int *order, ModPackageTell tell, void *user);

#endif /* SR_MOD_PACKAGE_H */
