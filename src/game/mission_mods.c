/* The missions of the mods in the game. See mission_mods.h. */
#include "mission_mods.h"

#ifdef SR_OVERROSA_TABLES

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "economy.h"
#include "effect_mods.h"
#include "events.h"
#include "humans.h"
#include "item_mods.h"
#include "items.h"
#include "logic.h"
#include "map_places.h"
#include "player.h"
#include "prop_mods.h"
#include "record_table.h"
#include "scenario.h"
#include "spawn_points.h"
#include "sr_os.h"
#include "sr_server.h"
#include "vectors.h"

#define PLAYERS 256
#define OWNERS 256 /* teams or players */
#define RUNS MISSION_RUN_SLOTS
#define GAME_SLOTS 16 /* the slots after RUNS: the missions of the game of a new team */
#define PARTS 64
#define LOOK_STEP 6   /* ticks between two looks at the objectives */
#define TELL_STEP 15  /* ticks between two looks at what a client knows */
#define NESTING 8     /* an action of a mission can start a mission, and its action another one */
#define EFFECTS_MAX 16
#define NOT_SET (-1)

#define GAMETYPE_ROUNDS 3
#define GAMETYPE_WORLD 4
#define CLOCK_OF_TICK 10
#define CLOCK_MINUTE 3600
#define CLOCK_LAST 0x3b0d30 /* no mission of the game lasts longer */
#define TICKS_OF_SECOND 60
#define AFTER_MISSION 36000 /* the guards stay for one hour of the clock */
#define BOTS_NEEDED 24      /* free places for players before a mission makes guards */
#define REWARD_STEP 50

#define ALL_ITEMS (-1)
#define NO_ITEM (-2)

typedef struct Entry {
    char mod[MOD_NAME_SIZE];
    MissionRecord record;
} Entry;

typedef struct Events {
    int action, effect;
} Events;

typedef enum EventKind { ON_START, ON_COMPLETE, ON_FAIL, ON_CANCEL, EVENT_KINDS } EventKind;

/* What a team or a player did in this round. */
typedef struct History {
    unsigned short starts, completes;
    unsigned free_at; /* the tick when the mission can come again */
} History;

/* A record with its names as numbers. */
typedef struct Kind {
    int goal_count;
    MissionGoal goals[MISSION_GOALS_MAX];
    Condition conditions[MISSION_GOALS_MAX];
    Condition condition, fail_condition;
    Events events[EVENT_KINDS];
    int item_count, item_types[MISSION_LIST_NAMES];
    int vehicle;
    int has_teams;
    unsigned char teams[TEAM_NUMBERS];
    MapPlaceList locations, destinations;
    History history[OWNERS];
} Kind;

typedef struct Part {
    int team;   /* or -1 */
    int player; /* or -1 */
    int role;   /* or -1 */
    int wants;  /* the item, ALL_ITEMS or NO_ITEM */
    int partner; /* a team, or -1 */
    int reward, money;
    int over;
    int progress[MISSION_GOALS_MAX];
    unsigned complete; /* bits */
    unsigned shown;    /* bits: an action showed these hidden objectives */
} Part;

typedef struct RunItem {
    int item;
    unsigned life;
} RunItem;

typedef struct Run {
    int used, number;
    int drawn;     /* 1: it came from the draw of the game */
    int in_building;
    unsigned ends_at; /* a tick, or 0 */
    int end;       /* what the clock of the screen shows then */
    int item_type; /* the first one, or -1 */
    int item_count, part_count;
    int place;     /* the place of the location, or -1 */
    char location[WIRE_MISSION_PLACE_SIZE];
    RunItem items[MISSION_ITEMS_MAX];
    int guard_count, guards[MISSION_GUARDS_MAX]; /* players */
    Part parts[PARTS];
} Run;

static ModTable table = {&mod_type_mission};
static MissionRecord *of_game; /* with no patch */
static unsigned char is_changed[MISSIONS_OF_GAME];
static Kind *kinds;
static int kind_count;
static int is_resolved;
static int changes_draw;
static Run runs[RUNS];
static unsigned known[PLAYERS][WIRE_MISSION_SLOTS]; /* what each client knows. 0: nothing */
static int known_account[PLAYERS];
static int last_round = -1;
static unsigned now = 1;
static int nesting;

static WireMission told[WIRE_MISSION_SLOTS];

/* ---- the records ---- */

const MissionRecord *mission_mods_record(int number, const char **mod)
{
    return (const MissionRecord *)(const void *)record_table_at(&table, number, mod);
}

void mission_mods_reload(void)
{
    int i;

    free(of_game);
    of_game = (MissionRecord *)(void *)record_table_read(&table, sizeof(Entry), is_changed);
    for (i = 0; i < kind_count; i++) {
        map_places_free(&kinds[i].locations);
        map_places_free(&kinds[i].destinations);
    }
    free(kinds);
    kind_count = MISSIONS_OF_GAME + table.count;
    kinds = calloc((size_t)kind_count, sizeof kinds[0]);
    if (kinds == NULL)
        kind_count = 0;
    memset(runs, 0, sizeof runs);
    memset(known, 0, sizeof known);
    missions_told_clear();
    is_resolved = changes_draw = 0;
}

int mission_mods_count(void)
{
    int i, count = 0;

    for (i = MISSIONS_OF_GAME; i < kind_count; i++)
        count += mission_mods_record(i, NULL) != NULL;
    return count;
}

int mission_mods_find(const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (table.entries == NULL || ref[0] == 0 || !mod_ref_split(ref, mod, other, name, sizeof other))
        return NOT_SET;
    return mod_table_number(&table, other, name);
}

/* Say if a mission of the game runs from its record: a patch changed more than the weight. */
static int runs_here(int number)
{
    MissionRecord same;

    if (number >= MISSIONS_OF_GAME)
        return 1;
    if (!is_changed[number] || of_game == NULL)
        return 0;
    same = of_game[number];
    same.weight = mission_mods_record(number, NULL)->weight;
    return memcmp(&same, mission_mods_record(number, NULL), sizeof same) != 0;
}

static void find_places(MapPlaceList *list, const char *mod, const MissionRecord *r, const char *names, const char *key, const char *result)
{
    map_places_free(list);
    if (names[0] != 0 && map_places_find(list, mod, names) == 0 && map_places_ready() && sr_server && strcmp(mod, MOD_GAME) != 0)
        map_places_warn(mod, r->name, key, names, result);
}

static void read_kind(Kind *k, const MissionRecord *r, const char *mod)
{
    const char *const actions[EVENT_KINDS] = {r->start_action, r->complete_action, r->fail_action, r->cancel_action};
    const char *const effects[EVENT_KINDS] = {r->start_effect, r->complete_effect, r->fail_effect, r->cancel_effect};
    const char *at = r->items;
    char one[MOD_REF_SIZE];
    int i;

    k->goal_count = mission_goals(r, k->goals);
    for (i = 0; i < k->goal_count; i++) {
        condition_read(k->goals[i].condition, &k->conditions[i], NULL, 0);
        condition_find_names(&k->conditions[i], mod, actions_condition_name);
    }
    condition_read(r->condition, &k->condition, NULL, 0);
    condition_read(r->fail_condition, &k->fail_condition, NULL, 0);
    condition_find_names(&k->condition, mod, actions_condition_name);
    condition_find_names(&k->fail_condition, mod, actions_condition_name);
    for (i = 0; i < EVENT_KINDS; i++) {
        k->events[i].action = actions_find(mod, actions[i]);
        k->events[i].effect = effect_mods_find(mod, effects[i]);
    }
    k->item_count = 0;
    while (k->item_count < MISSION_LIST_NAMES && mod_list_next(&at, one, sizeof one)) {
        const int type = item_catalog_resolve(item_mods_catalog(), mod, one);

        if (type >= 0)
            k->item_types[k->item_count++] = type;
    }
    k->vehicle = r->vehicle[0] != 0 ? object_mods_resolve(mod, r->vehicle) : NOT_SET;
    k->has_teams = r->teams[0] != 0;
    memset(k->teams, 0, sizeof k->teams);
    for (at = r->teams; mod_list_next(&at, one, sizeof one);) {
        const int team = team_find(mod, one);

        if (team >= 0)
            k->teams[team] = 1;
    }
    find_places(&k->locations, mod, r, r->location, "location", "the mission does not start");
    find_places(&k->destinations, mod, r, r->destination, "destination", "the mission does not start");
}

/* The names lead to records that load after the missions, so the first use finds them. */
static void resolve(void)
{
    int i;

    if (is_resolved)
        return;
    is_resolved = 1;
    changes_draw = 0;
    for (i = 0; i < kind_count; i++) {
        const char *mod;
        const MissionRecord *r = mission_mods_record(i, &mod);

        if (r == NULL)
            continue;
        read_kind(&kinds[i], r, mod);
        changes_draw |= i < MISSIONS_OF_GAME ? is_changed[i] : r->scope == MISSION_OF_TEAM && r->weight > 0;
    }
}

void mission_mods_level_changed(void)
{
    is_resolved = 0;
}

/* ---- the players of a mission ---- */

static int is_player(int player)
{
    return (unsigned)player < PLAYERS && sr_players[player].active != 0 && sr_players[player].is_bot == 0;
}

static int has_part(const Part *part, int player)
{
    if (!is_player(player))
        return 0;
    if (part->player != -1)
        return part->player == player;
    return part->team == -1 || sr_players[player].team == part->team;
}

static int body_of(int player)
{
    const int human = is_player(player) ? sr_players[player].human_id : -1;

    return (unsigned)human < SR_HUMAN_CAPACITY && sr_humans[human].active != 0 && sr_humans[human].health > 0 ? human : -1;
}

static int first_player(const Part *part)
{
    int i, found = -1;

    for (i = 0; i < PLAYERS; i++)
        if (has_part(part, i)) {
            if (body_of(i) != -1)
                return i;
            if (found == -1)
                found = i;
        }
    return found;
}

/* The player that makes the condition true, or -1. A condition with no term is never true here. */
static int player_with(const Part *part, const Condition *condition)
{
    int i;

    for (i = 0; condition->count > 0 && i < PLAYERS; i++)
        if (has_part(part, i) && actions_player_condition(condition, i))
            return i;
    return -1;
}

static Part *part_of(Run *run, int player)
{
    int i;

    for (i = 0; i < run->part_count; i++)
        if (!run->parts[i].over && (player == -1 || has_part(&run->parts[i], player)))
            return &run->parts[i];
    return NULL;
}

static History *history_of(int number, const Part *part)
{
    return &kinds[number].history[part->player != -1 ? part->player : part->team != -1 ? part->team : 0];
}

static void tell_part(const Part *part, const char *message)
{
    int i;

    for (i = 0; message[0] != 0 && i < PLAYERS; i++)
        if (has_part(part, i))
            actions_show_message(i, message);
}

static void show_part(const Part *part, int effect)
{
    int i, shown = 0;

    for (i = 0; effect >= 0 && i < PLAYERS && shown < EFFECTS_MAX; i++)
        if (has_part(part, i) && body_of(i) != -1) {
            actions_human_effect(body_of(i), effect);
            shown++;
        }
}

/* Run the action of an event. The table of the missions can change in it, so the caller uses no mission after it. */
static void run_event(int number, EventKind event, int player)
{
    if (nesting == NESTING)
        return;
    nesting++;
    actions_player_event(player, kinds[number].events[event].action);
    nesting--;
}

/* ---- the end ---- */

static int item_lives(const RunItem *it)
{
    return it->item >= 0 && sr_items[it->item].active != 0 && actions_item_life(it->item) == it->life;
}

static void take_item(RunItem *it)
{
    if (item_lives(it))
        actions_delete_item(it->item);
    it->item = -1;
}

/* The account of the team gives back what it did not spend, and the price of its shares pays the rest, as in the game. */
static void take_money(Part *part)
{
    if (part->money > 0)
        economy_mission_money(part->team, -part->money);
    part->money = 0;
}

static void end_part(int number, Part *part)
{
    const MissionRecord *r = mission_mods_record(number, NULL);

    part->over = 1;
    history_of(number, part)->free_at = now + (unsigned)r->cooldown;
    take_money(part);
}

/* Take the mission out of the table. */
static void clear_run(Run *run)
{
    int i;

    for (i = 0; i < run->item_count; i++)
        take_item(&run->items[i]);
    for (i = 0; i < run->guard_count; i++) {
        Player *p = &sr_players[run->guards[i]];

        if (p->active != 0 && p->is_bot && p->team == TEAM_BOTS && p->despawn_time == 0)
            p->despawn_time = g_game_world.clock + AFTER_MISSION;
    }
    memset(run, 0, sizeof *run);
}

static void fail_part(int number, Part *part)
{
    const MissionRecord *r = mission_mods_record(number, NULL);

    end_part(number, part);
    tell_part(part, r->fail_message);
    show_part(part, kinds[number].events[ON_FAIL].effect);
}

static void end_run(Run *run, EventKind event)
{
    const int number = run->number;
    int i, player = -1;

    for (i = 0; i < run->part_count; i++) {
        Part *part = &run->parts[i];

        if (part->over)
            continue;
        if (player == -1)
            player = first_player(part);
        if (event == ON_FAIL) {
            fail_part(number, part);
        } else {
            end_part(number, part);
            show_part(part, kinds[number].events[ON_CANCEL].effect);
        }
    }
    clear_run(run);
    run_event(number, event, player);
}

static void pay_part(const MissionRecord *r, const Part *part, int player)
{
    int i, count = 0;

    if (part->reward == 0)
        return;
    if (r->reward_split == MISSION_PAYS_CARRIER && player != -1) {
        actions_pay(player, part->reward);
        return;
    }
    for (i = 0; i < PLAYERS; i++)
        count += has_part(part, i);
    for (i = 0; i < PLAYERS; i++)
        if (has_part(part, i))
            actions_pay(i, r->reward_split == MISSION_PAYS_EACH ? part->reward : part->reward / count);
}

/* The part completed the mission. "player" did the last thing, or it is -1. */
static void complete_part(Run *run, Part *part, int player)
{
    const int number = run->number;
    const MissionRecord *r = mission_mods_record(number, NULL);
    int i, waits = 0;

    if (player == -1 || !has_part(part, player))
        player = first_player(part);
    history_of(number, part)->completes++;
    end_part(number, part);
    pay_part(r, part, player);
    if (part->team != -1)
        economy_change_price(part->team, mission_price_change(r, part->reward, 0));
    tell_part(part, r->complete_message);
    show_part(part, kinds[number].events[ON_COMPLETE].effect);
    for (i = 0; i < run->part_count; i++) {
        Part *other = &run->parts[i];

        if (other->over || (r->objective == MISSION_TRADE && other->wants != part->wants))
            continue;
        if (other->team != -1)
            economy_change_price(other->team, mission_price_change(r, part->reward, 1));
        fail_part(number, other);
    }
    createevent_updatestocks();
    /* A team that wants no item has nothing more to do when the item is gone. */
    for (i = 0; i < run->part_count; i++)
        waits |= !run->parts[i].over && run->parts[i].wants != NO_ITEM;
    if (!waits) {
        for (i = 0; i < run->part_count; i++)
            if (!run->parts[i].over)
                end_part(number, &run->parts[i]);
        clear_run(run);
    }
    run_event(number, ON_COMPLETE, player);
}

/* ---- the objectives ---- */

/* Say if the objectives that come first are complete. */
static int is_goal_open(const Kind *k, const Part *part, int goal)
{
    return (k->goals[goal].needs & ~part->complete) == 0;
}

static int is_goal_hidden(const Kind *k, const Part *part, int goal)
{
    return ((part->complete | part->shown) & 1u << goal) == 0 && (k->goals[goal].hidden || !is_goal_open(k, part, goal));
}

/* Return 1 when the part completed the mission with it. Then the mission can be gone. */
static int set_progress(Run *run, Part *part, int goal, int progress, int player)
{
    const Kind *k = &kinds[run->number];
    const int most = k->goals[goal].goal;
    int i;

    if ((part->complete & 1u << goal) != 0 || !is_goal_open(k, part, goal))
        return 0;
    part->progress[goal] = progress < 0 ? 0 : progress > most ? most : progress;
    if (progress < most)
        return 0;
    part->complete |= 1u << goal;
    for (i = 0; i < k->goal_count; i++)
        if (!k->goals[i].optional && (part->complete & 1u << i) == 0)
            return 0;
    /* A mission with only optional objectives waits for all of them. */
    for (i = 0; i < k->goal_count && k->goals[i].optional; i++)
        ;
    if (i == k->goal_count && part->complete != (1u << k->goal_count) - 1u)
        return 0;
    complete_part(run, part, player);
    return 1;
}

static int wants_item(const Part *part, int place)
{
    return !part->over && (part->wants == ALL_ITEMS || part->wants == place);
}

static int deliver(Run *run, int place, int player)
{
    int i;

    for (i = 0; i < run->part_count; i++) {
        Part *part = &run->parts[i];

        if (!wants_item(part, place) || !has_part(part, player) || (part->complete & 1u) != 0)
            continue;
        take_item(&run->items[place]);
        set_progress(run, part, 0, part->progress[0] + 1, player);
        return 1;
    }
    return 0;
}

int mission_mods_bank(int player, int item)
{
    int i, k;

    for (i = 0; i < RUNS; i++)
        for (k = 0; runs[i].used && k < runs[i].item_count; k++)
            if (runs[i].items[k].item == item && item_lives(&runs[i].items[k]) && mission_mods_record(runs[i].number, NULL)->destination[0] == 0)
                return deliver(&runs[i], k, player);
    return 0;
}

/* The human that carries an item, also inside another item, or -1. */
static int carrier_of(int item)
{
    int i;

    for (i = 0; i < SR_ITEM_CAPACITY && sr_items[item].parent_item != -1; i++)
        item = sr_items[item].parent_item;
    return sr_items[item].parent_human;
}

static int is_at(const MapPlaceList *list, int only, const vec3 *pos)
{
    int i;

    for (i = 0; i < list->count; i++)
        if ((only == -1 || only == i) && map_place_has(&list->items[i], pos))
            return 1;
    return 0;
}

/* Look at the items. Return 1 when the mission can be gone. */
static int look_at_items(Run *run)
{
    const Kind *k = &kinds[run->number];
    int i, left = 0;

    for (i = 0; i < run->item_count; i++) {
        RunItem *it = &run->items[i];
        int human;

        if (it->item == -1 || !item_lives(it)) {
            it->item = -1;
            continue;
        }
        left++;
        sr_items[it->item].time_to_live = 0xffff;
        human = carrier_of(it->item);
        if (k->destinations.count > 0 && human != -1 && is_at(&k->destinations, -1, &sr_humans[human].pos) && deliver(run, i, sr_humans[human].player_id))
            return 1;
    }
    for (i = 0; i < run->part_count; i++) {
        const Part *part = &run->parts[i];
        const int place = part->wants;

        if (part->over || place == NO_ITEM)
            continue;
        if ((part->complete & 1u) != 0 || (place == ALL_ITEMS ? left + part->progress[0] >= k->goals[0].goal : run->items[place].item != -1))
            return 0;
    }
    /* No team can get its items any more. */
    end_run(run, ON_FAIL);
    return 1;
}

static int look_at_place(Run *run)
{
    const Kind *k = &kinds[run->number];
    int i, p;

    for (i = 0; i < run->part_count; i++) {
        Part *part = &run->parts[i];
        int inside = 0, last = -1;

        for (p = 0; !part->over && p < PLAYERS; p++)
            if (has_part(part, p) && body_of(p) != -1 && is_at(&k->locations, run->place, &sr_humans[body_of(p)].pos)) {
                inside++;
                last = p;
            }
        if (!part->over && set_progress(run, part, 0, inside, last))
            return 1;
    }
    return 0;
}

static void look_at(Run *run)
{
    const Kind *k = &kinds[run->number];
    const MissionRecord *r = mission_mods_record(run->number, NULL);
    int i, g;

    if (run->ends_at != 0 && now >= run->ends_at) {
        end_run(run, ON_FAIL);
        return;
    }
    if (r->scope == MISSION_OF_PLAYER && !is_player(run->parts[0].player)) {
        clear_run(run);
        return;
    }
    if (run->item_count > 0 && look_at_items(run))
        return;
    if (r->objective == MISSION_ENTER && look_at_place(run))
        return;
    for (i = 0; i < run->part_count; i++)
        for (g = 0; !run->parts[i].over && g < k->goal_count; g++) {
            const int player = (run->parts[i].complete & 1u << g) == 0 && is_goal_open(k, &run->parts[i], g) ? player_with(&run->parts[i], &k->conditions[g]) : -1;

            if (player != -1 && set_progress(run, &run->parts[i], g, k->goals[g].goal, player))
                return;
        }
    for (i = 0; i < run->part_count; i++)
        if (!run->parts[i].over && player_with(&run->parts[i], &k->fail_condition) != -1) {
            end_run(run, ON_FAIL);
            return;
        }
}

/* ---- the start ---- */

static int random_between(int from, int to)
{
    const int step = from % REWARD_STEP == 0 && to % REWARD_STEP == 0 ? REWARD_STEP : 1;
    const unsigned value = (unsigned)os_rand() << 15 ^ (unsigned)os_rand();

    return to > from ? from + (int)(value % (unsigned)((to - from) / step + 1)) * step : from;
}

/* The names of the two streets of a corner. Return how many it has. */
static int corner_names(int corner, const char *names[2])
{
    int k;

    names[0] = names[1] = NULL;
    for (k = 0; k < 4; k++) {
        const int road = g_city.intersections[corner].roads[k];

        if (road >= 0 && road < g_city.num_roads && names[g_city.roads[road].kind != 0] == NULL)
            names[g_city.roads[road].kind != 0] = g_city.roads[road].name;
    }
    return (names[0] != NULL) + (names[1] != NULL);
}

/* The streets of the nearest corner, as the game says where a building is. A corner with two streets wins over the end of a street. */
static void write_corner(const vec3 *pos, char *out, size_t size)
{
    const char *names[2] = {NULL, NULL};
    float nearest = 0.0f;
    int i, streets, best = -1, most = 0;

    for (i = 0; i < g_city.num_intersections && i < 1024; i++) {
        const float distance = vectordistance(pos, &g_city.intersections[i].pos);

        streets = corner_names(i, names);
        if (best == -1 || streets > most || (streets == most && distance < nearest)) {
            best = i;
            most = streets;
            nearest = distance;
        }
    }
    if (best != -1)
        corner_names(best, names);
    if (names[0] != NULL && names[1] != NULL)
        snprintf(out, size, "%.24s and %.24s intersection", names[0], names[1]);
    else
        snprintf(out, size, "%.48s", names[0] != NULL ? names[0] : names[1] != NULL ? names[1] : "city");
}

static uint8_t *building_at(const MapPlace *place)
{
    int i;

    for (i = 0; place->kind == MAP_PLACE_BOX && i < g_city.num_buildings; i++) {
        uint8_t *record = (uint8_t *)&g_city + (size_t)i * 0x9dc;
        const City *b = (const City *)(const void *)record;

        if (b->num_guard_spots > 0 && map_place_has(place, &b->prize_pos))
            return record;
    }
    return NULL;
}

/* A guard that stands, as scenario_createguards makes it. */
static void make_guard(Run *run, const vec3 *pos, float angle)
{
    const vec3 up = {0.0f, 1.0f, 0.0f};
    vec3 at = *pos, rot[3];
    const int player = run->guard_count < MISSION_GUARDS_MAX ? createplayer() : -1;
    Player *p;

    if (player == -1)
        return;
    p = &sr_players[player];
    p->team = TEAM_BOTS;
    p->name[0] = 0;
    p->is_bot = 1;
    createevent_updateplayer(player);
    resetorientation(rot);
    rotateorientation(rot, &up, angle);
    p->yaw = angle;
    p->human_id = createhuman(&at.x, &rot[0].x, player);
    if (p->human_id == -1)
        return;
    scenario_armhuman(p->human_id, (os_rand() & 1) == 0 ? 6 : 10, 3);
    run->guards[run->guard_count++] = player;
}

static int has_room_for_bots(void)
{
    int i, count = 0;

    for (i = 0; i < PLAYERS; i++)
        count += sr_players[i].active == 0;
    return count >= BOTS_NEEDED;
}

static void make_guards(Run *run, const MissionRecord *r, const MapPlaceList *place)
{
    static const float angles[4] = {0.0f, 1.5707963f, 3.1415927f, -1.5707963f};
    const uint8_t *record = building_at(&place->items[0]);
    const City *b = (const City *)(const void *)record;
    int count = random_between(r->guard_count[0], r->guard_count[1]), i, spot = 0;
    unsigned char used[64] = {0};

    if (count == 0 || !has_room_for_bots())
        return;
    if (b != NULL && count > b->num_guard_spots)
        count = b->num_guard_spots;
    for (i = 0; i < count; i++) {
        vec3 pos;
        float heading;

        if (b != NULL) {
            for (spot = os_rand() % b->num_guard_spots; used[spot]; spot = (spot + 1) % b->num_guard_spots)
                ;
            used[spot] = 1;
            make_guard(run, &b->guard_spots[spot].pos, angles[b->guard_spots[spot].dir & 3]);
        } else if (spawn_place(place, SPAWN_HUMAN, &pos, &heading)) {
            pos.y += SPAWN_HIP;
            make_guard(run, &pos, heading);
        }
    }
}

static int add_item(Run *run, int item)
{
    RunItem *it = &run->items[run->item_count];

    if (item == -1)
        return 0;
    sr_items[item].time_to_live = 0xffff;
    it->item = item;
    it->life = actions_item_life(item);
    run->item_count++;
    return 1;
}

static int any_item(const Kind *k)
{
    return k->item_types[os_rand() % k->item_count];
}

static int make_item(Run *run, int type, const vec3 *pos)
{
    vec3 rot[3];

    resetorientation(rot);
    return add_item(run, createitem(type, (vec3 *)pos, NULL, rot));
}

/* Put the items of a delivery in the world. */
static int place_items(Run *run, const Kind *k, const MissionRecord *r)
{
    char text[192];
    const char *mod;
    int i;

    if (k->vehicle >= 0 || r->vehicle[0] != 0) {
        const int crew = random_between(r->guard_count[0], r->guard_count[1]);

        if (k->vehicle < 0 || g_city.num_roads == 0 || !has_room_for_bots())
            return 0;
        for (i = 0; i < k->goals[0].goal; i++) {
            int car = -1, p;

            scenario_createchase_in(k->vehicle, any_item(k), 0, crew, &car);
            for (p = 0; p < PLAYERS && run->guard_count < MISSION_GUARDS_MAX; p++) {
                const int human = sr_players[p].active != 0 && sr_players[p].is_bot ? sr_players[p].human_id : -1;

                if (human != -1 && car != -1 && sr_humans[human].vehicle_id == car)
                    run->guards[run->guard_count++] = p;
            }
            if (!add_item(run, g_scenario.items[0]))
                return 0;
            /* The driver has a briefcase for the item. An item that does not go in it stays at the edge of the map, where it is lost. */
            if (sr_items[g_scenario.items[0]].parent_item == -1) {
                mission_mods_record(run->number, &mod);
                snprintf(text, sizeof text, "%s: [%s] items: %s does not fit in the briefcase of the driver, the mission does not start", mod, r->name,
                         sr_itemtypes[sr_items[g_scenario.items[0]].type].name);
                actions_warn(text);
                return 0;
            }
        }
        return 1;
    }
    if (k->locations.count == 0)
        return 0;
    run->place = os_rand() % k->locations.count;
    for (i = 0; i < k->goals[0].goal; i++) {
        const MapPlaceList one = {1, 1, &k->locations.items[run->place]};
        const City *b = (const City *)(const void *)building_at(one.items);
        vec3 pos;
        float heading;

        if (b != NULL)
            pos = b->prize_pos;
        else if (!spawn_place(&one, SPAWN_ITEM, &pos, &heading))
            return 0;
        pos.x += (float)(i & 3) * 0.5f;
        pos.y += b != NULL ? 0.0f : 0.25f;
        if (!make_item(run, any_item(k), &pos))
            return 0;
        run->in_building = b != NULL;
    }
    return 1;
}

/* The teams with an item make a row, and each of them wants the item of the next one. A team with no item wants one of them. */
static int place_trade(Run *run, const Kind *k, const MissionRecord *r)
{
    int holders[PARTS], count = 0, i;

    for (i = 0; i < run->part_count; i++)
        if (run->parts[i].role != -1 && r->roles[run->parts[i].role].has_item && count < MISSION_ITEMS_MAX) {
            vec3 pos;

            safe_center(run->parts[i].team, &pos);
            pos.x += (float)(os_rand() & 7) * 0.25f - 1.0f;
            if (!make_item(run, any_item(k), &pos))
                return 0;
            holders[count++] = i;
        }
    if (count == 0 || run->part_count < 2)
        return 0;
    for (i = 0; i < run->part_count; i++) {
        int own;

        for (own = 0; own < count && holders[own] != i; own++)
            ;
        run->parts[i].wants = own == count ? i % count : count == 1 ? NO_ITEM : (own + 1) % count;
        if (run->parts[i].wants != NO_ITEM)
            run->parts[i].partner = run->parts[holders[run->parts[i].wants]].team;
    }
    return 1;
}

static void give_roles(Run *run, const MissionRecord *r)
{
    int i, role = 0, taken = 0;

    for (i = 0; i < run->part_count; i++) {
        Part *part = &run->parts[i];
        const int *reward = r->reward;

        part->role = -1;
        if (role < r->role_count) {
            const MissionRole *mine = &r->roles[role];

            part->role = role;
            part->money = mine->money;
            if (mine->reward[1] > 0)
                reward = mine->reward;
            /* The last role takes the teams that are left. */
            if (++taken >= (mine->team_count > 0 ? mine->team_count : role == r->role_count - 1 ? PARTS : 1)) {
                role++;
                taken = 0;
            }
        }
        part->reward = random_between(reward[0], reward[1]);
    }
}

static void set_end(Run *run, const MissionRecord *r)
{
    int left = r->time_limit;

    if (left == 0)
        return;
    if (sr_game.gametype == GAMETYPE_WORLD) {
        if (g_game_world.clock + left * CLOCK_OF_TICK > CLOCK_LAST)
            left = (CLOCK_LAST - g_game_world.clock) / CLOCK_OF_TICK;
        if (left < 1)
            left = 1;
        run->end = (g_game_world.clock + left * CLOCK_OF_TICK) / CLOCK_MINUTE;
    } else {
        /* The draw comes in the last seconds before the round. */
        const int rest = sr_game.timer + (sr_game.state == 1 ? sr_game.round_time : 0);

        run->end = rest > left ? (rest - left) / TICKS_OF_SECOND : 0;
    }
    run->ends_at = now + (unsigned)left;
}

/* Start a mission for teams, for a player (count 0), or for the server (count 0 and no player). */
static int start(int number, const int *teams, int count, int player, int drawn, int user)
{
    const Kind *k = &kinds[number];
    const MissionRecord *r = mission_mods_record(number, NULL);
    const int moves = r->objective == MISSION_DELIVER || r->objective == MISSION_TRADE;
    Run *run = NULL;
    int i;

    for (i = 0; i < RUNS && run == NULL; i++)
        if (!runs[i].used)
            run = &runs[i];
    if (run == NULL || (moves && k->item_count == 0) || (r->objective == MISSION_ENTER && k->locations.count == 0) ||
        (r->destination[0] != 0 && k->destinations.count == 0))
        return 0;
    memset(run, 0, sizeof *run);
    run->number = number;
    run->drawn = drawn;
    run->place = run->item_type = -1;
    run->part_count = count > 0 ? count : 1;
    for (i = 0; i < run->part_count; i++) {
        run->parts[i].team = count > 0 ? teams[i] : -1;
        run->parts[i].player = count > 0 ? -1 : player;
        run->parts[i].wants = ALL_ITEMS;
        run->parts[i].partner = -1;
    }
    give_roles(run, r);
    set_end(run, r);
    if (r->objective == MISSION_ENTER)
        run->place = os_rand() % k->locations.count;
    if (moves && !(r->objective == MISSION_TRADE ? place_trade(run, k, r) : place_items(run, k, r))) {
        clear_run(run);
        return 0;
    }
    if (run->item_count > 0)
        run->item_type = sr_items[run->items[0].item].type;
    if (run->place != -1) {
        const MapPlaceList one = {1, 1, &k->locations.items[run->place]};

        run->in_building = building_at(one.items) != NULL;
        write_corner(&one.items[0].pos, run->location, sizeof run->location);
        make_guards(run, r, &one);
    }
    run->used = 1;
    for (i = 0; i < run->part_count; i++) {
        const Part *part = &run->parts[i];

        history_of(number, part)->starts++;
        if (part->money > 0)
            economy_mission_money(part->team, part->money);
        tell_part(part, r->start_message);
        show_part(part, k->events[ON_START].effect);
    }
    run_event(number, ON_START, user != -1 ? user : first_player(&run->parts[0]));
    return 1;
}

/* Say if the owner of a part can get the mission now. */
static int is_open(int number, const Part *part)
{
    const MissionRecord *r = mission_mods_record(number, NULL);
    const History *h = history_of(number, part);
    int i, k;

    if ((r->repeat > 0 && h->starts >= r->repeat) || (h->free_at > now && h->starts > 0))
        return 0;
    for (i = 0; i < RUNS; i++)
        for (k = 0; runs[i].used && runs[i].number == number && k < runs[i].part_count; k++)
            if (runs[i].parts[k].team == part->team && runs[i].parts[k].player == part->player && !runs[i].parts[k].over)
                return 0;
    return kinds[number].condition.count == 0 || player_with(part, &kinds[number].condition) != -1;
}

static int is_team_open(int number, int team)
{
    const Part part = {team, -1};

    return team_in_play(team) && *(const int *)TEAM_FIELD(team0_members, team) > 0 && (kinds[number].has_teams ? kinds[number].teams[team] : team_has_shares(team)) &&
           is_open(number, &part);
}

static int fewest_teams(const MissionRecord *r)
{
    if (r->min_teams > 0)
        return r->min_teams;
    return r->role_count > 1 ? r->role_count : 1;
}

static int most_teams(const MissionRecord *r, int count)
{
    const int most = r->max_teams > 0 && r->max_teams < PARTS ? r->max_teams : PARTS;

    return count < most ? count : most;
}

static void shuffle(int *list, int count)
{
    int i;

    for (i = count - 1; i > 0; i--) {
        const int other = os_rand() % (i + 1), value = list[i];

        list[i] = list[other];
        list[other] = value;
    }
}

/* Start a mission for a player or for an action with no user. */
static int start_for(int number, int player)
{
    const MissionRecord *r = mission_mods_record(number, NULL);
    int teams[TEAM_NUMBERS], count = 0, team, i;
    Part part = {-1, -1};

    if (r->scope != MISSION_OF_TEAM) {
        part.player = r->scope == MISSION_OF_PLAYER ? player : -1;
        return (r->scope == MISSION_OF_SERVER || is_player(player)) && is_open(number, &part) && start(number, NULL, 0, part.player, 0, player);
    }
    for (team = 0; team < team_end(); team++)
        if (is_team_open(number, team))
            teams[count++] = team;
    shuffle(teams, count);
    /* The team of the user comes first. With no key "teams" the mission needs it. */
    team = player != -1 ? sr_players[player].team : -1;
    for (i = 0; i < count && teams[i] != team; i++)
        ;
    if (i < count) {
        teams[i] = teams[0];
        teams[0] = team;
    } else if (player != -1 && !kinds[number].has_teams) {
        return 0;
    }
    if (count < fewest_teams(r))
        return 0;
    return start(number, teams, most_teams(r, count), -1, 0, player);
}

/* Take the next mission of a list of names. */
static int next_mission(const char *mod, const char **names, int *number)
{
    char one[MOD_REF_SIZE];

    while (mod_list_next(names, one, sizeof one)) {
        *number = mission_mods_find(mod, one);
        if (*number >= 0 && *number < kind_count && mission_mods_record(*number, NULL) != NULL)
            return 1;
    }
    return 0;
}

int mission_mods_start(const char *mod, const char *names, int player)
{
    int list[MISSION_LIST_NAMES], count = 0, total = 0, i, number;
    const char *at = names;

    if (!sr_server)
        return 0;
    resolve();
    while (count < MISSION_LIST_NAMES && next_mission(mod, &at, &number))
        list[count++] = number;
    /* One name starts with any weight. */
    if (count == 1)
        return start_for(list[0], player);
    for (i = 0; i < count; i++)
        total += mission_mods_record(list[i], NULL)->weight;
    /* A mission that cannot start leaves the pool, and the others get their chance. */
    while (total > 0) {
        int at_weight = os_rand() % total;

        for (i = 0; i < count - 1 && at_weight >= mission_mods_record(list[i], NULL)->weight; i++)
            at_weight -= mission_mods_record(list[i], NULL)->weight;
        if (start_for(list[i], player))
            return 1;
        total -= mission_mods_record(list[i], NULL)->weight;
        list[i] = list[--count];
    }
    return 0;
}

/* ---- the changes of an action ---- */

/* The run of a mission that the player has, or NULL. */
static Run *run_of(int number, int player, Part **part)
{
    int i;

    for (i = 0; i < RUNS; i++)
        if (runs[i].used && runs[i].number == number) {
            *part = part_of(&runs[i], player);
            if (*part != NULL)
                return &runs[i];
        }
    return NULL;
}

/* The mission of the game of each Mission.kind, and the place of its role in the record + 1. */
static const signed char numbers[7] = {MISSION_ACQUISITION, MISSION_LIMO_ACQUISITION, MISSION_TRANSACTION, MISSION_TRANSACTION, MISSION_TRANSACTION,
                                       MISSION_THREE_WAY_DEAL, MISSION_THREE_WAY_DEAL};
static const unsigned char roles_of_game[7] = {0, 0, 1, 2, 3, 0, 4};

/* The slot of a mission that the code of the game runs for the team of the player, or -1. */
static int slot_of_game(int number, int player)
{
    int slot;

    if (number >= MISSIONS_OF_GAME || !is_player(player) || !team_in_play(sr_players[player].team))
        return -1;
    for (slot = 0; slot < GAME_SLOTS; slot++) {
        const Mission *m = &team_missions(sr_players[player].team)[slot];

        if (m->active && (unsigned)m->kind < 7u && numbers[m->kind] == number)
            return slot;
    }
    return -1;
}

int mission_mods_end(const char *mod, const char *names, int player, MissionChange change)
{
    int number, changed = 0;

    resolve();
    while (next_mission(mod, &names, &number)) {
        Part *part;
        Run *run = run_of(number, player, &part);
        const int slot = run == NULL ? slot_of_game(number, player) : -1;

        if (slot != -1) {
            changed = 1;
            if (change == MISSION_COMPLETE)
                logic_teammissioncomplete(sr_players[player].team, slot);
            else
                scenario_setmissioninactive(team_missions(sr_players[player].team)[slot].scenario);
        }
        if (run == NULL)
            continue;
        changed = 1;
        if (change == MISSION_COMPLETE)
            complete_part(run, part, player);
        else
            end_run(run, change == MISSION_FAIL ? ON_FAIL : ON_CANCEL);
    }
    return changed;
}

static int find_goal(int number, const char *objective)
{
    int i;

    for (i = 0; i < kinds[number].goal_count; i++)
        if (objective[0] == 0 || mod_name_equal(kinds[number].goals[i].name, objective))
            return i;
    return -1;
}

/* "amount" 0 completes the objective. */
static int change_objective(const char *mod, const char *names, const char *objective, int player, int amount)
{
    int number, changed = 0;

    resolve();
    while (next_mission(mod, &names, &number)) {
        Part *part;
        Run *run = run_of(number, player, &part);
        const int goal = find_goal(number, objective);

        if (run == NULL || goal == -1 || (part->complete & 1u << goal) != 0 || !is_goal_open(&kinds[number], part, goal))
            continue;
        changed = 1;
        set_progress(run, part, goal, amount == 0 ? kinds[number].goals[goal].goal : part->progress[goal] + amount, player);
    }
    return changed;
}

int mission_mods_add(const char *mod, const char *names, const char *objective, int player, int amount)
{
    return amount != 0 && change_objective(mod, names, objective, player, amount);
}

int mission_mods_complete_objective(const char *mod, const char *names, const char *objective, int player)
{
    return change_objective(mod, names, objective, player, 0);
}

int mission_mods_show_objective(const char *mod, const char *names, const char *objective, int player)
{
    int number, changed = 0;

    resolve();
    while (next_mission(mod, &names, &number)) {
        Part *part;
        const Run *run = run_of(number, player, &part);
        const int goal = find_goal(number, objective);

        if (run == NULL || goal == -1 || !is_goal_hidden(&kinds[number], part, goal))
            continue;
        part->shown |= 1u << goal;
        changed = 1;
    }
    return changed;
}

void mission_mods_game_completed(int team, int kind)
{
    if ((unsigned)team < OWNERS && (unsigned)kind < 7u && numbers[kind] < kind_count)
        kinds[numbers[kind]].history[team].completes++;
}

int mission_mods_active(int number, int player)
{
    Part *part;

    return is_player(player) && (run_of(number, player, &part) != NULL || slot_of_game(number, player) != -1);
}

int mission_mods_completed(int number, int player)
{
    const MissionRecord *r = mission_mods_record(number, NULL);

    if (r == NULL || number >= kind_count || !is_player(player))
        return 0;
    return kinds[number].history[r->scope == MISSION_OF_PLAYER ? player : r->scope == MISSION_OF_TEAM ? sr_players[player].team & 0xff : 0].completes > 0;
}

/* ---- the draw of the game ---- */

int mission_mods_change_draw(void)
{
    resolve();
    return changes_draw;
}

/* The odds of a trade of the game: 100 is the one of the game. */
static int trade_comes(int number)
{
    const int weight = mission_mods_record(number, NULL)->weight;

    return weight >= 100 || (weight > 0 && os_rand() % 100 < weight);
}

/* Put the teams that can get a mission in the front of the list. Return their count. */
static int open_teams(int number, int *teams, int count)
{
    int i, open = 0;

    for (i = 0; i < count; i++)
        if (!runs_here(number) || is_team_open(number, teams[i])) {
            const int team = teams[i];

            teams[i] = teams[open];
            teams[open++] = team;
        }
    return open;
}

static int run_drawn(int number, int *teams, int count)
{
    if (runs_here(number))
        return start(number, teams, count, -1, 1, -1);
    if (number == MISSION_TRANSACTION)
        createmission_threeway(0, count, teams);
    else if (number == MISSION_THREE_WAY_DEAL)
        createmission_transaction(2, count, teams);
    else
        createmission_acquisition(number == MISSION_LIMO_ACQUISITION, count, teams);
    return 1;
}

/* The count of teams for a mission: a part of the ones that are open, with the odds of the game, inside the limits of the record. */
static int drawn_count(int number, int open)
{
    const MissionRecord *r = mission_mods_record(number, NULL);
    const int least = runs_here(number) ? fewest_teams(r) : 1;
    int count = open;

    if ((os_rand() & 3) < 2 && count > 3)
        count = 3;
    if ((os_rand() & 3) == 0 && count > 2)
        count = 2;
    if ((os_rand() & 3) == 0 && count > 1)
        count = 1;
    count = most_teams(r, count);
    return count < least ? least : count;
}

/* Try a trade as the game does. Return the count of teams that got it, or 0. */
static int draw_trade(int *teams, int count)
{
    int open;

    if (count > 1 && (os_rand() & 7) < 5 && trade_comes(MISSION_TRANSACTION)) {
        open = open_teams(MISSION_TRANSACTION, teams, count);
        if ((os_rand() & 1) == 0 && open > 3)
            open = 3;
        if ((os_rand() & 15) == 0 && open > 2)
            open = 2;
        open = most_teams(mission_mods_record(MISSION_TRANSACTION, NULL), open);
        return open >= 2 && run_drawn(MISSION_TRANSACTION, teams, open) ? open : 0;
    }
    if (count >= 3 && (os_rand() & 7) < (count == 3 ? 2 : 4) && trade_comes(MISSION_THREE_WAY_DEAL)) {
        open = open_teams(MISSION_THREE_WAY_DEAL, teams, count);
        if ((os_rand() & 3) == 0 && open > 4)
            open = 4;
        if ((os_rand() & 7) == 0 && open > 3)
            open = 3;
        open = most_teams(mission_mods_record(MISSION_THREE_WAY_DEAL, NULL), open);
        return open >= 3 && run_drawn(MISSION_THREE_WAY_DEAL, teams, open) ? open : 0;
    }
    return 0;
}

static int draw_weight(int number)
{
    const MissionRecord *r = mission_mods_record(number, NULL);

    return r == NULL || r->scope != MISSION_OF_TEAM || number == MISSION_TRANSACTION || number == MISSION_THREE_WAY_DEAL ? 0 : r->weight;
}

int mission_mods_draw(int *teams, int count, int with_trades)
{
    unsigned char *is_out;
    int taken;

    resolve();
    taken = with_trades ? draw_trade(teams, count) : 0;
    is_out = taken == 0 ? calloc((size_t)kind_count + 1, 1) : NULL;
    /* A mission that no team here can get goes out, and the others get their chance. */
    while (is_out != NULL && taken == 0) {
        int total = 0, number, at, open, wanted;

        for (number = 0; number < kind_count; number++)
            total += is_out[number] ? 0 : draw_weight(number);
        if (total == 0)
            break;
        at = (int)(((unsigned)os_rand() << 15 ^ (unsigned)os_rand()) % (unsigned)total);
        for (number = 0; number < kind_count - 1; number++) {
            at -= is_out[number] ? 0 : draw_weight(number);
            if (at < 0)
                break;
        }
        is_out[number] = 1;
        open = open_teams(number, teams, count);
        wanted = drawn_count(number, open);
        if (open > 0 && wanted <= open && run_drawn(number, teams, wanted))
            taken = wanted;
    }
    free(is_out);
    /* The first team gets no mission in this turn. */
    return taken > 0 ? taken : 1;
}

int mission_mods_drawn(int team)
{
    int i, k, count = 0;

    for (i = 0; i < RUNS; i++)
        for (k = 0; runs[i].used && runs[i].drawn && k < runs[i].part_count; k++)
            if (runs[i].parts[k].team == team && !runs[i].parts[k].over)
                count += mission_mods_record(runs[i].number, NULL)->objective == MISSION_TRADE ? 2 : 1;
    return count;
}

int mission_mods_run(void)
{
    int i;

    for (i = 0; i < RUNS && !runs[i].used; i++)
        ;
    return i < RUNS;
}

int mission_mods_spent(int team)
{
    int i, k, money = 0;

    for (i = 0; i < RUNS; i++)
        for (k = 0; runs[i].used && k < runs[i].part_count; k++)
            if (runs[i].parts[k].team == team)
                money += runs[i].parts[k].money;
    money -= TEAM_STOCK(team)->stake;
    return money > 0 ? money : 0;
}

/* ---- what the players see ---- */

static void copy_place(char out[WIRE_MISSION_PLACE_SIZE], const char *text)
{
    snprintf(out, WIRE_MISSION_PLACE_SIZE, "%s", text);
}

static void show_run(int slot, const Run *run, const Part *part, WireMission *out)
{
    const Kind *k = &kinds[run->number];
    int i;

    out->slot = (uint8_t)slot;
    out->mission = (uint16_t)run->number;
    out->role = (uint8_t)(part->role + 1);
    out->flags = (uint8_t)((run->ends_at != 0 ? WIRE_MISSION_HAS_END : 0) | (part->partner != -1 ? WIRE_MISSION_HAS_PARTNER : 0) |
                           (run->item_type != -1 ? WIRE_MISSION_HAS_ITEM : 0) | (run->in_building ? WIRE_MISSION_IN_BUILDING : 0));
    out->partner = (uint16_t)(part->partner != -1 ? part->partner : 0);
    out->item = (uint16_t)(run->item_type != -1 ? run->item_type : 0);
    if (part->wants >= 0 && run->items[part->wants].item != -1)
        out->item = (uint16_t)sr_items[run->items[part->wants].item].type;
    out->reward = (uint32_t)(part->wants == NO_ITEM ? 0 : part->reward);
    out->money = (uint32_t)part->money;
    out->end = (uint32_t)run->end;
    out->objective_count = k->goal_count;
    for (i = 0; i < k->goal_count; i++) {
        const int hidden = is_goal_hidden(k, part, i);

        out->objectives[i].flags = (uint8_t)(((part->complete & 1u << i) != 0 ? WIRE_OBJECTIVE_COMPLETE : 0) | (hidden ? WIRE_OBJECTIVE_HIDDEN : 0));
        /* The progress of a hidden objective is not for the player. */
        out->objectives[i].progress = (uint32_t)(hidden ? 0 : part->progress[i]);
        out->objectives[i].goal = (uint32_t)k->goals[i].goal;
    }
    copy_place(out->location, run->location);
    if (k->destinations.count > 0)
        write_corner(&k->destinations.items[0].pos, out->destination, sizeof out->destination);
    else if (run->item_count > 0 && part->team != -1)
        snprintf(out->destination, sizeof out->destination, "%s base", team_title(part->team));
}

/* A mission of the game of a new team. The packets of the game have it only for the five companies. */
static int show_of_game(int slot, int team, const Mission *m, WireMission *out)
{
    if (team < TEAM_COMPANIES || !team_in_play(team) || !m->active || (unsigned)m->kind >= 7u)
        return 0;
    out->slot = (uint8_t)slot;
    out->mission = (uint16_t)numbers[m->kind];
    out->role = roles_of_game[m->kind];
    out->flags = WIRE_MISSION_HAS_END | WIRE_MISSION_HAS_ITEM | (m->kind >= 3 ? WIRE_MISSION_HAS_PARTNER : 0) | (m->kind == 0 ? WIRE_MISSION_IN_BUILDING : 0);
    out->partner = (uint16_t)(m->kind >= 3 ? m->partner : 0);
    out->item = (uint16_t)m->item_type;
    out->reward = (uint32_t)m->cash;
    out->money = (uint32_t)(m->stake > 0 ? m->stake : 0);
    out->end = (uint32_t)(m->expire / CLOCK_MINUTE);
    if (m->kind == 0 && m->site >= 0 && m->site < g_city.num_buildings)
        write_corner(&((const City *)(const void *)((const uint8_t *)&g_city + (size_t)m->site * 0x9dc))->building_pos, out->location, sizeof out->location);
    return 1;
}

static unsigned hash_of(const WireMission *shown)
{
    const uint8_t *bytes = (const uint8_t *)shown;
    unsigned value = 2166136261u;
    size_t i;

    for (i = 0; i < sizeof *shown; i++)
        value = (value ^ bytes[i]) * 16777619u;
    return value | 1u;
}

static void tell_player(int player)
{
    int slot, i;

    if (!actions_player_has_records(player))
        return;
    for (slot = 0; slot < RUNS + GAME_SLOTS; slot++) {
        WireMission shown;
        int has = 0;
        unsigned value;

        memset(&shown, 0, sizeof shown);
        if (slot >= RUNS)
            has = show_of_game(slot, sr_players[player].team, &team_missions(sr_players[player].team)[slot - RUNS], &shown);
        for (i = 0; slot < RUNS && runs[slot].used && !has && i < runs[slot].part_count; i++)
            if (!runs[slot].parts[i].over && has_part(&runs[slot].parts[i], player)) {
                show_run(slot, &runs[slot], &runs[slot].parts[i], &shown);
                has = 1;
            }
        value = has ? hash_of(&shown) : 0;
        if (known[player][slot] == value)
            continue;
        if (!has) {
            shown.slot = (uint8_t)slot;
            shown.mission = WIRE_NO_MISSION;
        }
        if (!actions_show_mission(player, &shown))
            return;
        known[player][slot] = value;
    }
}

void missions_told(const WireMission *mission)
{
    told[mission->slot] = *mission;
}

void missions_told_clear(void)
{
    int i;

    for (i = 0; i < WIRE_MISSION_SLOTS; i++)
        told[i].mission = WIRE_NO_MISSION;
}

const WireMission *mission_told(int slot)
{
    /* The table starts with zeros, and a mission in it has an objective, an item or an end. */
    const WireMission *m = &told[slot];

    return m->mission != WIRE_NO_MISSION && mission_mods_record(m->mission, NULL) != NULL && m->slot == slot &&
           (m->mission != 0 || m->flags != 0) ? m : NULL;
}

void mission_mods_tick(void)
{
    int i, k;

    now++;
    if (!sr_server || kind_count == 0)
        return;
    resolve();
    if (last_round != sr_game.round_number) {
        /* The things of the old round are gone. */
        last_round = sr_game.round_number;
        memset(runs, 0, sizeof runs);
        for (i = 0; i < kind_count; i++)
            memset(kinds[i].history, 0, sizeof kinds[i].history);
    }
    for (i = 0; i < PLAYERS; i++) {
        /* Another player can have the place of one that left. */
        if (sr_players[i].active != 0 && sr_players[i].account == known_account[i])
            continue;
        if (known_account[i] != NOT_SET) {
            for (k = 0; k < kind_count; k++) {
                const MissionRecord *r = mission_mods_record(k, NULL);

                if (r != NULL && r->scope == MISSION_OF_PLAYER)
                    memset(&kinds[k].history[i], 0, sizeof kinds[k].history[i]);
            }
            for (k = 0; k < RUNS; k++)
                if (runs[k].used && runs[k].parts[0].player == i)
                    clear_run(&runs[k]);
        }
        memset(known[i], 0, sizeof known[i]);
        known_account[i] = sr_players[i].active != 0 ? sr_players[i].account : NOT_SET;
    }
    for (i = 0; i < RUNS; i++)
        if (runs[i].used && (now + (unsigned)i) % LOOK_STEP == 0)
            look_at(&runs[i]);
    for (i = 0; i < PLAYERS; i++)
        if (is_player(i) && (now + (unsigned)i) % TELL_STEP == 0)
            tell_player(i);
}

#endif
