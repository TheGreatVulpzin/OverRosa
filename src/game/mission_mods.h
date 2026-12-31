/* The missions of the mods in the game (type=mission, common/mission_records.h).
 *
 * A mission that runs has a place in a table of its own, so the 16 places of a team in the game block and their packets stay as they are. It has parts: one
 * for each team, or one for the player or for the whole server. Each part has its own progress. The first part whose needed objectives are complete gets
 * the reward, and the mission ends for all.
 *
 * With no mission of a mod the draw of the game (createscenario_world) does not change. A mod that changes a mission of the game, or that has a mission
 * with a weight, gets into the same draw here. A mission of the game with only another weight still runs in the code of the game, and one with another
 * key runs here from its record. */
#ifndef SR_MISSION_MODS_H
#define SR_MISSION_MODS_H

#include "mission_records.h"
#include "wire.h"

/* The slots of the missions of the mods. The ones after them have the missions of the game of a new team, for a client that cannot see them. */
#define MISSION_RUN_SLOTS 48

/* How a mission ends. */
typedef enum MissionChange { MISSION_COMPLETE, MISSION_FAIL, MISSION_CANCEL } MissionChange;

#ifdef SR_OVERROSA_TABLES

/* Read the missions of the game and of the active mods. The other records can name a mission in a condition, so this comes first. */
void mission_mods_reload(void);
/* How many missions the mods add. */
int mission_mods_count(void);
/* The number of a name in a record of the mod "mod", or -1. */
int mission_mods_find(const char *mod, const char *ref);
const MissionRecord *mission_mods_record(int number, const char **mod);
/* The places of the map changed. */
void mission_mods_level_changed(void);
void mission_mods_tick(void);

/* ---- the draw of the game ---- */

/* Say if a mod changes the draw. */
int mission_mods_change_draw(void);
/* Give a mission to some of the teams. The ones that got their turn come to the front of "teams". Return how many they are, at least 1. "with_trades" says
 * that it is the hour of the trades. */
int mission_mods_draw(int *teams, int count, int with_trades);
/* The missions of a team that came from the draw. A trade counts as two, as in the game. */
int mission_mods_drawn(int team);
/* Say if a mission runs, so a round does not end before its time. */
int mission_mods_run(void);
/* The part of the account of a team that a mission gave and that is spent. The price of a sale counts it. */
int mission_mods_spent(int team);

/* ---- what players and actions do ---- */

/* The player puts an item in the bank of the own base. Return 1 when it was the item of a mission. */
int mission_mods_bank(int player, int item);

/* A list of names in a record of the mod "mod". "player" can be -1 for an action with no user. Each call returns 1 when it changed something. */
int mission_mods_start(const char *mod, const char *names, int player);
int mission_mods_end(const char *mod, const char *names, int player, MissionChange change);
/* Add to an objective. "objective" is empty for the first one. */
int mission_mods_add(const char *mod, const char *names, const char *objective, int player, int amount);
int mission_mods_complete_objective(const char *mod, const char *names, const char *objective, int player);
/* Show a hidden objective in the list of the mission. */
int mission_mods_show_objective(const char *mod, const char *names, const char *objective, int player);

/* A team completed a mission that the code of the game runs. "kind" is Mission.kind. */
void mission_mods_game_completed(int team, int kind);
/* Say if the player has the mission now, or if the player or the team of the player completed it in this round. */
int mission_mods_active(int number, int player);
int mission_mods_completed(int number, int player);

/* ---- the client ---- */

/* The server told about a slot. */
void missions_told(const WireMission *mission);
void missions_told_clear(void);
/* The mission in a slot, or NULL. */
const WireMission *mission_told(int slot);

#else

static __inline void mission_mods_reload(void) {}
static __inline const MissionRecord *mission_mods_record(int number, const char **mod) { (void)number; (void)mod; return NULL; }
static __inline const WireMission *mission_told(int slot) { (void)slot; return NULL; }
static __inline void mission_mods_level_changed(void) {}
static __inline int mission_mods_run(void) { return 0; }
static __inline int mission_mods_drawn(int team) { (void)team; return 0; }
static __inline int mission_mods_bank(int player, int item) { (void)player; (void)item; return 0; }
static __inline int mission_mods_spent(int team) { (void)team; return 0; }
static __inline void mission_mods_tick(void) {}
static __inline int mission_mods_find(const char *mod, const char *ref) { (void)mod; (void)ref; return -1; }
static __inline int mission_mods_active(int number, int player) { (void)number; (void)player; return 0; }
static __inline int mission_mods_completed(int number, int player) { (void)number; (void)player; return 0; }
static __inline int mission_mods_start(const char *mod, const char *names, int player) { (void)mod; (void)names; (void)player; return 0; }
static __inline int mission_mods_end(const char *mod, const char *names, int player, MissionChange change)
{
    (void)mod; (void)names; (void)player; (void)change;
    return 0;
}
static __inline int mission_mods_add(const char *mod, const char *names, const char *objective, int player, int amount)
{
    (void)mod; (void)names; (void)objective; (void)player; (void)amount;
    return 0;
}
static __inline int mission_mods_complete_objective(const char *mod, const char *names, const char *objective, int player)
{
    (void)mod; (void)names; (void)objective; (void)player;
    return 0;
}
static __inline void mission_mods_game_completed(int team, int kind) { (void)team; (void)kind; }
static __inline int mission_mods_show_objective(const char *mod, const char *names, const char *objective, int player)
{
    (void)mod; (void)names; (void)objective; (void)player;
    return 0;
}

#endif

#endif /* SR_MISSION_MODS_H */
