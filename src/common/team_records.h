/* The records of the teams: the sections of content/<file>.ini with type=team.
 *
 * The five companies of the game have records too (game_records.c), so a patch changes one of them, and base=none takes it away. A new record is a new
 * team: another company, or a team with no shares, such as the police. A team names places that the map or a mod already has (map_place.h), so the
 * same team works on the map of the game and on a new one. The code has no dependency on the game: src/game/teams.h runs the records. */
#ifndef SR_TEAM_RECORDS_H
#define SR_TEAM_RECORDS_H

#include "map_place.h"
#include "mod_records.h"

/* The numbers of the teams. 0 to 4 are the companies, and the game uses 5 to 7 for something else (6: the bots, 7: a player with no team). */
#define TEAM_COMPANIES 5
#define TEAM_BOTS 6
#define TEAM_NONE 7
#define TEAM_FIRST_NEW 8
#define TEAM_NUMBERS 256 /* one for each player */

#define TEAM_PHONE_MIN 1000
#define TEAM_PHONE_MAX 9998 /* the second phone of a team has the next number */

/* The order of the words of the key "join_rule". */
typedef enum TeamJoinRule { TEAM_JOIN_MANAGER, TEAM_JOIN_OPEN, TEAM_JOIN_CLOSED } TeamJoinRule;

typedef struct TeamRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE]; /* empty: the name of the section */
    float color[3];
    char base[MAP_LOCATION_SIZE]; /* MOD_NONE: the team has no base, so nobody can join it */
    char join_location[MAP_LOCATION_SIZE], vehicle_spawn[MAP_LOCATION_SIZE], player_spawn[MAP_LOCATION_SIZE]; /* empty: the ones of the base */
    int phone_number; /* 0: the game gives it one */
    int shares;
    int join_rule; /* TeamJoinRule */
    int max_players; /* 0: no limit */
} TeamRecord;

/* The name that a player reads. */
const char *team_record_title(const TeamRecord *record);

extern const ModType mod_type_team;

#endif /* SR_TEAM_RECORDS_H */
