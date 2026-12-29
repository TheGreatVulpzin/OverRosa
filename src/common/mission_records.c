/* The keys of a mission. See mission_records.h. */
#include "mission_records.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define FIELD(f) offsetof(MissionRecord, f), sizeof(((MissionRecord *)0)->f)
#define ROLE(f) offsetof(MissionRole, f), sizeof(((MissionRole *)0)->f)
#define STEP(f) offsetof(MissionStep, f), sizeof(((MissionStep *)0)->f)

/* The odds of the game: a cash of 1000 moves the price by 2.5 percent. */
#define PRICE_OF_REWARD 0.000025f

static const char *const objective_words[] = {"none", "deliver", "trade", "enter", NULL};
static const char *const scope_words[] = {"team", "player", "server", NULL};
static const char *const split_words[] = {"each", "split", "carrier", NULL};

/* One whole number, or two with ".." between them. */
static int read_range(const char *value, int most, int out[2])
{
    const char *dots = strstr(value, "..");
    char first[24];
    double from, to;

    if (dots == NULL) {
        if (!mod_read_number(value, MOD_UNIT_NONE, 0, most, &from) || from != floor(from))
            return 0;
        out[0] = out[1] = (int)from;
        return 1;
    }
    if ((size_t)(dots - value) >= sizeof first)
        return 0;
    memcpy(first, value, (size_t)(dots - value));
    first[dots - value] = 0;
    if (!mod_read_number(first, MOD_UNIT_NONE, 0, most, &from) || !mod_read_number(dots + 2, MOD_UNIT_NONE, 0, most, &to) || from != floor(from) ||
        to != floor(to) || from > to)
        return 0;
    out[0] = (int)from;
    out[1] = (int)to;
    return 1;
}

static int read_reward(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    return read_range(value, MISSION_REWARD_MAX, field);
}

static int read_guards(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    return read_range(value, MISSION_GUARDS_MAX, field);
}

/* The names of other objectives. finish() looks for them. */
static int read_objectives(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    const char *at = value;
    char one[MOD_REF_SIZE];
    int count = 0;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    if (strlen(value) >= MISSION_TEXT_SIZE)
        return 0;
    while (mod_list_next(&at, one, sizeof one)) {
        if (!mod_word_ok(one, MOD_WORD_SIZE))
            return 0;
        count++;
    }
    if (count == 0)
        return 0;
    strcpy(field, value);
    return 1;
}

static const ModList role_list = {offsetof(MissionRecord, role_count), offsetof(MissionRecord, roles), sizeof(MissionRole), MISSION_ROLES_MAX, "roles", NULL};
static const ModList step_list = {offsetof(MissionRecord, step_count), offsetof(MissionRecord, steps), sizeof(MissionStep), MISSION_OBJECTIVES_MAX, "objectives", NULL};

#define REWARD_WORDS "a whole number from 0 to 1000000, or two of them such as 1000..4000"
#define PLACES(key, text) \
    {#key, MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(key), .read = map_location_read_key, .expected = MAP_LOCATION_EXPECTED, .help = text}
#define WHEN(key, text) \
    {#key, MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(key), .read = condition_read_key, .expected = "a condition such as on_foot or money>=100", \
     .flags = MOD_KEY_SERVER, .help = text}
#define MESSAGE(key, text) {#key, MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(key), .flags = MOD_KEY_SERVER, .help = text}
#define EVENT(event, text) \
    {#event "_action", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(event##_action), .target = MOD_TARGET_ACTION, .flags = MOD_KEY_SERVER, .help = "The action that runs " text}, \
    {#event "_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(event##_effect), .target = MOD_TARGET_EFFECT, .flags = MOD_KEY_SERVER, \
     .help = "What the players of the mission see and hear " text}
#define PRICE(key, text) \
    {#key, MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(key), .min = -1, .max = 1, .help = text}

/* The packet of a mission says the place of a role and of each objective, so a client needs each key that makes one of them. */
static const ModKey own[] = {
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The name that the players read. With no key it is Acquisition (deliver) or Transaction (trade)"},
    {"objective", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(objective), .words = objective_words, .standard = "none",
     .help = "What the game does by itself: bring an item to a place (deliver), get an item from another team (trade), be in a place (enter)"},
    {"scope", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(scope), .words = scope_words, .standard = "team", .help = "Who has the mission: teams, one player, or all the players of the server"},
    {"description", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(description),
     .help = "What the mission says. It can have {item}, {vehicle}, {location}, {destination}, {team}, {partner}, {reward}, {money}, {progress} and {goal}. "
             "A mission with a list of objectives can have no description"},
    {"goal", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(goal), .min = 1, .max = 1000000,
     .help = "How many: items to deliver, players in the place, or the progress that actions add. With no key it is 1"},
    {"complete_condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(complete_condition), .read = condition_read_key,
     .expected = "a condition such as on_foot or money>=100", .help = "The objective is complete when this is true for one player of the mission"},
    {"items", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(items), .max = MISSION_LIST_NAMES, .target = MOD_TARGET_ITEM, .help = "The items that the mission can take. It takes one by chance for each item that it needs"},
    PLACES(location, "Where the item appears, or the place to enter. With more places the mission takes one by chance"),
    PLACES(destination, "Where the item goes. With no key it is the bank of the own base"),
    {"vehicle", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(vehicle), .target = MOD_TARGET_VEHICLE, .help = "The item is in this vehicle, and it drives around the city"},
    {"guard_count", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(guard_count), .read = read_guards, .flags = MOD_KEY_SERVER,
     .expected = "a whole number from 0 to 16, or two of them such as 2..5", .help = "How many guards with guns are at the place"},
    {"teams", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(teams), .max = MISSION_LIST_NAMES, .target = MOD_TARGET_TEAM, .flags = MOD_KEY_SERVER,
     .help = "The teams that can get the mission. With no key they are the teams with shares"},
    {"min_teams", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(min_teams), .min = 1, .max = 64, .flags = MOD_KEY_SERVER, .help = "The mission needs this many teams with players"},
    {"max_teams", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(max_teams), .min = 1, .max = 64, .flags = MOD_KEY_SERVER, .help = "The mission takes at most this many teams. With no key there is no limit"},
    {"reward", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(reward), .read = read_reward, .flags = MOD_KEY_SERVER, .expected = REWARD_WORDS,
     .help = "The money for the players that complete it. 1000..4000 is a number by chance"},
    {"reward_split", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(reward_split), .words = split_words, .standard = "each", .flags = MOD_KEY_SERVER,
     .help = "Each player gets all of the reward (each), a part of it (split), or only the player that completes the mission gets it (carrier)"},
    PRICE(share_price_change, "The change of the price of a share of the team that completes it: 0.05 is 5 percent. With no key it follows the reward"),
    PRICE(rival_share_price_change, "The change for the other teams of the mission. With no key a trade takes the half of share_price_change"),
    {"weight", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(weight), .min = 0, .max = 1000, .flags = MOD_KEY_SERVER,
     .help = "How often the game chooses it. With 0 only an action starts it. The limo of the game has 50, and the building 30"},
    {"time_limit", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(time_limit), .min = 1, .max = MOD_TICKS_DAY, .flags = MOD_KEY_SERVER, .help = "The mission fails after this time"},
    WHEN(condition, "The mission can start only when this is true for a player of the team, or for the player"),
    WHEN(fail_condition, "The mission fails when this is true for one player of the mission"),
    {"repeat", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(repeat), .min = 1, .max = 1000, .flags = MOD_KEY_SERVER,
     .help = "How many times a team or a player can have it in a round. With no key there is no limit"},
    {"cooldown", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(cooldown), .min = 1, .max = MOD_TICKS_DAY, .flags = MOD_KEY_SERVER, .help = "The time after its end before the same team or player can have it again"},
    MESSAGE(start_message, "The players of the mission read it at the start"),
    MESSAGE(complete_message, "The players that completed the mission read it"),
    MESSAGE(fail_message, "The players read it when the mission fails, and when another team completed it"),
    EVENT(start, "when the mission starts"),
    EVENT(complete, "when the mission is complete"),
    EVENT(fail, "when the mission fails"),
    EVENT(cancel, "when an action cancels the mission"),
    {"role.<name>.team_count", MOD_KEY_WHOLE, MOD_UNIT_NONE, ROLE(team_count), .min = 1, .max = 64, .list = &role_list,
     .help = "How many teams have this role. With no key it is 1, and the last role takes the teams that are left"},
    {"role.<name>.description", MOD_KEY_TEXT, MOD_UNIT_NONE, ROLE(description), .list = &role_list, .help = "The description for a team with this role"},
    {"role.<name>.reward", MOD_KEY_CUSTOM, MOD_UNIT_NONE, ROLE(reward), .read = read_reward, .expected = REWARD_WORDS, .list = &role_list,
     .help = "The reward for a team with this role, in place of reward"},
    {"role.<name>.money", MOD_KEY_WHOLE, MOD_UNIT_NONE, ROLE(money), .min = 0, .max = MISSION_REWARD_MAX, .list = &role_list,
     .help = "The money that the account of the team gets for the mission. The team gives back what it does not spend"},
    {"role.<name>.has_item", MOD_KEY_YES_NO, MOD_UNIT_NONE, ROLE(has_item), .standard = "no", .list = &role_list,
     .help = "The item of a trade starts in the base of this team. When more roles have one, each of them wants the item of the next one"},
    {"objective.<name>.description", MOD_KEY_TEXT, MOD_UNIT_NONE, STEP(description), .list = &step_list, .help = "The row of the objective in the list of the mission. An objective with no description does not show there"},
    {"objective.<name>.goal", MOD_KEY_WHOLE, MOD_UNIT_NONE, STEP(goal), .min = 1, .max = 1000000, .list = &step_list,
     .help = "The progress that completes the objective. The action add_mission_progress adds to it"},
    {"objective.<name>.condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, STEP(condition), .read = condition_read_key, .list = &step_list,
     .expected = "a condition such as on_foot or money>=100", .help = "The objective is complete when this is true for one player of the mission"},
    {"objective.<name>.optional", MOD_KEY_YES_NO, MOD_UNIT_NONE, STEP(optional), .standard = "no", .list = &step_list, .help = "The mission can complete with no such objective"},
    {"objective.<name>.requires", MOD_KEY_CUSTOM, MOD_UNIT_NONE, STEP(needs), .read = read_objectives, .list = &step_list,
     .expected = "names of objectives of the same mission", .help = "The objective does not show or count until these ones are complete"},
    {"objective.<name>.hidden", MOD_KEY_YES_NO, MOD_UNIT_NONE, STEP(hidden), .standard = "no", .list = &step_list,
     .help = "The objective does not show until it is complete, or until the action show_objective. It counts before that"},
    {"objective.<name>.hidden_text", MOD_KEY_TEXT, MOD_UNIT_NONE, STEP(hidden_text), .list = &step_list,
     .help = "The row of the objective while it does not show, such as ???. With no key there is no row"},
};

static const ModKeyGroup groups[] = {MOD_OWN(own)};

/* What the keys of an objective need, or NULL. */
static const char *missing_key(const MissionRecord *r)
{
    const int moves = r->objective == MISSION_DELIVER || r->objective == MISSION_TRADE;
    int i, has_text = r->description[0] != 0;

    if (moves && r->items[0] == 0)
        return "items";
    if (r->objective == MISSION_DELIVER && r->location[0] == 0 && r->vehicle[0] == 0)
        return "location or vehicle";
    if (r->objective == MISSION_DELIVER && r->scope != MISSION_OF_TEAM && r->destination[0] == 0)
        return "destination";
    if (r->objective == MISSION_ENTER && r->location[0] == 0)
        return "location";
    if (!moves && r->title[0] == 0)
        return "title";
    for (i = 0; i < r->step_count && !has_text; i++)
        has_text = r->steps[i].description[0] != 0;
    return !moves && !has_text ? "description or objective.<name>.description" : NULL;
}

static int refuse(char *why, size_t why_size, const char *key, const char *needs)
{
    snprintf(why, why_size, "%s: requires %s", key, needs);
    return 0;
}

/* The place of an objective with a name, or -1. */
static int find_step(const MissionRecord *r, const char *name)
{
    int i;

    for (i = 0; i < r->step_count; i++)
        if (mod_name_equal(r->steps[i].name, name))
            return i;
    return -1;
}

/* The objectives that come before another one. Bits. */
static unsigned needs_of(const MissionRecord *r, const MissionStep *s)
{
    const char *at = s->needs;
    char one[MOD_REF_SIZE];
    unsigned needs = 0;

    while (mod_list_next(&at, one, sizeof one)) {
        const int step = find_step(r, one);

        if (step != -1)
            needs |= 1u << step;
    }
    return needs;
}

static int finish_steps(const MissionRecord *r, char *why, size_t why_size)
{
    unsigned open = 0, before;
    int i;

    for (i = 0; i < r->step_count; i++) {
        const MissionStep *s = &r->steps[i];
        const char *at = s->needs;
        char one[MOD_REF_SIZE];

        while (mod_list_next(&at, one, sizeof one))
            if (find_step(r, one) == -1) {
                snprintf(why, why_size, "objective.%s.requires: objective \"%s\" not found", s->name, one);
                return 0;
            }
        if (s->hidden_text[0] != 0 && !s->hidden && s->needs[0] == 0) {
            snprintf(why, why_size, "objective.%s.hidden_text: requires hidden=yes or requires", s->name);
            return 0;
        }
    }
    /* Open the objectives in turns. One that stays closed waits for itself. */
    do {
        before = open;
        for (i = 0; i < r->step_count; i++)
            if ((needs_of(r, &r->steps[i]) & ~open) == 0)
                open |= 1u << i;
    } while (open != before);
    for (i = 0; i < r->step_count; i++)
        if ((open & 1u << i) == 0) {
            snprintf(why, why_size, "objective.%s.requires: the objective requires itself", r->steps[i].name);
            return 0;
        }
    return 1;
}

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    MissionRecord *r = data;
    const int moves = r->objective == MISSION_DELIVER || r->objective == MISSION_TRADE;
    const char *needed = missing_key(r);
    int i, holders = 0;

    if (needed != NULL) {
        if (needed[0] == 'd' && r->objective == MISSION_DELIVER)
            snprintf(why, why_size, "missing key, scope=%s requires destination", scope_words[r->scope]);
        else
            snprintf(why, why_size, "missing key, objective=%s requires %s", objective_words[r->objective], needed);
        return 0;
    }
    for (i = 0; i < r->role_count; i++)
        holders += r->roles[i].has_item;
    if (r->objective == MISSION_TRADE && (holders == 0 || r->role_count < 2))
        return refuse(why, why_size, "objective", "two roles, and one with role.<name>.has_item=yes with objective=trade");
    if (holders > 0 && r->objective != MISSION_TRADE)
        return refuse(why, why_size, "role.<name>.has_item", "objective=trade");
    if (r->role_count > 0 && r->scope != MISSION_OF_TEAM)
        return refuse(why, why_size, "role.<name>", "scope=team");
    if (r->objective == MISSION_TRADE && r->goal > 1) {
        snprintf(why, why_size, "goal: cannot be used with objective=trade");
        return 0;
    }
    if (r->objective == MISSION_DELIVER && r->goal > MISSION_ITEMS_MAX) {
        snprintf(why, why_size, "goal: too many items (max %d)", MISSION_ITEMS_MAX);
        return 0;
    }
    if (r->items[0] != 0 && !moves)
        return refuse(why, why_size, "items", "objective=deliver or trade");
    if (r->destination[0] != 0 && !moves)
        return refuse(why, why_size, "destination", "objective=deliver or trade");
    if (r->vehicle[0] != 0 && r->objective != MISSION_DELIVER)
        return refuse(why, why_size, "vehicle", "objective=deliver");
    if (r->vehicle[0] != 0 && r->location[0] != 0) {
        snprintf(why, why_size, "vehicle: cannot be used with location");
        return 0;
    }
    if (r->guard_count[1] > 0 && r->location[0] == 0 && r->vehicle[0] == 0)
        return refuse(why, why_size, "guard_count", "location or vehicle");
    if (r->max_teams > 0 && r->min_teams > r->max_teams) {
        snprintf(why, why_size, "min_teams: must not be above max_teams");
        return 0;
    }
    if (!finish_steps(r, why, why_size))
        return 0;
    if (!mod_seen(seen, "share_price_change"))
        r->share_price_change = MISSION_PRICE_NOT_SET;
    if (!mod_seen(seen, "rival_share_price_change"))
        r->rival_share_price_change = MISSION_PRICE_NOT_SET;
    return 1;
}

int mission_goals(const MissionRecord *r, MissionGoal goals[MISSION_GOALS_MAX])
{
    int i, count = 0, first = 0;

    if (r->objective != MISSION_NO_OBJECTIVE || r->goal > 0 || r->complete_condition[0] != 0)
        goals[count++] = (MissionGoal){"", "", r->complete_condition, r->objective, r->goal > 0 ? r->goal : 1, r->goal > 0, 0, 0, "", 0};
    first = count;
    for (i = 0; i < r->step_count; i++) {
        const MissionStep *s = &r->steps[i];

        goals[count++] = (MissionGoal){s->name, s->description, s->condition, MISSION_NO_OBJECTIVE, s->goal > 0 ? s->goal : 1, s->goal > 0, s->optional,
                                       s->hidden, s->hidden_text, needs_of(r, s) << first};
    }
    return count;
}

const char *mission_title(const MissionRecord *r)
{
    if (r->title[0] != 0)
        return r->title;
    return r->objective == MISSION_TRADE ? "Transaction" : "Acquisition";
}

float mission_price_change(const MissionRecord *r, int reward, int rival)
{
    const float own_change = r->share_price_change != MISSION_PRICE_NOT_SET ? r->share_price_change : (float)reward * PRICE_OF_REWARD;
    const float change = !rival ? own_change : r->rival_share_price_change != MISSION_PRICE_NOT_SET ? r->rival_share_price_change :
                         r->objective == MISSION_TRADE ? own_change * -0.5f : 0.0f;

    return change > 1.0f ? 1.0f : change < -1.0f ? -1.0f : change;
}

void mission_text(char *out, size_t size, const char *text, const MissionValues *v)
{
    char reward[16], money[16], progress[16], goal[16];
    const MessageMark marks[] = {{"{item}", v->item}, {"{vehicle}", v->vehicle}, {"{location}", v->location}, {"{destination}", v->destination},
                                 {"{team}", v->team}, {"{partner}", v->partner}, {"{reward}", reward}, {"{money}", money},
                                 {"{progress}", progress}, {"{goal}", goal}};

    snprintf(reward, sizeof reward, "%d", v->reward);
    snprintf(money, sizeof money, "%d", v->money);
    snprintf(progress, sizeof progress, "%d", v->progress);
    snprintf(goal, sizeof goal, "%d", v->goal);
    message_fill(out, size, text, marks, MOD_COUNT(marks));
}

const char *mission_description(const MissionRecord *r, int role, int in_building, int has_money)
{
    if (role >= 0 && role < r->role_count && r->roles[role].description[0] != 0)
        return r->roles[role].description;
    if (r->description[0] != 0)
        return r->description;
    if (r->objective == MISSION_TRADE)
        return has_money ? "Negotiate the best terms and execute the deal. You have been provided with ${money}." : "Negotiate the best terms and execute the deal.";
    if (r->objective != MISSION_DELIVER)
        return "";
    if (r->vehicle[0] != 0)
        return "The {item} is in a {vehicle} driving around randomly.";
    return in_building ? "The {item} is in a building near the {location}" : "The {item} is near the {location}";
}

const ModType mod_type_mission = {
    .name = "mission", .record_size = sizeof(MissionRecord), .max_sections = MISSION_MAX, .max_records = MISSION_MAX, .first_number = MISSIONS_OF_GAME,
    .game = MOD_TARGET_MISSION, .game_count = MISSIONS_OF_GAME, .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish,
    .help = "Something that teams, a player or all the players do for a reward",
};
