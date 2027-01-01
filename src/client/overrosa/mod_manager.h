/* The Mod Manager: the mods of the player. A mod is a folder under overrosa/mods with a manifest (mod.ini).
 * The file overrosa/mods/active.txt lists the ids of the mods that are on, one for each line, and its order is
 * the order of the layers: the last mod wins when two mods hold the same file. This code finds the folders,
 * says which are valid, and writes the list. It has no dependency on the game: it reads and writes the disk
 * through a CacheFs (asset_cache.h), so a test gives it a fake disk. The screen is menu/mod_manager_menu.c. */
#ifndef SR_MOD_MANAGER_H
#define SR_MOD_MANAGER_H

#include <stdint.h>

#include "asset_cache.h"

#define MOD_MANAGER_MAX 64

typedef enum ModProblem {
    MOD_OK,
    MOD_NO_MANIFEST,   /* no mod.ini, or it is too big */
    MOD_BAD_MANIFEST,  /* the id is not the name of the folder, or a field is not allowed */
    MOD_NEWER_API,     /* the mod needs a newer client */
    MOD_HAS_SCRIPTS    /* a scripts folder, which this client does not accept */
} ModProblem;

typedef struct ModEntry {
    char id[64];
    char name[65];
    char version[32];
    ModProblem problem;
    /* 1 when the mod is in active.txt. A mod with a problem is never on. */
    int active;
    int library; /* 1: it loads when a mod that is on needs it, so mod_manager_scan leaves it out */
    int files;
    uint64_t bytes;
} ModEntry;

/* Set the disk. */
void mod_manager_init(const CacheFs *fs);

/* Read the mod folders and active.txt. The mods that are on come first, in the order of the layers, then the
 * others by name. A library (library=true in mod.ini) is not in the list. Return the number of mods (at most "max"). A name in active.txt that has no folder is left
 * out. */
int mod_manager_scan(ModEntry *mods, int max);

/* The number of mods that are on. */
int mod_manager_active_count(const ModEntry *mods, int count);

/* Turn a mod on or off. A mod that is turned on goes to the end of the mods that are on (it wins over the
 * others). A mod with a problem stays off, and so does one more than ASSET_MAX_MODS. Return the new
 * index of the mod, or -1 when nothing changed. */
int mod_manager_toggle(ModEntry *mods, int count, int index);

/* Write active.txt from the mods that are on. Return 1 when the file was written. */
int mod_manager_save(const ModEntry *mods, int count);

/* A short text for a problem ("Has scripts"). */
const char *mod_manager_problem_text(ModProblem problem);

#endif /* SR_MOD_MANAGER_H */
