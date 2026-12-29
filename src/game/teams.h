/* The teams in the game: the five companies and the teams of the mods (type=team, common/team_records.h).
 *
 * A team has a number. 0 to 4 are the companies, 6 and 7 are the bots and the players with no team, and a team of a mod starts at 8. The game block has
 * room for the original teams only, so the records of all the teams and their stocks are in tables of their own here. TEAM_FIELD and TEAM_STOCK
 * (logic.h) lead to them.
 *
 * A loop goes over the numbers 0 to team_end() - 1 and takes the ones with team_in_play. The round mode still plays with the first three companies. */
#ifndef SR_TEAMS_H
#define SR_TEAMS_H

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
/* Say if a player can be in the team: a company or a team of a mod, and it has a base. */
int team_in_play(int team);
int team_has_shares(int team);
/* The name and the color (red, green, blue). Each number has one. */
const char *team_title(int team);
const float *team_color(int team);
/* The number of the first phone. The second one has the next number. */
int team_phone(int team);
int team_has_phone(int number);

/* Say if a player with no team can join at the place, and "manager_there" says if the manager stands there too. */
int team_lets_in(int team, int has_manager, int manager_there);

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

#else

static __inline int teams_reload(void) { return 0; }
static __inline void teams_level_changed(void) {}
static __inline int team_has_phone(int number) { (void)number; return 0; }

/* The verification builds have the teams of the original game. */
#include "sr_runtime.h"

static __inline int team_end(void) { return 5; }
static __inline int team_in_play(int team) { return team >= 0 && team < 5; }
static __inline int team_has_shares(int team) { return team_in_play(team); }
static __inline const char *team_title(int team) { return sr_data_teamname[team]; }
static __inline const float *team_color(int team) { return &sr_data_teamcolor[team * 3]; }
static __inline int team_phone(int team) { return (team + 1) * 0x457; }
static __inline int team_has_doors(int team) { (void)team; return 1; }
static __inline int team_lets_in(int team, int has_manager, int manager_there)
{
    (void)team;
    return !has_manager || manager_there;
}

#endif

#endif /* SR_TEAMS_H */
