/* The teams in the game: the five companies and the teams of the mods (type=team, common/team_records.h).
 *
 * A team has a number. 0 to 4 are the companies, 6 and 7 are the bots and the players with no team, and a team of a mod starts at 8. The game block has
 * room for the original teams only, so the records of all the teams and their stocks are in tables of their own here. TEAM_FIELD and TEAM_STOCK
 * (logic.h) lead to them.
 *
 * A loop goes over the numbers 0 to team_end() - 1 and takes the ones with team_in_play. The round mode still plays with the first three companies. */
#ifndef SR_TEAMS_H
#define SR_TEAMS_H

#include <stddef.h>

#include "team_records.h"
#include "sr_types.h"
#ifdef SR_OVERROSA_TABLES
#include "map_buildings.h"
#endif

#ifdef SR_OVERROSA_TABLES

/* Read the teams of the game and of the active mods, after the places of the map. Return the number of the teams of the mods. */
int teams_reload(void);

/* One more than the last number that a team can have now. It is above TEAM_NONE. */
int team_end(void);
/* The number of a name in a record of the mod "mod", or -1. */
int team_find(const char *mod, const char *ref);
/* Say if a player can be in the team: a company or a team of a mod, and it has a base. */
int team_in_play(int team);
int team_has_shares(int team);
/* The name and the color (red, green, blue). Each number has one. */
const char *team_title(int team);
const char *team_short_title(int team);
const float *team_color(int team);
/* The number of the first phone. The second one has the next number. */
int team_phone(int team);
int team_has_phone(int number);

/* The registry number of the picture, or -1. */
int team_icon(int team);

/* Say if a player with no team can join at the place, and "manager_there" says if the manager stands there too. */
int team_lets_in(int team, int has_manager, int manager_there);
/* A player with no team is at the place in this tick. The player reads one text for each visit: the one of the join, or why the team does not let the
 * player in. */
void team_tell_visitor(int player, int team, int has_manager, int manager_there);
/* The text for all when the player is the new manager. Return 0 when the team has none. */
int team_manager_text(int team, int player, char *out, size_t size);
/* Tell each client what it cannot know: the bases with no building and the prices of the new companies. */
void teams_tick(void);

/* ---- the level ---- */

/* The level starts: no team has a base. */
void teams_level_begin(void);
/* The team whose base is the building, or -1. "kind" is what the game makes of it (map_buildings_kind). A base is one building, so a second one with the
 * same name gets no team. */
int teams_take_building(const PlannedBuilding *building, const BuildingRole *role, int kind);
/* The level is whole: find the bases with no building, and the other places of the teams. */
void teams_level_changed(void);

/* Say if the base has the two garage doors. */
int team_has_doors(int team);
/* Make a vehicle at the places of the key vehicle_spawn. Return its number, -1 with no free place, or TEAM_NO_PLACES when the team has no such key. */
#define TEAM_NO_PLACES (-2)
int team_new_vehicle(int team, int type, int color);
/* A free place of the key player_spawn. Return 0 when the team has none. */
int team_player_place(int team, vec3 *pos, float *heading);
/* The middle of the base, on the server and on a client. Return 0 when the map has none, or when the client does not know it. */
int team_base_middle(int team, float *x, float *z);

/* ---- the client of a server ---- */

struct WireTeam;
void teams_told(const struct WireTeam *team);
void teams_told_clear(void);

#else

static __inline int teams_reload(void) { return 0; }
static __inline void teams_level_changed(void) {}
static __inline int team_has_phone(int number) { (void)number; return 0; }
static __inline void teams_tick(void) {}

/* The verification builds have the teams of the original game. */
#include <stdio.h>

#include "sr_runtime.h"

static __inline int team_end(void) { return 5; }
static __inline int team_in_play(int team) { return team >= 0 && team < 5; }
static __inline int team_has_shares(int team) { return team_in_play(team); }
static __inline const char *team_title(int team) { return sr_data_teamname[team]; }
static __inline const char *team_short_title(int team) { return team == 0 ? "Goldmen" : team == 2 ? "OXS" : team_title(team); }
static __inline int team_icon(int team) { (void)team; return -1; }
static __inline const float *team_color(int team) { return &sr_data_teamcolor[team * 3]; }
static __inline int team_phone(int team) { return (team + 1) * 0x457; }
static __inline int team_has_doors(int team) { (void)team; return 1; }
static __inline void team_tell_visitor(int player, int team, int has_manager, int manager_there)
{
    (void)player;
    (void)team;
    (void)has_manager;
    (void)manager_there;
}
static __inline int team_manager_text(int team, int player, char *out, size_t size)
{
    snprintf(out, size, "%s is now manager of %s", sr_data_player[player].name, team_title(team));
    return 1;
}
static __inline int team_lets_in(int team, int has_manager, int manager_there)
{
    (void)team;
    return !has_manager || manager_there;
}

#endif

#endif /* SR_TEAMS_H */
