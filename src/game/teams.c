/* The teams in the game. See teams.h. */
#include "teams.h"

#ifdef SR_OVERROSA_TABLES

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "asset_core.h"
#include "item_parts.h"
#include "logic.h"
#include "map_places.h"
#include "mod_files.h"
#include "objects.h"
#include "record_table.h"
#include "spawn_points.h"
#include "sr_server.h"
#include "vectors.h"
#include "wire.h"

#define ROOM_HEIGHT 4.0f /* of a place with no limit of height: one floor */
#define PLAYERS 256
#define TELL_STEP 15 /* ticks between two looks at what a client knows */
#define NO_PICTURE (-1)

typedef struct TeamEntry {
    char mod[MOD_NAME_SIZE];
    TeamRecord record;
} TeamEntry;

typedef struct TeamPlaces {
    int has_base; /* 1: the base is on this map */
    int is_area; /* 1: the base is no building, so a client cannot find it */
    int phone;
    int icon;
    MapPlaceList vehicles, players;
} TeamPlaces;

int sr_team_records[TEAM_NUMBERS][TEAM_STRIDE / 4];
Stock sr_team_stocks[TEAM_NUMBERS];

static ModTable table = {&mod_type_team};
static TeamRecord *companies; /* with no patch */
static unsigned char is_changed[TEAM_COMPANIES];
static TeamPlaces places[TEAM_NUMBERS];

/* What each client knows (WireTeamPart). 0: nothing. */
static unsigned known[PLAYERS][WIRE_TEAM_PARTS][TEAM_NUMBERS];
static int known_account[PLAYERS];
static unsigned visit_at[PLAYERS][TEAM_NUMBERS]; /* the tick of the last look at a player at the place of a team */
static unsigned now = 1; /* ticks since the start of the program */

/* What the server told this client. */
static struct {
    int is_known;
    float x, z;
} told_bases[TEAM_NUMBERS];

/* ---- the records ---- */

static const TeamRecord *record_of(int team, const char **mod)
{
    return (const TeamRecord *)(const void *)record_table_at(&table, team, mod);
}

int team_end(void)
{
    return TEAM_FIRST_NEW + table.count;
}

int team_in_play(int team)
{
    const TeamRecord *r = record_of(team, NULL);

    /* A company of the game is there before the records load. */
    if (r == NULL)
        return table.entries == NULL && team >= 0 && team < TEAM_COMPANIES;
    return !mod_name_equal(r->base, MOD_NONE);
}

int team_has_shares(int team)
{
    const TeamRecord *r = record_of(team, NULL);

    return team_in_play(team) && (r == NULL || r->shares);
}

const char *team_title(int team)
{
    const TeamRecord *r = record_of(team, NULL);

    if (r != NULL)
        return team_record_title(r);
    return team >= 0 && team < TEAM_FIRST_NEW ? sr_data_teamname[team] : "?";
}

const char *team_short_title(int team)
{
    const TeamRecord *r = record_of(team, NULL);

    return r != NULL ? team_record_short_title(r) : team_title(team);
}

int team_icon(int team)
{
    return record_of(team, NULL) != NULL ? places[team].icon : NO_PICTURE;
}

const float *team_color(int team)
{
    const TeamRecord *r = record_of(team, NULL);

    return r != NULL ? r->color : &sr_data_teamcolor[(team >= 0 && team < TEAM_FIRST_NEW ? team : TEAM_NONE) * 3];
}

int team_phone(int team)
{
    return places[team].phone;
}

int team_has_phone(int number)
{
    int team;

    for (team = 0; team < team_end(); team++)
        if (team_in_play(team) && (number == places[team].phone || number == places[team].phone + 1))
            return 1;
    return 0;
}

/* The numbers that the authors wrote come first. A team with no number, or with one that another team has, then gets a free one. */
static void set_phones(void)
{
    int team, number = TEAM_PHONE_MIN;

    for (team = 0; team < TEAM_NUMBERS; team++)
        places[team].phone = 0;
    for (team = 0; team < team_end(); team++) {
        const TeamRecord *r = record_of(team, NULL);

        if (team_in_play(team) && r != NULL && r->phone_number != 0 && !team_has_phone(r->phone_number) && !team_has_phone(r->phone_number + 1))
            places[team].phone = r->phone_number;
    }
    for (team = 0; team < team_end(); team++) {
        if (!team_in_play(team) || places[team].phone != 0)
            continue;
        while (number < TEAM_PHONE_MAX && (!item_phone_is_free(number) || !item_phone_is_free(number + 1)))
            number += 2;
        places[team].phone = number;
    }
}

int team_find(const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (table.entries == NULL || ref[0] == 0 || !mod_ref_split(ref, mod, other, name, sizeof other))
        return -1;
    return mod_table_number(&table, other, name);
}

int teams_reload(void)
{
    int team, count = 0;

    free(companies);
    companies = (TeamRecord *)(void *)record_table_read(&table, sizeof(TeamEntry), is_changed);
    set_phones();
    for (team = 0; team < team_end(); team++) {
        const char *mod;
        const TeamRecord *r = record_of(team, &mod);

        places[team].icon = r != NULL && r->icon[0] != 0 ? mod_file_number(ASSET_KIND_TEXTURE, mod, r->icon) : NO_PICTURE;
    }
    /* The parts of a building with the color of a company. */
    for (team = 0; team < TEAM_COMPANIES; team++)
        memcpy(&sr_data_buildingtype.parts[0].colors[4 + team], team_color(team), sizeof(vec3));
    for (team = TEAM_FIRST_NEW; team < team_end(); team++)
        count += record_of(team, NULL) != NULL;
    teams_level_changed();
    return count;
}

int team_lets_in(int team, int has_manager, int manager_there)
{
    const TeamRecord *r = record_of(team, NULL);

    if (r == NULL)
        return !has_manager || manager_there;
    if (r->max_players > 0 && *(const int *)TEAM_FIELD(team0_members, team) >= r->max_players)
        return 0;
    return r->join_rule == TEAM_JOIN_OPEN || (r->join_rule == TEAM_JOIN_MANAGER && (!has_manager || manager_there));
}

/* ---- the texts ---- */

static int write_text(int team, int player, const char *message, char *out, size_t size)
{
    const TeamRecord *r = record_of(team, NULL);
    const TeamMessageValues values = {team_title(team), sr_players[player].name, *(const int *)TEAM_FIELD(team0_members, team), r->max_players};

    return team_message_text(out, size, message, &values);
}

int team_manager_text(int team, int player, char *out, size_t size)
{
    const TeamRecord *r = record_of(team, NULL);

    if (r != NULL)
        return write_text(team, player, r->manager_message, out, size);
    snprintf(out, size, "%s is now manager of %s", sr_players[player].name, team_title(team));
    return 1;
}

void team_tell_visitor(int player, int team, int has_manager, int manager_there)
{
    const TeamRecord *r = record_of(team, NULL);
    const unsigned last = visit_at[player][team];
    const char *message;
    char text[TEAM_MESSAGE_SIZE];

    visit_at[player][team] = now;
    if (r == NULL || (last != 0 && now - last <= 1))
        return;
    if (team_lets_in(team, has_manager, manager_there))
        /* With no manager the player becomes the manager, and there is a text for that. */
        message = has_manager ? r->join_message : MOD_NONE;
    else if (r->join_rule == TEAM_JOIN_CLOSED)
        message = r->closed_message;
    else if (r->join_rule == TEAM_JOIN_MANAGER && has_manager && !manager_there)
        message = r->manager_away_message;
    else
        message = r->full_message;
    if (write_text(team, player, message, text, sizeof text))
        actions_show_message(player, text);
}

/* ---- what a client cannot know ---- */

static unsigned read_part(int team, WireTeamPart part, WireTeam *out)
{
    memset(out, 0, sizeof *out);
    out->team = (uint16_t)team;
    out->part = (uint8_t)part;
    if (!team_in_play(team))
        return 0;
    if (part == WIRE_TEAM_BASE) {
        unsigned bits[2];

        out->has_value = places[team].is_area && team_base_middle(team, &out->base[0], &out->base[1]);
        memcpy(bits, out->base, sizeof bits);
        return out->has_value ? (bits[0] * 16777619u ^ bits[1]) | 1u : 0;
    }
    /* The original packets have the prices of the companies of the game. */
    out->has_value = team >= TEAM_COMPANIES && team_has_shares(team);
    if (!out->has_value)
        return 0;
    out->price = TEAM_STOCK(team)->price_int > 0 ? TEAM_STOCK(team)->price_int : 0;
    return (unsigned)out->price + 1u;
}

static void tell_player(int player)
{
    int part, team;

    if (!actions_player_has_records(player))
        return;
    for (part = 0; part < WIRE_TEAM_PARTS; part++)
        for (team = 0; team < TEAM_NUMBERS; team++) {
            WireTeam shown;
            const unsigned value = read_part(team, (WireTeamPart)part, &shown);

            if (known[player][part][team] == value)
                continue;
            if (!actions_show_team(player, &shown))
                return;
            known[player][part][team] = value;
        }
}

void teams_tick(void)
{
    int i;

    now++;
    if (!sr_server || table.entries == NULL)
        return;
    for (i = 0; i < PLAYERS; i++) {
        /* Another player can have the place of one that left. */
        if (sr_players[i].active == 0 || sr_players[i].account != known_account[i]) {
            memset(known[i], 0, sizeof known[i]);
            known_account[i] = sr_players[i].account;
        }
        if (sr_players[i].active != 0 && sr_players[i].is_bot == 0 && (now + (unsigned)i) % TELL_STEP == 0)
            tell_player(i);
    }
}

void teams_told(const WireTeam *team)
{
    if (team->part == WIRE_TEAM_BASE) {
        told_bases[team->team].is_known = team->has_value;
        told_bases[team->team].x = team->base[0];
        told_bases[team->team].z = team->base[1];
    } else if (team->team >= TEAM_COMPANIES) {
        TEAM_STOCK(team->team)->price_int = team->price;
    }
}

void teams_told_clear(void)
{
    int team;

    memset(told_bases, 0, sizeof told_bases);
    for (team = TEAM_COMPANIES; team < TEAM_NUMBERS && !sr_server; team++)
        TEAM_STOCK(team)->price_int = 0;
}

int team_base_middle(int team, float *x, float *z)
{
    const vec3 *min, *max;

    if ((unsigned)team >= TEAM_NUMBERS)
        return 0;
    if (told_bases[team].is_known) {
        *x = told_bases[team].x;
        *z = told_bases[team].z;
        return 1;
    }
    min = TEAM_FIELD(team0_base_min, team);
    max = TEAM_FIELD(team0_base_max, team);
    *x = (min->x + max->x) * 0.5f;
    *z = (min->z + max->z) * 0.5f;
    return min->x < max->x;
}

/* ---- the bases ---- */

void teams_level_begin(void)
{
    const vec3 none = {0.0f, 0.0f, 0.0f};
    int team;

    for (team = 0; team < TEAM_NUMBERS; team++) {
        places[team].has_base = places[team].is_area = 0;
        *(vec3 *)TEAM_FIELD(team0_base_min, team) = *(vec3 *)TEAM_FIELD(team0_base_max, team) = none;
        *(vec3 *)TEAM_FIELD(team0_safe_min, team) = *(vec3 *)TEAM_FIELD(team0_safe_max, team) = none;
        *(float *)TEAM_FIELD(team0_angle, team) = 0.0f;
        *(int *)TEAM_FIELD(team0_num_car_spots, team) = 0;
        memset(TEAM_FIELD(team0_doors, team), 0, 2 * sizeof(DoorBlock));
    }
}

/* Say if the base of a company is the one of the game. The game knows its building by the file and by the role in the map. */
static int is_base_of_game(int team)
{
    const TeamRecord *r = record_of(team, NULL);

    return team < TEAM_COMPANIES && (r == NULL || companies == NULL || strcmp(r->base, companies[team].base) == 0);
}

static int names_building(const char *base, const char *mod, const PlannedBuilding *b, const char *label, const char *kind)
{
    MapPlaceName name;

    while (map_place_next(&base, &name) == 1) {
        if (name.point[0] != 0)
            continue;
        if (b->location >= 0 && !name.has_at && map_location_find(name.mod[0] != 0 ? name.mod : mod, name.name) == b->location)
            return 1;
        if (map_building_is_named(b->name, label, kind, b->x, b->z, &name) ||
            (b->city >= 0 && b->location >= 0 && map_building_is_named(b->old_name, label, kind, b->old_x, b->old_z, &name)))
            return 1;
    }
    return 0;
}

int teams_take_building(const PlannedBuilding *b, const BuildingRole *role, int kind)
{
    int team;

    if (kind >= 0 && kind < TEAM_COMPANIES && team_in_play(kind) && is_base_of_game(kind)) {
        places[kind].has_base = 1;
        return kind;
    }
    for (team = 0; team < team_end(); team++) {
        const char *mod;
        const TeamRecord *r = record_of(team, &mod);

        if (r == NULL || places[team].has_base || !team_in_play(team) || is_base_of_game(team))
            continue;
        if (names_building(r->base, mod, b, role != NULL ? role->label : "", building_kind_word(kind))) {
            places[team].has_base = 1;
            return team;
        }
    }
    return -1;
}

/* The box around a place, with its sides along the axes. A place with no limit of height is one floor high here, because the middle of the box is where
 * the players of a round start. */
static void box_of(const MapPlace *p, vec3 *min, vec3 *max)
{
    const float reach = p->radius > MAP_POINT_REACH ? p->radius : MAP_POINT_REACH;
    float x = reach, z = reach, floor = p->pos.y;

    if (p->kind == MAP_PLACE_BOX) {
        const float s = fabsf(sinf(p->heading)), c = fabsf(cosf(p->heading));

        x = (p->width * c + p->depth * s) * 0.5f;
        z = (p->width * s + p->depth * c) * 0.5f;
    }
    if (p->height <= 0.0f)
        floor = map_ground(p->pos.x, p->pos.z, p->pos.y > 0.0f ? p->pos.y : MAP_NO_FLOOR);
    *min = (vec3){p->pos.x - x, floor, p->pos.z - z};
    *max = (vec3){p->pos.x + x, floor + (p->height > 0.0f ? p->height : ROOM_HEIGHT), p->pos.z + z};
}

/* Put the box of the first place of a list in two fields of the team. Return 0 when the map has no such place. */
static int find_box(const char *mod, const char *list, vec3 *min, vec3 *max, float *heading)
{
    MapPlaceList found = {0};
    int i;

    map_places_find(&found, mod, list);
    for (i = 0; i < found.count && found.items[i].kind == MAP_PLACE_PROP; i++)
        ;
    if (i < found.count) {
        box_of(&found.items[i], min, max);
        if (heading != NULL)
            *heading = found.items[i].heading;
    }
    i = i < found.count;
    map_places_free(&found);
    return i;
}

static void find_spawns(MapPlaceList *list, const TeamRecord *r, const char *mod, const char *names, const char *key, const char *result)
{
    if (names[0] != 0 && map_places_find(list, mod, names) == 0 && map_places_ready() && sr_server)
        map_places_warn(mod, r->name, key, names, result);
}

static void find_places(int team, const TeamRecord *r, const char *mod)
{
    TeamPlaces *t = &places[team];
    vec3 *base_min = TEAM_FIELD(team0_base_min, team), *base_max = TEAM_FIELD(team0_base_max, team);
    vec3 *safe_min = TEAM_FIELD(team0_safe_min, team), *safe_max = TEAM_FIELD(team0_safe_max, team);
    const int tells = map_places_ready() && sr_server;

    if (!t->has_base)
        t->has_base = t->is_area = find_box(mod, r->base, base_min, base_max, TEAM_FIELD(team0_angle, team));
    else if (!is_base_of_game(team) && !team_has_doors(team))
        /* The places of the cars are the ones next to the garage of a base of the game. */
        *(int *)TEAM_FIELD(team0_num_car_spots, team) = 0;
    if (!t->has_base) {
        if (tells && !is_base_of_game(team))
            map_places_warn(mod, r->name, "base", r->base, "nobody can join the team");
        return;
    }
    if (r->join_location[0] != 0 && !find_box(mod, r->join_location, safe_min, safe_max, NULL) && tells)
        map_places_warn(mod, r->name, "join_location", r->join_location, "the players join in the base");
    if (safe_min->x >= safe_max->x) {
        *safe_min = *base_min;
        *safe_max = *base_max;
    }
    find_spawns(&t->vehicles, r, mod, r->vehicle_spawn, "vehicle_spawn", "the vehicles appear at the base");
    find_spawns(&t->players, r, mod, r->player_spawn, "player_spawn", "the players start in the base");
}

void teams_level_changed(void)
{
    int team;

    for (team = 0; team < TEAM_NUMBERS; team++) {
        const char *mod;
        const TeamRecord *r = record_of(team, &mod);

        map_places_free(&places[team].vehicles);
        map_places_free(&places[team].players);
        if (r != NULL && team_in_play(team))
            find_places(team, r, mod);
    }
}

int team_has_doors(int team)
{
    return ((const DoorBlock *)TEAM_FIELD(team0_doors, team))->y > 0;
}

/* ---- the things of a team ---- */

int team_new_vehicle(int team, int type, int color)
{
    const vec3 up = {0.0f, 1.0f, 0.0f};
    vec3 pos, rot[3];
    float heading;

    if (places[team].vehicles.count == 0)
        return TEAM_NO_PLACES;
    if (!spawn_place(&places[team].vehicles, type, &pos, &heading))
        return -1;
    resetorientation(rot);
    rotateorientation(rot, &up, heading);
    return createobject(type, &pos, NULL, rot, color);
}

int team_player_place(int team, vec3 *pos, float *heading)
{
    if (places[team].players.count == 0 || !spawn_place(&places[team].players, SPAWN_HUMAN, pos, heading))
        return 0;
    pos->y += SPAWN_HIP;
    return 1;
}

#else

typedef int teams_unused; /* the verification builds have no teams of a mod */

#endif
