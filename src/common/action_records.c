/* The keys of an action. See action_records.h. */
#include "action_records.h"

#include <stdio.h>
#include <string.h>

#include "status_records.h"

#define FIELD(f) offsetof(ActionRecord, f), sizeof(((ActionRecord *)0)->f)
#define HOUR (60 * 60 * 60)

static const char *const kind_words[] = {"heal", "damage", "blast", "give", "take", "money", "spawn", "remove", "launch", "wait", "message", "refill",
                                         "attach", "detach", "open", "lock", "add_status", "remove_status", "teleport",
                                         "start_mission", "complete_mission", "fail_mission", "cancel_mission", "complete_objective", "add_mission_progress",
                                         "show_objective", "set_state", NULL};
static const char *const value_words[] = {"on", "off", "toggle", NULL};
static const char *const target_words[] = {"user", "self", "other", "aim", "owner", "owned", "nearby", "team", "all", NULL};
static const char *const cancel_words[] = {"use", "use_release", "use2", "use2_release", "fire", "load", "unload", "pickup", "drop",
                                           "equip", "unequip", "land", "attach", "detach", "store", "retrieve", "open", "close", "locked", "ring", "dial",
                                           "damage", "destroy", "engine_start", "engine_stop", "hurt", "move", "death", NULL};
/* An error here says that an event of a thing has no word in the list. */
typedef char cancel_words_match_events[sizeof cancel_words / sizeof cancel_words[0] == ACTION_CANCEL_COUNT + 1 ? 1 : -1];

#define DAMAGE(key, field, text) \
    {key, MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(field), .min = 0, .max = 10000, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER, .help = text}

/* The name of a mount, of an objective or of a state. */
static int read_word(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    if (!mod_word_ok(value, MOD_WORD_SIZE))
        return 0;
    strcpy(field, value);
    return 1;
}

static const ModKey own[] = {
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The text of its button in a shop"},
    {"action", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(kind), .words = kind_words, .flags = MOD_KEY_NEEDED | MOD_KEY_SERVER, .help = "What it does"},
    {"target", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(target), .words = target_words, .flags = MOD_KEY_SERVER, .help = "Who or what it changes. With no key it is the usual one of the action"},
    {"condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(condition), .read = condition_read_key, .expected = "a condition such as bleeding or target.health<50", .flags = MOD_KEY_SERVER,
     .help = "The action fails when this is not true"},
    {"price", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(price), .min = 0, .max = 1000000, .help = "The money that it takes from the user"},
    {"consume", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(consume), .standard = "false", .flags = MOD_KEY_SERVER, .help = "It takes one use of the item"},
    {"cooldown", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(cooldown), .min = 0, .max = HOUR, .flags = MOD_KEY_SERVER, .help = "The time before the same user can run it again"},
    {"chance", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(chance), .min = 0, .max = 1, .standard = "1", .flags = MOD_KEY_SERVER, .help = "The chance that it works"},
    {"repeat_count", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(repeat_count), .min = 1, .max = 1000, .standard = "1", .flags = MOD_KEY_SERVER, .help = "How many times it runs"},
    {"repeat_delay", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(repeat_delay), .min = 1, .max = 3600, .standard = "1s", .flags = MOD_KEY_SERVER, .help = "The time between two runs"},
    {"effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(effect), .target = MOD_TARGET_EFFECT, .flags = MOD_KEY_SERVER, .help = "What the players see and hear when it works"},
    {"message", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(message), .flags = MOD_KEY_SERVER, .help = "A text on the screen of the target when it works"},
    {"next", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(next), .target = MOD_TARGET_ACTION, .flags = MOD_KEY_SERVER, .help = "The action that runs after it, when it works"},
    {"fail_action", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(fail_action), .target = MOD_TARGET_ACTION, .flags = MOD_KEY_SERVER, .help = "The action that runs when it fails"},
    {"fail_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(fail_effect), .target = MOD_TARGET_EFFECT, .flags = MOD_KEY_SERVER, .help = "What the players see and hear when it fails"},
    {"range", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(range), .min = 0, .max = 100, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER, .standard = "3m", .help = "How far target=aim reaches"},
    {"radius", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(radius), .min = 0.5, .max = 1000, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER, .standard = "5m", .help = "How far target=nearby and a blast reach"},
    {"amount", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(amount), .min = -1000000, .max = 1000000, .flags = MOD_KEY_SERVER,
     .help = "Health, money, uses or progress. A refill with no key fills the item, and a progress with no key is 1"},
    {"stop_bleeding", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(stop_bleeding), .standard = "false", .flags = MOD_KEY_SERVER, .help = "A heal also ends the bleeding"},
    {"revive", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(revive), .standard = "false", .flags = MOD_KEY_SERVER, .help = "A heal also works on a player with no health left"},
    DAMAGE("damage", damage, "Points of health. In a blast it is the damage in the center"),
    DAMAGE("damage.head", damage_head, "The damage for a hit on the head, in place of damage"),
    DAMAGE("damage.torso", damage_torso, "The damage for a hit on the torso"),
    DAMAGE("damage.arm", damage_arm, "The damage for a hit on an arm"),
    DAMAGE("damage.leg", damage_leg, "The damage for a hit on a leg"),
    DAMAGE("damage.vehicle", damage_vehicle, "The damage to a vehicle"),
    {"bleed_chance", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(bleed_chance), .min = 0, .max = 1, .flags = MOD_KEY_SERVER, .help = "The chance that the target bleeds"},
    {"stun", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(stun), .min = 0, .max = 100, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER, .help = "How long the target loses its balance: ticks for each point of damage"},
    {"push", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(push), .min = 0, .max = 100.0 / 60.0, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER,
     .help = "The speed that a person gets, away from the place. A heavier thing gets less"},
    {"push_up", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(push_up), .min = 0, .max = 100.0 / 60.0, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER,
     .help = "More speed straight up, so a blast throws things in the air"},
    {"push.vehicle", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(push_vehicle), .min = 0, .max = 100.0 / 60.0, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER,
     .help = "The speed that a vehicle gets, in place of push. Its mass does not count"},
    {"push_up.vehicle", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(push_up_vehicle), .min = 0, .max = 100.0 / 60.0, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER,
     .help = "The speed straight up that a vehicle gets, in place of push_up. Its mass does not count"},
    {"ragdoll_time", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(ragdoll_time), .min = 0, .max = 3600, .flags = MOD_KEY_SERVER,
     .help = "How long the body of a person is limp, also with no damage. In a blast it is the time in the center"},
    {"falloff", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(falloff), .min = 0, .max = 16, .standard = "1", .flags = MOD_KEY_SERVER,
     .help = "How the force of a blast ends with the distance: 0 is full up to the radius, 1 is a straight line, 2 falls faster near the center"},
    {"wave_speed", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(wave_speed), .min = 0, .max = 10000.0 / 60.0, .standard = "343m/s", .flags = MOD_KEY_SERVER,
     .help = "How fast a blast goes out, so it comes later to a thing far away. The usual speed is the one of sound. With 0 it is everywhere at once"},
    {"glass_range", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(glass_range), .min = 0, .max = 4096, .flags = MOD_KEY_SERVER,
     .help = "How far away a blast breaks the windows of buildings and vehicles. With no key it is the radius, and 0 breaks none. Behind a wall it is half"},
    {"entity", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(entity), .target = MOD_TARGET_ENTITY, .flags = MOD_KEY_SERVER, .help = "The item, the vehicle or the prop that it makes, gives, takes or removes"},
    {"count", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(count), .min = 1, .max = 100, .standard = "1", .flags = MOD_KEY_SERVER, .help = "How many"},
    {"speed", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(speed), .min = 0, .max = 1000.0 / 60.0, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER, .help = "The speed of a thing that it launches"},
    {"spread", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(spread), .min = 0, .max = 1, .flags = MOD_KEY_SERVER, .help = "How far the direction can change"},
    {"mount", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(mount), .read = read_word, .expected = "the name of a mount, such as sight", .flags = MOD_KEY_SERVER,
     .help = "The mount of the item that takes the piece or gives it back"},
    {"value", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(value), .words = value_words, .standard = "on", .flags = MOD_KEY_SERVER,
     .help = "Opens or locks the door or the container or starts the state (on), closes, unlocks or ends it (off), or changes it (toggle)"},
    {"state", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(state), .read = read_word, .expected = "the name of a state of a mod, such as siren", .flags = MOD_KEY_SERVER,
     .help = "The state of the target that it changes (state.<name>)"},
    {"status", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(status), .target = MOD_TARGET_STATUS, .flags = MOD_KEY_SERVER, .help = "The status that it gives to a player or takes away"},
    {"duration", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(duration), .min = 1, .max = STATUS_TIME_MAX, .flags = MOD_KEY_SERVER, .help = "How long the status stays, in place of the duration of the status"},
    {"location", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(location), .read = map_location_read_key, .flags = MOD_KEY_SERVER, .expected = MAP_LOCATION_EXPECTED,
     .help = "Where the thing appears, in place of the target. It takes the next free place"},
    {"destination", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(location), .read = map_location_read_key, .flags = MOD_KEY_SERVER, .expected = MAP_LOCATION_EXPECTED,
     .help = "Where the player goes. It takes the next free place"},
    {"mission", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(mission), .max = ACTION_MISSION_NAMES, .target = MOD_TARGET_MISSION, .flags = MOD_KEY_SERVER,
     .help = "The mission that it starts or changes. With more than one, such as #tag, a start takes one by weight"},
    {"objective", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(objective), .read = read_word, .expected = "the name of an objective, such as fuel", .flags = MOD_KEY_SERVER,
     .help = "The objective of the mission. With no key it is the first one"},
    {"time", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(time), .min = 1, .max = HOUR, .flags = MOD_KEY_SERVER, .help = "How long a wait takes"},
    {"progress_text", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(progress_text), .flags = MOD_KEY_SERVER, .help = "The user sees a bar with this text while the wait runs"},
    {"end_condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(end_condition), .read = condition_read_key, .expected = "a condition such as on_foot or self.ammo>0", .flags = MOD_KEY_SERVER,
     .help = "The wait also ends when this is true"},
    {"cancel_events", MOD_KEY_WORDS, MOD_UNIT_NONE, FIELD(cancel_events), .words = cancel_words, .max = ACTION_CANCEL_COUNT, .flags = MOD_KEY_SERVER,
     .help = "What stops the wait: something that happens to the user or to the item. Then next does not run"},
    {"cancel_action", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(cancel_action), .target = MOD_TARGET_ACTION, .flags = MOD_KEY_SERVER, .help = "The action that runs when the wait stops"},
    {"cancel_effect", MOD_KEY_NAME, MOD_UNIT_NONE, FIELD(cancel_effect), .target = MOD_TARGET_EFFECT, .flags = MOD_KEY_SERVER, .help = "What the players see and hear when the wait stops"},
};

static const ModKeyGroup groups[] = {MOD_OWN(own)};

#define BIT(kind) (1u << (kind))
#define OBJECTIVES (BIT(ACTION_COMPLETE_OBJECTIVE) | BIT(ACTION_ADD_MISSION_PROGRESS) | BIT(ACTION_SHOW_OBJECTIVE))
#define MAKES (BIT(ACTION_GIVE) | BIT(ACTION_TAKE) | BIT(ACTION_SPAWN) | BIT(ACTION_LAUNCH))
#define MISSIONS (BIT(ACTION_START_MISSION) | BIT(ACTION_COMPLETE_MISSION) | BIT(ACTION_FAIL_MISSION) | BIT(ACTION_CANCEL_MISSION) | OBJECTIVES)
#define HURTS (BIT(ACTION_DAMAGE) | BIT(ACTION_BLAST))
/* An action at a place. It has one target. */
#define PLACES (BIT(ACTION_BLAST) | BIT(ACTION_SPAWN) | BIT(ACTION_LAUNCH))

/* The keys that only some actions read. A key in another action would do nothing, so it is an error. */
static const struct {
    const char *key;
    unsigned kinds;
} uses[] = {
    {"target", BIT(ACTION_KIND_COUNT) - 1u - BIT(ACTION_WAIT)},
    {"repeat_count", BIT(ACTION_KIND_COUNT) - 1u - BIT(ACTION_WAIT)},
    {"amount", BIT(ACTION_HEAL) | BIT(ACTION_MONEY) | BIT(ACTION_REFILL) | BIT(ACTION_ADD_MISSION_PROGRESS)},
    {"stop_bleeding", BIT(ACTION_HEAL)},
    {"revive", BIT(ACTION_HEAL)},
    {"damage", HURTS},
    {"damage.head", BIT(ACTION_DAMAGE)},
    {"damage.torso", BIT(ACTION_DAMAGE)},
    {"damage.arm", BIT(ACTION_DAMAGE)},
    {"damage.leg", BIT(ACTION_DAMAGE)},
    {"damage.vehicle", HURTS},
    {"bleed_chance", HURTS},
    {"stun", HURTS},
    {"push", HURTS},
    {"push_up", BIT(ACTION_BLAST)},
    {"push.vehicle", HURTS},
    {"push_up.vehicle", BIT(ACTION_BLAST)},
    {"ragdoll_time", HURTS},
    {"falloff", BIT(ACTION_BLAST)},
    {"wave_speed", BIT(ACTION_BLAST)},
    {"glass_range", BIT(ACTION_BLAST)},
    {"entity", MAKES | BIT(ACTION_REMOVE) | BIT(ACTION_ATTACH)},
    {"mount", BIT(ACTION_ATTACH) | BIT(ACTION_DETACH)},
    {"value", BIT(ACTION_OPEN) | BIT(ACTION_LOCK) | BIT(ACTION_SET_STATE)},
    {"state", BIT(ACTION_SET_STATE)},
    {"count", MAKES},
    {"status", BIT(ACTION_ADD_STATUS) | BIT(ACTION_REMOVE_STATUS)},
    {"duration", BIT(ACTION_ADD_STATUS)},
    {"location", BIT(ACTION_SPAWN)},
    {"destination", BIT(ACTION_TELEPORT)},
    {"mission", MISSIONS},
    {"objective", OBJECTIVES},
    {"speed", BIT(ACTION_LAUNCH)},
    {"spread", BIT(ACTION_LAUNCH)},
    {"time", BIT(ACTION_WAIT)},
    {"progress_text", BIT(ACTION_WAIT)},
    {"end_condition", BIT(ACTION_WAIT)},
    {"cancel_events", BIT(ACTION_WAIT)},
    {"cancel_action", BIT(ACTION_WAIT)},
    {"cancel_effect", BIT(ACTION_WAIT)},
};

/* The target of a section with no key "target". */
static int usual_target(int kind)
{
    switch (kind) {
    case ACTION_DAMAGE: return ACTION_TO_OTHER;
    case ACTION_BLAST:
    case ACTION_SPAWN:
    case ACTION_LAUNCH:
    case ACTION_REMOVE:
    case ACTION_REFILL:
    case ACTION_DETACH:
    case ACTION_OPEN:
    case ACTION_LOCK:
    case ACTION_SET_STATE: return ACTION_TO_SELF;
    default: return ACTION_TO_USER;
    }
}

/* The key that an action cannot work without, or NULL. */
static const char *missing_key(const ActionRecord *r, const ModSeen *seen)
{
    switch (r->kind) {
    case ACTION_HEAL: return r->amount == 0 && !r->stop_bleeding && !r->revive ? "amount, stop_bleeding or revive" : NULL;
    case ACTION_DAMAGE: return mod_seen_prefix(seen, "damage") == NULL ? "damage" : NULL;
    case ACTION_BLAST:
        return r->damage == 0 && r->damage_vehicle <= 0 && r->push == 0.0f && r->push_up == 0.0f && r->push_vehicle <= 0.0f && r->push_up_vehicle <= 0.0f && r->ragdoll_time == 0 &&
                       r->glass_range <= 0.0f
                   ? "damage, push, push_up, ragdoll_time or glass_range"
                   : NULL;
    case ACTION_MONEY: return r->amount == 0 ? "amount" : NULL;
    case ACTION_GIVE:
    case ACTION_TAKE:
    case ACTION_SPAWN:
    case ACTION_LAUNCH: return r->entity[0] == 0 ? "entity" : NULL;
    case ACTION_ATTACH:
    case ACTION_DETACH: return r->mount[0] == 0 ? "mount" : NULL;
    case ACTION_ADD_STATUS:
    case ACTION_REMOVE_STATUS: return r->status[0] == 0 ? "status" : NULL;
    case ACTION_WAIT: return r->time == 0 && r->end_condition[0] == 0 ? "time or end_condition" : NULL;
    case ACTION_TELEPORT: return r->location[0] == 0 ? "destination" : NULL;
    case ACTION_START_MISSION:
    case ACTION_COMPLETE_MISSION:
    case ACTION_FAIL_MISSION:
    case ACTION_CANCEL_MISSION:
    case ACTION_COMPLETE_OBJECTIVE:
    case ACTION_ADD_MISSION_PROGRESS: return r->mission[0] == 0 ? "mission" : NULL;
    case ACTION_SHOW_OBJECTIVE: return r->mission[0] == 0 ? "mission" : r->objective[0] == 0 ? "objective" : NULL;
    case ACTION_MESSAGE: return r->message[0] == 0 ? "message" : NULL;
    case ACTION_SET_STATE: return r->state[0] == 0 ? "state" : NULL;
    default: return NULL;
    }
}

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    ActionRecord *r = data;
    int *const parts[] = {&r->damage_head, &r->damage_torso, &r->damage_arm, &r->damage_leg, &r->damage_vehicle};
    static const char *const part_keys[] = {"damage.head", "damage.torso", "damage.arm", "damage.leg", "damage.vehicle"};
    const char *needed;
    int i;

    /* A client gets the title and the price only (ModType.client_key), so the rules do not count there. */
    if (!mod_seen(seen, "action"))
        return 1;
    for (i = 0; i < MOD_COUNT(parts); i++)
        if (!mod_seen(seen, part_keys[i]))
            *parts[i] = ACTION_DAMAGE_NOT_SET;
    if (!mod_seen(seen, "push.vehicle"))
        r->push_vehicle = ACTION_PUSH_NOT_SET;
    if (!mod_seen(seen, "push_up.vehicle"))
        r->push_up_vehicle = ACTION_PUSH_NOT_SET;
    if (!mod_seen(seen, "glass_range"))
        r->glass_range = ACTION_GLASS_NOT_SET;
    for (i = 0; i < MOD_COUNT(uses); i++)
        if (mod_seen(seen, uses[i].key) && (uses[i].kinds & BIT(r->kind)) == 0) {
            snprintf(why, why_size, "%s: cannot be used with action=%s", uses[i].key, kind_words[r->kind]);
            return 0;
        }
    needed = missing_key(r, seen);
    if (needed != NULL) {
        snprintf(why, why_size, "missing key, action=%s requires %s", kind_words[r->kind], needed);
        return 0;
    }
    if (r->amount < 0 && r->kind != ACTION_MONEY && r->kind != ACTION_ADD_MISSION_PROGRESS) {
        snprintf(why, why_size, "amount: must be above 0 with action=%s", kind_words[r->kind]);
        return 0;
    }
    if (r->state[0] != 0 && entity_state_number(r->state) < ENTITY_STATE_COUNT) {
        message_value(why, why_size, "state", r->state, "a state of a mod (state.<name>). The game sets this one");
        return 0;
    }
    /* A slower wave keeps its place in the list of the waves for minutes. */
    if (r->wave_speed > 0.0f && r->wave_speed < 1.0f / 60.0f) {
        snprintf(why, why_size, "wave_speed: must be 0 or at least 1m/s");
        return 0;
    }
    if (mod_seen(seen, "repeat_delay") && r->repeat_count < 2) {
        snprintf(why, why_size, "repeat_delay: requires repeat_count");
        return 0;
    }
    if (r->time == 0 && r->progress_text[0] != 0) {
        snprintf(why, why_size, "progress_text: requires time");
        return 0;
    }
    if (!mod_seen(seen, "target"))
        r->target = usual_target(r->kind);
    if (mod_seen(seen, "range") && r->target != ACTION_TO_AIM) {
        snprintf(why, why_size, "range: requires target=aim");
        return 0;
    }
    if (mod_seen(seen, "radius") && r->target != ACTION_TO_NEARBY && r->kind != ACTION_BLAST) {
        snprintf(why, why_size, "radius: requires target=nearby or action=blast");
        return 0;
    }
    if ((BIT(r->kind) & PLACES) != 0 && r->target > ACTION_TO_OWNER) {
        snprintf(why, why_size, "target: action=%s requires one target (user, self, other, aim or owner)", kind_words[r->kind]);
        return 0;
    }
    return 1;
}

int action_wants_item(const ActionRecord *action)
{
    return action->kind == ACTION_GIVE || action->kind == ACTION_TAKE || action->kind == ACTION_ATTACH;
}

int action_cancel_find(const char *word)
{
    int i;

    for (i = 0; i < ACTION_CANCEL_COUNT; i++)
        if (mod_name_equal(cancel_words[i], word))
            return i;
    return -1;
}

/* The place of the action that a text names, or -1. */
static int follow(const ModTable *table, int place, const char *ref)
{
    const char *entry = (const char *)table->entries + (size_t)place * table->entry_size;
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (ref[0] == 0 || !mod_ref_split(ref, entry, mod, name, sizeof mod))
        return -1;
    return mod_table_find(table, mod, name);
}

int action_chain_problem(const ModTable *table, int place, char *why, size_t why_size)
{
    /* The two ways out of each action make a tree. The stack has the way from the start to the action that the loop looks at. */
    int stack[ACTION_CHAIN_MAX + 1], branch[ACTION_CHAIN_MAX + 1];
    int depth = 0, steps = 0;

    stack[0] = place;
    branch[0] = 0;
    /* The steps have a limit, because a tree of 16 levels can have many ways. */
    while (depth >= 0 && steps++ < 4096) {
        const ActionRecord *r = (const ActionRecord *)(const void *)((const char *)table->entries + (size_t)stack[depth] * table->entry_size + table->record_at);
        const int way = branch[depth]++;
        const char *key = way == 0 ? "next" : "fail_action";
        int to;

        if (way > 1) {
            depth--;
            continue;
        }
        /* After a wait the chain starts again. */
        if (way == 0 && r->kind == ACTION_WAIT)
            continue;
        to = follow(table, stack[depth], way == 0 ? r->next : r->fail_action);
        if (to < 0)
            continue;
        if (to == place) {
            snprintf(why, why_size, "%s: the chain of \"%s\" comes back to it with no action=wait", key, r->name);
            return 1;
        }
        if (depth + 1 == ACTION_CHAIN_MAX) {
            snprintf(why, why_size, "%s: too many actions in one chain (max %d with no action=wait)", key, ACTION_CHAIN_MAX);
            return 1;
        }
        stack[++depth] = to;
        branch[depth] = 0;
    }
    return 0;
}

const ModType mod_type_action = {
    .name = "action", .record_size = sizeof(ActionRecord), .max_sections = 1024, .max_records = ACTION_MAX, .groups = groups, .group_count = MOD_COUNT(groups),
    .finish = finish, .client_key = "title", .help = "Something that happens in the game",
};
