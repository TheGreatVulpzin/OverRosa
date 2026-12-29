/* The keys of a team. See team_records.h. */
#include "team_records.h"

#include <stdio.h>

#include "mod_parts.h"

static const char *const join_words[] = {"manager", "open", "closed", NULL};

#define FIELD(f) offsetof(TeamRecord, f), sizeof(((TeamRecord *)0)->f)
#define PLACES(key, bits, text) \
    {#key, MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(key), .read = map_location_read_key, .expected = MAP_LOCATION_EXPECTED, .flags = bits, .help = text}

static const ModKey team_keys[] = {
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The name that the players see. With no key it is the name of the section"},
    {"color", MOD_KEY_VEC3, MOD_UNIT_NONE, FIELD(color), .min = 0, .max = 1, .standard = "1, 1, 1", .help = "The color of the team: red, green, blue"},
    PLACES(base, MOD_KEY_NEEDED | MOD_KEY_HIDE, "The base: a building or a location. With none the team has no base, and nobody can join it"),
    PLACES(join_location, MOD_KEY_SERVER, "Where a player with no team joins. With no key it is the room area1 of the base, or the whole base"),
    PLACES(vehicle_spawn, MOD_KEY_SERVER, "Where the vehicles of the team appear. With no key they are the places of a base of the game"),
    PLACES(player_spawn, MOD_KEY_SERVER, "Where the players of the team start a round. With no key it is the room where they join"),
    {"phone_number", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(phone_number), .min = TEAM_PHONE_MIN, .max = TEAM_PHONE_MAX,
     .help = "The number of the first phone of the team. The second one has the next number. With no key the game gives a free number"},
    {"shares", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(shares), .standard = "yes", .help = "The team is a company with shares. With no it has only its account"},
    {"join_rule", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(join_rule), .words = join_words, .standard = "manager", .flags = MOD_KEY_SERVER,
     .help = "Who can join at the place: the first player and then only with the manager there (manager), each player (open), or nobody (closed)"},
    {"max_players", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(max_players), .min = 1, .max = 256, .flags = MOD_KEY_SERVER, .help = "How many players the team takes. With no key there is no limit"},
};

static const ModKeyGroup team_groups[] = {MOD_OWN(team_keys)};

const char *team_record_title(const TeamRecord *r)
{
    return r->title[0] != 0 ? r->title : r->name;
}

const ModType mod_type_team = {
    .name = "team", .record_size = sizeof(TeamRecord), .max_sections = TEAM_NUMBERS - TEAM_FIRST_NEW, .max_records = TEAM_NUMBERS - TEAM_FIRST_NEW, .first_number = TEAM_FIRST_NEW,
    .game = MOD_TARGET_TEAM, .game_count = TEAM_COMPANIES, .groups = team_groups, .group_count = MOD_COUNT(team_groups),
    .help = "A company, or another team that a player can join",
};
