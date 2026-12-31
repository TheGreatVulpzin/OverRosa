/* The fights of the server: how much each human is in one (combat_records.h). A client counts on its own (src/client/setup/combat_view.c). */
#ifndef SR_COMBAT_H
#define SR_COMBAT_H

#include "combat_records.h"
#include "sr_types.h"

#ifdef SR_OVERROSA_TABLES

/* Read the rules of the active mods. All fights end. */
void combat_reload(void);
const CombatRecord *combat_rules(void);

/* A human got a wound from a player. Call it after the health changed. The player can be -1, and the own player does not count. */
void combat_hurt(int player, int human, int damage, CombatSource source);
/* A human shot. "vel" is the way of the bullet in one tick. */
void combat_shot(int human, const vec3 *pos, const vec3 *vel);
/* The distance from a place to the way of a bullet in its first half of a second. */
float combat_shot_distance(const vec3 *pos, const vec3 *vel, const vec3 *place);

/* From 0 to 100. A number that is no human gives 0. */
float combat_level(int human);
void combat_tick(void);

#else

static __inline void combat_hurt(int player, int human, int damage, CombatSource source) { (void)player; (void)human; (void)damage; (void)source; }
static __inline void combat_shot(int human, const vec3 *pos, const vec3 *vel) { (void)human; (void)pos; (void)vel; }
static __inline float combat_level(int human) { (void)human; return 0.0f; }
static __inline void combat_reload(void) {}
static __inline void combat_tick(void) {}

#endif

#endif /* SR_COMBAT_H */
