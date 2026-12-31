/* The names of the things of a mod and of the game.
 *
 *   <name>            a thing of the same mod
 *   <mod id>:<name>   a thing of another mod
 *   overrosa:<name>   a thing of the game
 *   none              nothing, for a key that says so
 *
 * The lists of the names of the game are here, so a mod never writes a number of the game. The code has no dependency on the game.
 */
#ifndef SR_MOD_NAMES_H
#define SR_MOD_NAMES_H

#include <stddef.h>

/* The names of the game come after this word: the things of the original game, and the things that OverRosa adds. No mod can have this id. */
#define MOD_GAME "overrosa"
#define MOD_GAME_PREFIX MOD_GAME ":"
#define MOD_NONE "none"
#define MOD_REF_SIZE 128

/* The kinds of thing that a key can name. */
typedef enum ModTarget {
    MOD_TARGET_NONE,
    MOD_TARGET_MODEL,
    MOD_TARGET_TEXTURE,
    MOD_TARGET_SOUND, /* a file, or for a key that takes a name a record with type=sound */
    MOD_TARGET_BUILDING, /* a file of data/building */
    MOD_TARGET_ITEM,
    MOD_TARGET_BULLET,
    MOD_TARGET_VEHICLE,
    MOD_TARGET_EFFECT, /* an effect or a sound */
    MOD_TARGET_SHOP,
    MOD_TARGET_ACTION,
    MOD_TARGET_PROP,
    MOD_TARGET_STATUS,
    MOD_TARGET_LOCATION,
    MOD_TARGET_SPAWN_POINT,
    MOD_TARGET_TEAM,
    MOD_TARGET_MISSION,
    MOD_TARGET_INPUT,
    MOD_TARGET_ENTITY, /* a thing that can be in the world: an item, a vehicle or a prop */
    MOD_TARGET_PRODUCT, /* a thing that a shop can sell: an entity or an action */
    MOD_TARGET_COUNT
} ModTarget;

/* The word for a kind of thing: "model", "effect". The kinds model, texture and sound are also the folders of the files. */
const char *mod_target_name(ModTarget target);

/* The kinds that a target stands for, from 0. An entity, a product and an effect have more than one, and any other target has only itself.
 * MOD_TARGET_NONE is the end. */
ModTarget mod_target_kind(ModTarget target, int number);

/* The names of the game of one kind, from 0 with no gap, with no prefix. The number of an item or a bullet is its number in the game. */
int mod_game_count(ModTarget target);
const char *mod_game_name(ModTarget target, int number);
int mod_game_find(ModTarget target, const char *name);

/* Compare two names with no case. */
int mod_name_equal(const char *a, const char *b);

/* The name of a section or of a file: the file name rule of the game, with no space and no colon. */
int mod_name_ok(const char *name);

/* The name of an event, a point or a shop: letters, digits and _. "size" is the room with the end. */
int mod_word_ok(const char *name, size_t size);

/* Say if a text can name a thing. "none" is a good name too. */
int mod_ref_ok(const char *ref);

/* Split the name of a thing into the mod id and the name. A name with no mod id gets the id "mod". Return 0 when a part is too long. */
int mod_ref_split(const char *ref, const char *mod, char *out_mod, char *out_name, size_t size);

/* Take the next name of a list with commas and move "at" after it. Return 0 at the end. The spaces around a name go away. */
int mod_list_next(const char **at, char *out, size_t size);

/* Cut the weight off a name: "spark*3" becomes "spark" and gives 3. A name with no weight gives 1, and a wrong weight gives 0. */
#define MOD_WEIGHT_MAX 1000
int mod_name_weight(char *name);

#endif /* SR_MOD_NAMES_H */
