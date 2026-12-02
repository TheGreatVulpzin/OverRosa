/* The asset layer: the files that the game reads from its data folders, and the mods that can
 * replace them. See assets.c. */
#ifndef SR_ASSETS_H
#define SR_ASSETS_H

#include <stddef.h>

/* The mod API that this build supports. A mod needs min_api in its manifest not above this number. */
#define ASSET_API 1
#define ASSET_MAX_MODS 8
#define ASSET_PATH_SIZE 192
#define ASSET_MOD_ROOT "overrosa/mods"

/* Give the path of the file to read for a game path such as "texture/desert01.png". The path is the
 * file of the last active mod that holds the game path, or the game path itself. A game path that
 * names no slot is never replaced. Return 1 when a mod file is chosen, 0 for the game file, and -1
 * when the result does not fit in "size". */
int asset_path(const char *path, char *out, size_t size);

/* Open the file of asset_path for binary reading. Return NULL when it does not open. */
void *asset_open(const char *path);

/* Fill list number "list" with the names of a slot folder ("data/block", "data/texture" and the
 * others), with no extension. The names of the game files come first, sorted, then the names that
 * only the mods hold, in the order of the mods. So a mod never changes the position of a game
 * file. Return the number of names, or -1 for a folder that is not a slot folder. */
int asset_list(const char *folder, int list);

/* Set the active mods, from the first to the last. A later mod wins. A mod that is not valid is
 * left out (see mod_valid in assets.c). Return the number of mods that are active. */
int asset_mods_set(const char *const *ids, int count);

/* Set the active mods from the list file overrosa/mods/active.txt (one id for each line). A missing
 * file means no mods. Return the number of mods that are active. */
int asset_mods_load(void);

int asset_mod_count(void);
const char *asset_mod_id(int index);

#endif /* SR_ASSETS_H */
