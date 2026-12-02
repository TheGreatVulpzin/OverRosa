/* The core of the asset layer: which file a game path gives, and which names a slot folder holds.
 *
 * The core has no dependency on the game. It reads the disk only through the functions of an
 * AssetFs, so a test program can give it a fake disk. The game gives it the real disk (assets.c).
 * See assets.c for the layers.
 */
#ifndef SR_ASSET_CORE_H
#define SR_ASSET_CORE_H

#include <stddef.h>

#include "asset_slots.h"

/* The mod API that this build supports. A mod needs min_api in its manifest not above this number. */
#define ASSET_API 1
#define ASSET_MAX_MODS 8
#define ASSET_MAX_ENTRIES 4096
#define ASSET_PATH_SIZE 192
#define ASSET_NAME_SIZE 64
#define ASSET_MOD_ROOT "overrosa/mods"
#define ASSET_CACHE_ROOT "overrosa/cache"
#define ASSET_HASH_SIZE 64

/* One file of a session mod: a game path and the SHA-256 of the file (64 lower case hex digits).
 * The file is in the cache under that name. */
typedef struct AssetEntry {
    const char *path;
    const char *hash;
} AssetEntry;

/* The disk. Every path is relative to the folder of the game. */
typedef struct AssetFs {
    void *context;
    /* Return 1 when a file or a folder with this path exists. */
    int (*exists)(void *context, const char *path);
    /* Read a small text file into "text" (a final 0 is added). Return the length, or -1 when the
     * file is missing or does not fit in "size". */
    int (*read_text)(void *context, const char *path, char *text, int size);
    /* Call visit(user, name) for each file (not folder) in a folder. */
    void (*list)(void *context, const char *folder, void (*visit)(void *user, const char *name), void *user);
} AssetFs;

/* Set the disk and drop every mod and every session. */
void asset_core_init(const AssetFs *fs);

/* The local layer: the folders under overrosa/mods/. A mod is valid when its folder holds a manifest
 * (mod.ini) with an id that is the name of the folder and a min_api from 1 up to ASSET_API, and has
 * no scripts folder. The core lists the files of each valid mod once, here, so a later lookup does
 * not touch the disk. Return the number of mods that are active. */
int asset_core_mods_set(const char *const *ids, int count);

/* The same, with the ids read from overrosa/mods/active.txt (one for each line, # starts a comment). */
int asset_core_mods_load(void);

int asset_core_mod_count(void);
const char *asset_core_mod_id(int index);

/* The session layer: the mods that a server offers, with the files in the cache by hash. Begin a
 * session (this drops an earlier one), add the mods in order, end it when the player leaves. A path
 * that names no slot, or a hash that is not 64 lower case hex digits, leaves an entry out. */
void asset_core_session_begin(void);
int asset_core_session_add(const char *id, const AssetEntry *entries, int count);
void asset_core_session_end(void);
int asset_core_session_active(void);
int asset_core_session_mod_count(void);

/* A number that grows each time the layers change. */
unsigned asset_core_generation(void);

/* The path to read for a game path such as "texture/desert01.png". The first layer that has the
 * file wins: the session mods (last first), the local mods (last first), then the game file, which
 * is the game path itself. A game path that names no slot is never replaced. Return 1 when a mod
 * file is chosen, 0 for the game file, and -1 when the result does not fit in "size". */
int asset_core_path(const char *path, char *out, size_t size);

/* Say if a game path is a world file: the city, a building or a block, or a material picture that
 * the game does not have. A world file changes the simulation. */
int asset_core_is_world_path(const char *path);

/* Add to a name list the names that only the mods hold for a slot folder. "names" holds "count"
 * names of ASSET_NAME_SIZE bytes (the names of the game files, with the extension). A name that the
 * list holds already is left out, with no case. The new names of one mod are sorted, the local mods
 * come before the session mods, and the list never grows past "max". While a session is on, the
 * local mods add nothing to a world slot. Return the new count. */
int asset_core_add_names(const AssetSlot *slot, char (*names)[ASSET_NAME_SIZE], int count, int max);

#endif /* SR_ASSET_CORE_H */
