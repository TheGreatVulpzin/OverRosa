/* The actions of the mods. See actions.h. */
#include "actions.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "action_records.h"
#include "attachments.h"
#include "blast_glass.h"
#include "bullets.h"
#include "collide.h"
#include "combat.h"
#include "effect_mods.h"
#include "entity_states.h"
#include "events.h"
#include "humans.h"
#include "input_records.h"
#include "intersect.h"
#include "item_mods.h"
#include "item_containers.h"
#include "item_mounts.h"
#include "item_parts.h"
#include "items.h"
#include "logic.h"
#include "map_places.h"
#include "mission_mods.h"
#include "mod_files.h"
#include "object_types.h"
#include "objects.h"
#include "prop_mods.h"
#include "props.h"
#include "random.h"
#include "sky_mods.h"
#include "spawn_points.h"
#include "sr_os.h"
#include "sr_runtime.h"
#include "sr_server.h"
#include "statuses.h"
#include "vectors.h"
#include "vehicle_mods.h"
#include "wire.h"

#define NOT_SET (-1)
#define NONE (-2) /* the name is "none": the event does nothing, also when the bullet has an action for it */
#define HOUR_ANGLE 0.2617993877991494 /* how far the sun goes in one hour */
#define TASKS_MAX 512
#define COOLDOWNS_MAX 1024
#define WAVES_MAX 128 /* one more blast is everywhere at once */
#define THINGS_MAX (SR_HUMAN_CAPACITY + SR_OBJECT_CAPACITY + SR_ITEM_CAPACITY)
#define EFFECT_TARGETS_MAX 16 /* an action on many players shows its effect on the first ones */
#define PLAYERS 256
#define HANDS 2
#define FIRST_POCKET 2
#define END_POCKET 7
#define GAMETYPE_ROUNDS 3
#define GAMETYPE_WORLD 4
#define GAME_STATE_ROUND 2

#define FULL_HEALTH 100
#define REVIVE_HEALTH 10
#define HURT_MIN 3           /* a bleeding human loses 1 or 2 at a time, and that must not stop a bandage */
#define MOVE_LIMIT 0.5f      /* meters from the place where the wait started */
#define SURFACE_GAP 0.0625f  /* a place on a wall moves this far out of it, so a line from it does not start in the wall */
#define PERSON_MASS 75.0f
#define ITEM_REACH 0.5f      /* how near the line of sight a loose item must be */
#define SPAWN_AHEAD 1.0f
#define VEHICLE_ROOM 0.5f    /* the space under a new vehicle and between two of them */
#define PROP_ROOM 0.05f
#define GROUND_REACH 12.0f
#define HEIGHT_MOST 1024.0f
#define ITEM_OVER_GROUND 0.25f

typedef enum ThingKind { THING_PLACE, THING_HUMAN, THING_ITEM, THING_OBJECT, THING_PLAYER } ThingKind;

/* What an action changes. A place is only for an action that needs no thing: a blast, a spawn and a launch. */
typedef struct Thing {
    ThingKind kind;
    int index;
    unsigned life; /* of an item or an object */
    vec3 pos;
} Thing;

typedef struct Context {
    int player, human; /* the user, or -1 */
    Thing self;        /* an item, a prop, or the player with a status. A bullet has none, and then it is THING_PLACE */
    Thing other;       /* THING_PLACE when it hit nothing, or only a wall */
    Thing aimed;       /* the aim of the first run. A repeat stays on it */
    int has_aimed;
    BodyPart part;     /* of other */
    vec3 pos, dir;
    int hit;           /* 1: the place is the one of a hit, and it stays */
    int outlives;      /* 1: self is at its end, and a wait goes on at its last place */
    int priced;        /* 1 + the action that has another price, or 0 */
    int price;
} Context;

/* A record with its names as numbers. A name that leads to nothing is NOT_SET: the host tells about it (host_refs.c). */
typedef struct Action {
    int used;
    char mod[MOD_NAME_SIZE];
    ActionRecord record;
    Condition condition, end_condition;
    int next, fail_action, cancel_action;
    int effect, fail_effect, cancel_effect;
    int item_type, object_type; /* of "entity" */
    int status;
    int cancels; /* bits in the order of cancel_events */
    float speed_limit; /* what its push can give a thing (cut_speed) */
} Action;

typedef struct Task {
    int used, action;
    int repeats;       /* the runs that come, or 0 for a wait */
    int ticks;         /* to the next step. A wait with no time has -1 */
    Context context;
    int health;        /* of the user in the last tick */
    vec3 start;
} Task;

/* A blast on its way out (the key wave_speed). */
typedef struct Wave {
    int used, action;
    Context context;
    vec3 center;
    float front; /* how far it is */
    unsigned char humans[SR_HUMAN_CAPACITY], objects[SR_OBJECT_CAPACITY], items[SR_ITEM_CAPACITY]; /* 1: the front was there */
} Wave;

typedef struct Cooldown {
    int action, player;
    unsigned until;
} Cooldown;

/* What the watch knows about an item. */
typedef struct ItemWatch {
    unsigned life;
    EntityEvents events; /* bits that wait for the end of the tick */
    int human, slot; /* at the last tick */
    int owner;       /* a player or -1 */
    int in_air;      /* 1: it did not touch the ground since it was made or left a hand */
} ItemWatch;

typedef struct ObjectWatch {
    unsigned life;
    int owner;
    int driver; /* the human that had the engine on in the last tick, or -1 */
    int engine; /* 1: it was on */
} ObjectWatch;

static Action actions[ACTION_MAX];
static int action_count;
/* The action of each event of each type. */
static short item_actions[SR_ITEMTYPE_CAPACITY][ENTITY_EVENT_COUNT];
static short prop_actions[CONTENT_NEW_PROP_TYPES][OBJECT_EVENT_COUNT];
static short vehicle_actions[CONTENT_PROP_TYPES_BASE][2]; /* from EVENT_ENGINE_START */
static short bullet_actions[BULLET_CATALOG_PLACES + 1][ENTITY_EVENT_COUNT];
/* The effects that the server shows. The client plays the ones of a shot, a load and a hit by itself, from the events of the game. */
static short item_effects[SR_ITEMTYPE_CAPACITY][ENTITY_EVENT_COUNT];
static short prop_effects[CONTENT_NEW_PROP_TYPES][OBJECT_EVENT_COUNT];
static short vehicle_effects[CONTENT_PROP_TYPES_BASE][2];
static short bullet_effects[BULLET_CATALOG_PLACES + 1][ENTITY_EVENT_COUNT];
static short status_actions[STATUS_MAX + 1][ENTITY_EVENT_COUNT - EVENT_START];
static short status_effects[STATUS_MAX + 1][ENTITY_EVENT_COUNT - EVENT_START];
static int has_engine_events; /* 1: a type of vehicle has an action or an effect for its engine */
static unsigned char keeps_when_empty[SR_ITEMTYPE_CAPACITY];
static unsigned char use_taken[SR_HUMAN_CAPACITY]; /* an action took the press of the use key */
static Task tasks[TASKS_MAX];
static Cooldown cooldowns[COOLDOWNS_MAX];
static Wave waves[WAVES_MAX];
static ItemWatch items[SR_ITEM_CAPACITY];
static ObjectWatch objects[SR_OBJECT_CAPACITY];
static Thing things[THINGS_MAX];
static unsigned now; /* ticks since the start of the program */
static const ActionOutput *output;

static void run(int action, Context *c);

/* ---- the records ---- */

void actions_set_output(const ActionOutput *shows)
{
    output = shows;
}

static int find_action(const ModTable *table, const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    if (ref == NULL || ref[0] == 0)
        return NOT_SET;
    if (mod_name_equal(ref, MOD_NONE))
        return NONE;
    return mod_ref_split(ref, mod, other, name, sizeof other) ? mod_table_find(table, other, name) : NOT_SET;
}

int actions_condition_name(ConditionValue value, const char *mod, const char *name)
{
    return value == CONDITION_STATUS ? status_find(mod, name) : mission_mods_find(mod, name);
}

static int read_cancels(const char *words)
{
    char one[MOD_REF_SIZE];
    int bits = 0;

    while (mod_list_next(&words, one, sizeof one))
        bits |= 1 << action_cancel_find(one);
    return bits;
}

static void read_action(Action *a, const ModTable *table, const char *mod, const ActionRecord *r, int unsafe)
{
    a->used = 1;
    memcpy(a->mod, mod, sizeof a->mod);
    a->speed_limit = unsafe ? UNSAFE_SPEED_LIMIT : BODY_SPEED_LIMIT;
    a->record = *r;
    /* The mark of a key gets its mod here, so a client can find the input. A text with no room keeps the marks as they are. */
    if (!input_marks_add_mod(r->message, mod, a->record.message, sizeof a->record.message))
        memcpy(a->record.message, r->message, sizeof a->record.message);
    if (!input_marks_add_mod(r->progress_text, mod, a->record.progress_text, sizeof a->record.progress_text))
        memcpy(a->record.progress_text, r->progress_text, sizeof a->record.progress_text);
    condition_read(r->condition, &a->condition, NULL, 0);
    condition_read(r->end_condition, &a->end_condition, NULL, 0);
    condition_find_names(&a->condition, mod, actions_condition_name);
    condition_find_names(&a->end_condition, mod, actions_condition_name);
    a->status = status_find(mod, r->status);
    a->next = find_action(table, mod, r->next);
    a->fail_action = find_action(table, mod, r->fail_action);
    a->cancel_action = find_action(table, mod, r->cancel_action);
    a->effect = effect_mods_find(mod, r->effect);
    a->fail_effect = effect_mods_find(mod, r->fail_effect);
    a->cancel_effect = effect_mods_find(mod, r->cancel_effect);
    a->item_type = r->entity[0] != 0 ? item_catalog_resolve(item_mods_catalog(), mod, r->entity) : NOT_SET;
    a->object_type = r->entity[0] != 0 && a->item_type < 0 ? object_mods_resolve(mod, r->entity) : NOT_SET;
    a->cancels = read_cancels(r->cancel_events);
}

int actions_find(const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    int i;

    if (ref == NULL || ref[0] == 0 || !mod_ref_split(ref, mod, other, name, sizeof other))
        return NOT_SET;
    for (i = 0; i < action_count; i++)
        if (actions[i].used && mod_name_equal(actions[i].mod, other) && mod_name_equal(actions[i].record.name, name))
            return i;
    return NOT_SET;
}

/* The events that the client plays with no help. */
static int client_plays(EntityEvent event)
{
    return event == EVENT_FIRE || event == EVENT_LOAD || event == EVENT_UNLOAD || (event >= EVENT_HIT && event < EVENT_EXPIRE);
}

/* The rows hold "count" events from "first". */
static void read_events(const ModTable *table, const char *mod, const EntityLook *look, short *action_row, short *effect_row, int first, int count)
{
    int i;

    for (i = 0; i < count; i++) {
        const EntityEvent event = (EntityEvent)(first + i);
        const char *name = entity_event_name(event);

        action_row[i] = (short)find_action(table, mod, entity_look_action(look, name));
        effect_row[i] = (short)(client_plays(event) ? NOT_SET : effect_mods_find(mod, entity_look_event(look, name)));
    }
}

int actions_reload(void)
{
    typedef struct Entry {
        char mod[MOD_NAME_SIZE];
        int unsafe;
        ActionRecord record;
    } Entry;
    static char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    ModTable table = {0};
    size_t length;
    const char *text = mod_files_records(&length);
    int i;

    memset(actions, 0, sizeof actions);
    memset(tasks, 0, sizeof tasks);
    memset(waves, 0, sizeof waves);
    blast_glass_clear();
    memset(cooldowns, 0, sizeof cooldowns);
    memset(keeps_when_empty, 0, sizeof keeps_when_empty);
    memset(use_taken, 0, sizeof use_taken);
    /* All bytes at 0xff is NOT_SET. */
    memset(item_actions, 0xff, sizeof item_actions);
    memset(prop_actions, 0xff, sizeof prop_actions);
    memset(prop_effects, 0xff, sizeof prop_effects);
    memset(vehicle_actions, 0xff, sizeof vehicle_actions);
    memset(vehicle_effects, 0xff, sizeof vehicle_effects);
    memset(bullet_actions, 0xff, sizeof bullet_actions);
    memset(item_effects, 0xff, sizeof item_effects);
    memset(bullet_effects, 0xff, sizeof bullet_effects);
    memset(status_actions, 0xff, sizeof status_actions);
    memset(status_effects, 0xff, sizeof status_effects);
    statuses_clear();
    action_count = 0;
    table.type = &mod_type_action;
    table.entry_size = sizeof(Entry);
    table.record_at = offsetof(Entry, record);
    table.unsafe_at = offsetof(Entry, unsafe);
    table.issues = issues;
    table.entries = calloc((size_t)mod_type_places(&mod_type_action), sizeof(Entry));
    if (table.entries == NULL)
        return 0;
    mod_table_read(&table, text, length);
    for (i = 0; i < table.count; i++) {
        const Entry *entry = (const Entry *)table.entries + i;

        if (entry->mod[0] != 0)
            read_action(&actions[i], &table, entry->mod, &entry->record, entry->unsafe);
    }
    action_count = table.count;
    for (i = 0; i < SR_ITEMTYPE_CAPACITY; i++) {
        const ItemCatalogEntry *entry = item_mods_entry(i);

        if (entry == NULL)
            continue;
        read_events(&table, entry->mod, &entry->record.look, item_actions[i], item_effects[i], 0, ENTITY_EVENT_COUNT);
        keeps_when_empty[i] = (unsigned char)entry->record.keep_when_empty;
    }
    for (i = 0; i < BULLET_CATALOG_PLACES; i++) {
        const BulletCatalogEntry *entry = &item_mods_bullets()->entries[i];

        if (entry->mod[0] != 0)
            read_events(&table, entry->mod, &entry->record.look, bullet_actions[i], bullet_effects[i], 0, ENTITY_EVENT_COUNT);
    }
    for (i = 0; i < CONTENT_NEW_PROP_TYPES; i++) {
        const PropCatalogEntry *entry = &prop_mods_catalog()->entries[i];

        if (entry->mod[0] != 0)
            read_events(&table, entry->mod, &entry->record.look, prop_actions[i], prop_effects[i], 0, OBJECT_EVENT_COUNT);
    }
    has_engine_events = 0;
    for (i = 0; i < CONTENT_PROP_TYPES_BASE; i++) {
        const VehicleCatalogEntry *entry = vehicle_mods_entry(i);

        if (entry == NULL || entry->record.look.event_count == 0)
            continue;
        read_events(&table, entry->mod, &entry->record.look, vehicle_actions[i], vehicle_effects[i], EVENT_ENGINE_START, 2);
        has_engine_events = 1;
    }
    for (i = 0; i <= STATUS_MAX; i++) {
        const StatusCatalogEntry *entry = status_entry(i);

        if (entry != NULL)
            read_events(&table, entry->mod, &entry->record.look, status_actions[i], status_effects[i], EVENT_START, ENTITY_EVENT_COUNT - EVENT_START);
    }
    free(table.entries);
    actions_level_changed();
    return action_count;
}

void actions_level_changed(void)
{
    int i;

    for (i = 0; i < action_count && map_places_ready() && sr_server; i++) {
        const Action *a = &actions[i];
        MapPlaceList list = {0};

        if (!a->used || a->record.location[0] == 0)
            continue;
        if (map_places_find(&list, a->mod, a->record.location) == 0)
            map_places_warn(a->mod, a->record.name, a->record.kind == ACTION_TELEPORT ? "destination" : "location", a->record.location, "the action fails");
        map_places_free(&list);
    }
}

/* ---- the things ---- */

static int item_alive(int item, unsigned life)
{
    return (unsigned)item < SR_ITEM_CAPACITY && sr_items[item].active != 0 && items[item].life == life;
}

static int human_alive(int human)
{
    return (unsigned)human < SR_HUMAN_CAPACITY && sr_humans[human].active != 0;
}

static int thing_alive(const Thing *t)
{
    switch (t->kind) {
    case THING_HUMAN: return human_alive(t->index);
    case THING_ITEM: return item_alive(t->index, t->life);
    case THING_OBJECT:
        return (unsigned)t->index < SR_OBJECT_CAPACITY && sr_objects[t->index].active != 0 && objects[t->index].life == t->life;
    case THING_PLAYER: return (unsigned)t->index < PLAYERS && sr_players[t->index].active != 0;
    default: return 1;
    }
}

static Thing place_thing(const vec3 *pos)
{
    Thing t = {THING_PLACE, -1, 0, *pos};

    return t;
}

static Thing human_thing(int human)
{
    Thing t = {THING_HUMAN, human, 0, sr_humans[human].pos};

    return t;
}

static Thing item_thing(int item)
{
    Thing t = {THING_ITEM, item, items[item].life, sr_items[item].pos};

    return t;
}

static Thing object_thing(int object)
{
    Thing t = {THING_OBJECT, object, objects[object].life, sr_objects[object].pos};

    return t;
}

/* A player with no body. */
static Thing player_thing(int player)
{
    Thing t = {THING_PLAYER, player, 0, {0.0f, 0.0f, 0.0f}};

    return t;
}

/* The thing of a context itself, and not a place. */
static int has_self(const Context *c)
{
    return c->self.kind != THING_PLACE && thing_alive(&c->self);
}

/* The item of a context, or -1. */
static int self_item(const Context *c)
{
    return c->self.kind == THING_ITEM && thing_alive(&c->self) ? c->self.index : -1;
}

/* The player of a thing, or -1. */
static int thing_player(const Thing *t)
{
    if (t->kind == THING_PLAYER)
        return t->index;
    return t->kind == THING_HUMAN ? sr_humans[t->index].player_id : -1;
}

static int player_human(int player)
{
    const int human = (unsigned)player < PLAYERS && sr_players[player].active != 0 ? sr_players[player].human_id : -1;

    return human_alive(human) ? human : -1;
}

/* The line of sight of a human. */
static void look_of(int human, vec3 *from, vec3 *dir)
{
    const Bone *head = &sr_humans[human].bones[2];

    *from = head->pos;
    negvector(dir, &head->rot[2]);
}

/* The hand that the keys of the human use. */
static int active_hand(const Human *hu)
{
    return (hu->input_buttons & 0x10) != 0;
}

/* Take an item and all that is in it out of the world. */
static void delete_whole(int item)
{
    int stored;

    while ((stored = item_contents_last(item)) != -1) {
        delete_whole(stored);
        if (item_contents_last(item) == stored)
            break;
    }
    while (sr_items[item].num_children > 0) {
        const int count = sr_items[item].num_children;

        deleteitem(sr_items[item].children[count - 1]);
        if (sr_items[item].num_children >= count)
            break;
    }
    deleteitem(item);
}

/* ---- the conditions ---- */

typedef struct Asked {
    const Context *context;
    const Thing *target;
} Asked;

/* Where a thing is now. */
static vec3 thing_place(const Thing *t)
{
    switch (t->kind) {
    case THING_HUMAN: return sr_humans[t->index].pos;
    case THING_ITEM: return sr_items[t->index].pos;
    case THING_OBJECT: return sr_objects[t->index].pos;
    default: return t->pos;
    }
}

static int human_value(const Human *hu, ConditionValue value, double *out)
{
    const InventorySlot *hand = &hu->inventory[active_hand(hu)];

    switch (value) {
    case CONDITION_ON_FOOT: *out = hu->vehicle_id == -1; return 1;
    case CONDITION_IN_VEHICLE: *out = hu->vehicle_id != -1; return 1;
    case CONDITION_DRIVER: *out = hu->vehicle_id != -1 && hu->vehicle_seat == 0; return 1;
    case CONDITION_BLEEDING: *out = hu->bleeding != 0; return 1;
    case CONDITION_DEAD: *out = hu->health < 1; return 1;
    case CONDITION_FULL_HEALTH: *out = hu->health >= FULL_HEALTH; return 1;
    case CONDITION_HEALTH: *out = hu->health < 0 ? 0 : hu->health; return 1;
    case CONDITION_AMMO: *out = hand->count > 0 ? sr_items[hand->items[0]].ammo : 0; return 1;
    case CONDITION_SPEED: *out = vectorlength(&hu->vel); return 1;
    default: return 0;
    }
}

int actions_human_value(int human, ConditionValue value, double *out)
{
    return human_value(&sr_humans[human], value, out);
}

int actions_game_value(ConditionValue value, double *out)
{
    const int is_world = sr_game.gametype == GAMETYPE_WORLD;

    if (value == CONDITION_ROUND_TIME && sr_game.state == GAME_STATE_ROUND && !is_world) {
        *out = sr_game.timer;
        return 1;
    }
    if (value == CONDITION_HOUR && is_world) {
        *out = condition_hour(g_game_world.clock);
        return 1;
    }
    if (value == CONDITION_NIGHT) {
        /* The sun is straight up at noon in the World mode. In the other modes it stays at the angle of the round. */
        *out = condition_is_night(sky_height(is_world ? (condition_hour(g_game_world.clock) - 12.0) * HOUR_ANGLE : sr_game.start_angle_a));
        return 1;
    }
    return 0;
}

static int object_value(const Object *o, ConditionValue value, double *out)
{
    switch (value) {
    case CONDITION_DEAD: *out = o->health < 1; return 1;
    case CONDITION_FULL_HEALTH: *out = prop_is(o->type) ? prop_is_whole((int)(o - sr_objects)) : o->health >= FULL_HEALTH; return 1;
    case CONDITION_HEALTH: *out = o->health < 0 ? 0 : o->health; return 1;
    case CONDITION_SPEED: *out = vectorlength(&o->vel); return 1;
    default: return 0;
    }
}

static int item_value(int item, ConditionValue value, double *out)
{
    switch (value) {
    case CONDITION_AMMO: *out = sr_items[item].ammo; return 1;
    case CONDITION_SPEED: *out = vectorlength(&sr_items[item].vel); return 1;
    case CONDITION_EMPTY: *out = item_is_empty(item); return 1;
    case CONDITION_FULL: *out = item_is_full(item); return 1;
    case CONDITION_MASS: *out = item_whole_mass(item); return 1;
    default: return 0;
    }
}

static int thing_value(const Thing *t, ConditionValue value, int number, double *out)
{
    const int player = thing_player(t);

    if (!thing_alive(t))
        return 0;
    if (value == CONDITION_ROUND_TIME || value == CONDITION_HOUR || value == CONDITION_NIGHT)
        return actions_game_value(value, out);
    if (value == CONDITION_COMBAT || value == CONDITION_SPECTATOR) {
        const int human = t->kind == THING_HUMAN ? t->index : player != -1 ? player_human(player) : -1;

        *out = value == CONDITION_COMBAT ? combat_level(human) : human == -1 || sr_humans[human].health < 1;
        return player != -1 || t->kind == THING_HUMAN;
    }
    if (value == CONDITION_HEIGHT) {
        const vec3 pos = thing_place(t);

        *out = height_over_level(&pos, HEIGHT_MOST);
        return t->kind != THING_PLAYER;
    }
    if (value == CONDITION_STATE) {
        *out = (t->kind == THING_ITEM || t->kind == THING_OBJECT) && entity_state_is(t->kind == THING_ITEM ? STATES_ITEM : STATES_OBJECT, t->index, number);
        return t->kind == THING_ITEM || t->kind == THING_OBJECT;
    }
    if (value == CONDITION_STATUS) {
        *out = t->kind == THING_HUMAN && human_has_status(t->index, number);
        return t->kind == THING_HUMAN;
    }
    if (value == CONDITION_MISSION_ACTIVE || value == CONDITION_MISSION_COMPLETE) {
        *out = player != -1 && (value == CONDITION_MISSION_ACTIVE ? mission_mods_active(number, player) : mission_mods_completed(number, player));
        return player != -1;
    }
    if (value == CONDITION_MONEY && player != -1) {
        *out = sr_players[player].money;
        return 1;
    }
    switch (t->kind) {
    case THING_HUMAN: return human_value(&sr_humans[t->index], value, out);
    case THING_OBJECT: return object_value(&sr_objects[t->index], value, out);
    case THING_ITEM: return item_value(t->index, value, out);
    default: return 0;
    }
}

static int get_value(const void *user, ConditionWho who, ConditionValue value, int number, double *out)
{
    const Asked *asked = user;
    const Context *c = asked->context;
    Thing t;

    switch (who) {
    case CONDITION_USER:
        if (human_alive(c->human))
            t = human_thing(c->human);
        else if (c->player != -1)
            t = player_thing(c->player);
        else
            return 0;
        return thing_value(&t, value, number, out);
    case CONDITION_SELF:
        return has_self(c) && thing_value(&c->self, value, number, out);
    case CONDITION_OTHER: return thing_value(&c->other, value, number, out);
    default: return asked->target != NULL && thing_value(asked->target, value, number, out);
    }
}

static int is_true(const Condition *condition, const Context *c, const Thing *target)
{
    const Asked asked = {c, target};

    return condition_true(condition, get_value, &asked);
}

int actions_condition_true(const Condition *condition, int human, int self, int other)
{
    Context c = {-1, -1};

    c.human = human_alive(human) ? human : -1;
    c.player = c.human != -1 ? sr_humans[human].player_id : -1;
    c.self = self != -1 ? item_thing(self) : place_thing(&c.pos);
    c.other = other != -1 ? item_thing(other) : place_thing(&c.pos);
    return is_true(condition, &c, NULL);
}

/* A context with only a player, or with nothing for -1. */
static Context player_context(int player)
{
    const int human = player_human(player);
    Context c = {-1, -1};

    if (player >= 0 && player < PLAYERS && sr_players[player].active != 0)
        c.player = player;
    c.human = human;
    c.self = c.other = human != -1 ? human_thing(human) : c.player != -1 ? player_thing(player) : place_thing(&c.pos);
    c.part = PART_COUNT;
    return c;
}

int actions_player_condition(const Condition *condition, int player)
{
    const Context c = player_context(player);

    return is_true(condition, &c, &c.self);
}

/* ---- the targets ---- */

#define BIT(kind) (1u << (kind))
#define ON_MISSIONS \
    (BIT(ACTION_START_MISSION) | BIT(ACTION_COMPLETE_MISSION) | BIT(ACTION_FAIL_MISSION) | BIT(ACTION_CANCEL_MISSION) | BIT(ACTION_COMPLETE_OBJECTIVE) | \
     BIT(ACTION_ADD_MISSION_PROGRESS) | BIT(ACTION_SHOW_OBJECTIVE))
#define ON_PLAYERS (BIT(ACTION_MONEY) | BIT(ACTION_MESSAGE) | ON_MISSIONS) /* a player with no body gets them too */
#define ON_ITEMS (BIT(ACTION_REMOVE) | BIT(ACTION_REFILL))
#define ON_OBJECTS (BIT(ACTION_REMOVE) | BIT(ACTION_DAMAGE))
#define ON_PLACES (BIT(ACTION_BLAST) | BIT(ACTION_SPAWN) | BIT(ACTION_LAUNCH) | BIT(ACTION_WAIT))

static int type_wanted(const Action *a, ThingKind kind, int type)
{
    if (a->record.kind != ACTION_REMOVE || a->record.entity[0] == 0)
        return 1;
    return type == (kind == THING_ITEM ? a->item_type : a->object_type);
}

/* What the user looks at. A wall gives a place. */
static Thing aim_at(const Context *c, float range)
{
    vec3 from, dir, to;
    Thing best;
    float nearest = 1.0f;
    int i, own_car;

    look_of(c->human, &from, &dir);
    scaleaddvectors(&to, &from, &dir, range);
    best = place_thing(&to);
    if (lineintersectlevel(&from.x, &to.x, 1)) {
        nearest = sr_data_intersect.fraction;
        memcpy(&best.pos, sr_data_intersect.pos, sizeof best.pos);
        scaleaddvectors(&best.pos, &best.pos, &dir, -SURFACE_GAP);
    }
    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        if (i != c->human && sr_humans[i].active != 0 && lineintersecthuman(i, &from.x, &to.x, 0.0f) && sr_data_intersect.fraction < nearest) {
            nearest = sr_data_intersect.fraction;
            best = human_thing(i);
        }
    own_car = sr_humans[c->human].vehicle_id;
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        if (i != own_car && sr_objects[i].active != 0 && lineintersectobject(i, &from.x, &to.x, 1) && sr_data_intersect.fraction < nearest) {
            nearest = sr_data_intersect.fraction;
            best = object_thing(i);
        }
    if (best.kind != THING_PLACE)
        return best;
    /* A small item is hard to hit, so the nearest one to the line counts, as when a hand takes it. */
    scaleaddvectors(&to, &from, &dir, range * nearest);
    nearest = ITEM_REACH;
    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active != 0 && sr_items[i].parent_human == -1 && sr_items[i].parent_item == -1) {
            const float distance = pointdistanceline(&from, &to, &sr_items[i].pos);

            if (distance < nearest) {
                nearest = distance;
                best = item_thing(i);
            }
        }
    return best;
}

/* Self: the item, or the place of a hit. */
static Thing self_of(const Context *c)
{
    Thing t = !c->hit && has_self(c) ? c->self : place_thing(&c->pos);

    if (t.kind != THING_PLACE)
        t.pos = c->pos;
    return t;
}

static int add_near(const Action *a, const Context *c, int count)
{
    const unsigned kind = BIT(a->record.kind);
    const float radius = a->record.radius;
    int i;

    if ((kind & (ON_ITEMS)) == 0 || a->record.kind == ACTION_REFILL)
        for (i = 0; i < SR_HUMAN_CAPACITY; i++)
            if (sr_humans[i].active != 0 && vectordistance(&c->pos, &sr_humans[i].pos) <= radius)
                things[count++] = human_thing(i);
    if ((kind & ON_OBJECTS) != 0)
        for (i = 0; i < SR_OBJECT_CAPACITY; i++)
            if (sr_objects[i].active != 0 && vectordistance(&c->pos, &sr_objects[i].pos) <= radius && type_wanted(a, THING_OBJECT, sr_objects[i].type))
                things[count++] = object_thing(i);
    if ((kind & ON_ITEMS) != 0)
        for (i = 0; i < SR_ITEM_CAPACITY; i++)
            if (item_is_loose(&sr_items[i]) && vectordistance(&c->pos, &sr_items[i].pos) <= radius && type_wanted(a, THING_ITEM, sr_items[i].type))
                things[count++] = item_thing(i);
    return count;
}

static int add_owned(const Action *a, const Context *c, int count)
{
    int i;

    for (i = 0; c->player != -1 && i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active != 0 && items[i].owner == c->player && type_wanted(a, THING_ITEM, sr_items[i].type))
            things[count++] = item_thing(i);
    for (i = 0; c->player != -1 && i < SR_OBJECT_CAPACITY; i++)
        if (sr_objects[i].active != 0 && objects[i].owner == c->player && type_wanted(a, THING_OBJECT, sr_objects[i].type))
            things[count++] = object_thing(i);
    return count;
}

/* The players of a team, or all of them. "team" is -1 for all. */
static int add_players(const Action *a, int team, int count)
{
    int i;

    for (i = 0; i < PLAYERS; i++) {
        const Player *p = &sr_players[i];

        if (p->active == 0 || (team != -1 && p->team != team))
            continue;
        if (player_human(i) != -1) {
            things[count++] = human_thing(p->human_id);
        } else if ((BIT(a->record.kind) & ON_PLAYERS) != 0) {
            things[count++] = player_thing(i);
        }
    }
    return count;
}

static int add_player(const Action *a, int player, int human, int count)
{
    if (human_alive(human)) {
        things[count++] = human_thing(human);
    } else if (player != -1 && (BIT(a->record.kind) & ON_PLAYERS) != 0) {
        things[count++] = player_thing(player);
    }
    return count;
}

/* Put the targets of an action in "things". The ones that do not pass the condition go out. Return the count. */
static int find_targets(const Action *a, Context *c)
{
    int owner, count = 0, i, kept = 0;

    switch (a->record.target) {
    case ACTION_TO_USER: count = add_player(a, c->player, c->human, 0); break;
    case ACTION_TO_SELF: things[count++] = self_of(c); break;
    case ACTION_TO_OTHER: things[count++] = c->other; break;
    case ACTION_TO_AIM:
        if (c->has_aimed)
            things[count++] = c->aimed;
        else if (human_alive(c->human))
            things[count++] = aim_at(c, a->record.range);
        break;
    case ACTION_TO_OWNER:
        owner = !has_self(c) || c->self.kind == THING_HUMAN ? c->player : c->self.kind == THING_ITEM ? items[c->self.index].owner : objects[c->self.index].owner;
        count = add_player(a, owner, player_human(owner), 0);
        break;
    case ACTION_TO_OWNED: count = add_owned(a, c, 0); break;
    case ACTION_TO_NEARBY: count = add_near(a, c, 0); break;
    case ACTION_TO_TEAM: count = c->player != -1 ? add_players(a, sr_players[c->player].team, 0) : 0; break;
    default: count = add_players(a, -1, 0); break;
    }
    /* An event with no player, such as a server mission that ends, can still change a mission. */
    if ((BIT(a->record.kind) & ON_MISSIONS) != 0 && a->record.target == ACTION_TO_USER && count == 0 && a->condition.count == 0) {
        things[0] = place_thing(&c->pos);
        return 1;
    }
    for (i = 0; i < count; i++)
        if (thing_alive(&things[i]) && (things[i].kind != THING_PLACE || (BIT(a->record.kind) & ON_PLACES) != 0) && is_true(&a->condition, c, &things[i]))
            things[kept++] = things[i];
    return kept;
}

/* ---- what the actions do ---- */

static int pay(int player, int money)
{
    if (money == 0)
        return 1;
    if (player == -1 || (double)sr_players[player].money + money < 0.0 || (double)sr_players[player].money + money > INT32_MAX)
        return 0;
    sr_players[player].money += money;
    if (sr_game.gametype == GAMETYPE_ROUNDS)
        createevent_updateplayer_finance(player);
    return 1;
}

static int heal(const ActionRecord *r, Human *hu)
{
    const int down = hu->health < 1;
    int changed = 0, health = hu->health;

    if (r->stop_bleeding && hu->bleeding != 0) {
        hu->bleeding = 0;
        changed = 1;
    }
    if (down && !r->revive)
        return changed;
    if (down)
        health = r->amount > 0 ? r->amount : REVIVE_HEALTH;
    else
        health += r->amount;
    if (health > FULL_HEALTH)
        health = FULL_HEALTH;
    if (health <= hu->health)
        return changed;
    hu->health = health;
    return 1;
}

static void push(vec3 *vel, const vec3 *speed, float share, float limit)
{
    const vec3 before = *vel;

    scaleaddvectors(vel, vel, speed, share);
    cut_speed(vel, &before, limit);
}

/* A push of a person changes the speed of the whole body. */
static void push_human(Human *hu, const vec3 *speed, float limit)
{
    int k;

    for (k = 0; k < (int)(sizeof hu->bones / sizeof hu->bones[0]); k++)
        push(&hu->bones[k].vel, speed, 1.0f, limit);
}

/* "whole": the mass does not count. */
static void push_object(Object *o, const vec3 *speed, int whole, float limit)
{
    float mass = 0.0f, share;
    int k;

    for (k = 0; k < o->num_particles; k++)
        mass += sr_particles[o->particles[k]].mass;
    share = !whole && mass > PERSON_MASS ? PERSON_MASS / mass : 1.0f;
    for (k = 0; k < o->num_particles; k++)
        push(&sr_particles[o->particles[k]].vel, speed, share, vehicle_speed_limit(limit));
}

static void push_item(Item *it, const vec3 *speed, float limit)
{
    push(&it->vel, speed, 1.0f, limit);
    it->at_rest = 0;
}

/* "speed" is the push of a hit, or NULL for a blast, which pushes by itself. */
static int hurt_human(const Action *a, const Context *c, int human, int damage, BodyPart part, const vec3 *speed)
{
    const ActionRecord *r = &a->record;
    Human *hu = &sr_humans[human];

    if (hu->player_id != -1 && sr_players[hu->player_id].godmode != 0)
        return 0;
    damage = human_status_damage(hu, damage, part);
    if (damage > 0) {
        hurt_tax(c->player, hu, damage);
        hu->health -= damage;
        combat_hurt(c->player, human, damage, speed != NULL ? COMBAT_MELEE : COMBAT_BLAST);
        if ((os_rand() & 0x3ff) < r->bleed_chance * 1024.0)
            hu->bleeding = 1;
        if (whole_points(damage * (double)r->stun) > hu->stun_timer)
            hu->stun_timer = whole_points(damage * (double)r->stun);
    }
    if (speed != NULL && hu->vehicle_id == -1)
        push_human(hu, speed, a->speed_limit);
    return damage > 0 || (speed != NULL && vectorlength(speed) > 0.0f);
}

/* Make a human limp for a share of the time. Return 1 when it does something. */
static int limp_human(int human, int ticks, float share)
{
    const Human *hu = &sr_humans[human];

    ticks = whole_points(ticks * (double)share + 0.5);
    if (ticks < 1 || hu->health < 1 || hu->vehicle_id != -1 || (hu->player_id != -1 && sr_players[hu->player_id].godmode != 0))
        return 0;
    human_ragdoll(human, ticks);
    return 1;
}

static int part_damage(const ActionRecord *r, BodyPart part)
{
    const int parts[PART_COUNT] = {r->damage_head, r->damage_torso, r->damage_arm, r->damage_leg, r->damage_vehicle};

    return whole_points(part < PART_COUNT && parts[part] != ACTION_DAMAGE_NOT_SET ? parts[part] : r->damage);
}

static int damage(const Action *a, const Context *c, const Thing *t)
{
    const ActionRecord *r = &a->record;
    const int is_other = t->kind == c->other.kind && t->index == c->other.index;
    vec3 way, speed;

    /* The push goes away from the place, and into a body that a bullet hit. */
    if (c->hit && is_other) {
        scalevector(&way, &c->dir, -1.0f);
    } else {
        subtractvectors(&way, &t->pos, &c->pos);
        if (vectorlength(&way) < 0.01f)
            way = c->dir;
        normalizevector(&way, &way);
    }
    scalevector(&speed, &way, r->push);
    if (t->kind == THING_HUMAN) {
        const BodyPart part = is_other && c->hit ? c->part : PART_COUNT;

        const int hurt = hurt_human(a, c, t->index, part_damage(r, part), part, &speed);

        return limp_human(t->index, r->ragdoll_time, 1.0f) || hurt;
    }
    if (t->kind == THING_OBJECT) {
        const int points = part_damage(r, PART_VEHICLE);
        const int before = sr_objects[t->index].health;
        const int own = r->push_vehicle != ACTION_PUSH_NOT_SET && !prop_is(sr_objects[t->index].type);

        prop_set_user(t->index, c->human);
        applydamageobject(t->index, points);
        if (own)
            scalevector(&speed, &way, r->push_vehicle);
        push_object(&sr_objects[t->index], &speed, own, a->speed_limit);
        return sr_objects[t->index].health != before || vectorlength(&speed) > 0.0f;
    }
    return 0;
}

/* The share of the force of a blast at a distance: 1 in the center and 0 at the radius. "falloff" bends the line between them. */
static float blast_force(const ActionRecord *r, float distance)
{
    const float left = 1.0f - distance / r->radius;

    return left <= 0.0f ? 0.0f : r->falloff == 1.0f ? left : powf(left, r->falloff);
}

/* The share at a place. A wall gives 0. */
static float blast_share(const ActionRecord *r, vec3 from, vec3 to)
{
    const float force = blast_force(r, vectordistance(&from, &to));

    return force <= 0.0f || lineintersectlevel(&from.x, &to.x, 1) ? 0.0f : force;
}

/* The speed that a blast gives at a place: away from the center, and "push_up" more straight up. */
static void blast_speed(vec3 *speed, const vec3 *from, const vec3 *to, float push_out, float push_up)
{
    subtractvectors(speed, to, from);
    if (vectorlength(speed) < 0.01f)
        speed->y = 1.0f;
    normalizevector(speed, speed);
    scalevector(speed, speed, push_out);
    speed->y += push_up;
}

/* Each part of the body has its own distance from the blast, so the body turns in the air. */
static void blast_human(Human *hu, const vec3 *from, const ActionRecord *r, float limit)
{
    vec3 speed;
    int k;

    if (hu->vehicle_id != -1 || (hu->player_id != -1 && sr_players[hu->player_id].godmode != 0))
        return;
    for (k = 0; k < (int)(sizeof hu->bones / sizeof hu->bones[0]); k++) {
        const float force = blast_force(r, vectordistance(from, &hu->bones[k].pos));

        if (force <= 0.0f)
            continue;
        blast_speed(&speed, from, &hu->bones[k].pos, r->push * force, r->push_up * force);
        push(&hu->bones[k].vel, &speed, 1.0f, limit);
    }
}

/* A blast pushes on the side of a thing, and a heavy thing has a larger side. So a blast moves a car more than a hit with the same push does. A vehicle
 * with a push of its own gets that speed whole. Each corner has its own distance, so the thing turns. */
static void blast_object(Object *o, const vec3 *from, const ActionRecord *r, float limit)
{
    const int vehicle = !prop_is(o->type);
    float mass = 0.0f, share, push_out = r->push, push_up = r->push_up;
    vec3 speed;
    int k;

    for (k = 0; k < o->num_particles; k++)
        mass += sr_particles[o->particles[k]].mass;
    share = mass > PERSON_MASS ? cbrtf(PERSON_MASS / mass) : 1.0f;
    push_out *= share;
    push_up *= share;
    if (vehicle && r->push_vehicle != ACTION_PUSH_NOT_SET)
        push_out = r->push_vehicle;
    if (vehicle && r->push_up_vehicle != ACTION_PUSH_NOT_SET)
        push_up = r->push_up_vehicle;
    for (k = 0; k < o->num_particles; k++) {
        Particle *p = &sr_particles[o->particles[k]];
        const float force = blast_force(r, vectordistance(from, &p->pos));

        if (force <= 0.0f)
            continue;
        blast_speed(&speed, from, &p->pos, push_out * force, push_up * force);
        push(&p->vel, &speed, 1.0f, vehicle_speed_limit(limit));
    }
}

/* The nearest corner of an object. The center of a long vehicle can be far from a blast at its end. */
static vec3 nearest_corner(const Object *o, const vec3 *from)
{
    vec3 best = o->pos;
    int k;

    for (k = 0; k < o->num_particles; k++)
        if (vectordistance(from, &sr_particles[o->particles[k]].pos) < vectordistance(from, &best))
            best = sr_particles[o->particles[k]].pos;
    return best;
}

/* Say if the front of a wave comes to a thing now. A wave meets each thing one time: a thing that it throws away moves in front of it. */
static int wave_meets(Wave *wave, unsigned char *met, const vec3 *pos)
{
    if (*met || vectordistance(&wave->center, pos) > wave->front)
        return 0;
    *met = 1;
    return 1;
}

/* The things that the front of a wave comes to now. */
static void wave_hit(Wave *wave)
{
    const Action *a = &actions[wave->action];
    const ActionRecord *r = &a->record;
    const Context *c = &wave->context;
    const vec3 center = wave->center;
    vec3 speed;
    float share;
    int i;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++) {
        Human *hu = &sr_humans[i];
        float head;

        if (hu->active == 0 || !wave_meets(wave, &wave->humans[i], &hu->bones[1].pos))
            continue;
        share = blast_share(r, center, hu->bones[1].pos);
        head = blast_share(r, center, hu->bones[2].pos);
        if (head > share)
            share = head;
        if (share <= 0.0f)
            continue;
        hurt_human(a, c, i, whole_points(r->damage * (double)share + 0.5), PART_COUNT, NULL);
        limp_human(i, r->ragdoll_time, share);
        blast_human(hu, &center, r, a->speed_limit);
    }
    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        Object *o = &sr_objects[i];
        vec3 corner;

        if (o->active == 0 || wave->objects[i])
            continue;
        corner = nearest_corner(o, &center);
        if (!wave_meets(wave, &wave->objects[i], &corner))
            continue;
        share = blast_share(r, center, corner);
        if (share <= 0.0f)
            continue;
        prop_set_user(i, c->human);
        applydamageobject(i, whole_points(part_damage(r, PART_VEHICLE) * (double)share + 0.5));
        blast_object(o, &center, r, a->speed_limit);
    }
    for (i = 0; i < SR_ITEM_CAPACITY; i++) {
        Item *it = &sr_items[i];

        if (!item_is_loose(it) || i == self_item(c) || !wave_meets(wave, &wave->items[i], &it->pos))
            continue;
        share = blast_share(r, center, it->pos);
        if (share <= 0.0f)
            continue;
        blast_speed(&speed, &center, &it->pos, r->push * share, r->push_up * share);
        push_item(it, &speed, a->speed_limit);
    }
}

/* Move the front of a wave for one tick. A blast with no wave_speed is over in the first one. */
static void wave_tick(Wave *wave)
{
    const ActionRecord *r = &actions[wave->action].record;

    wave->front = r->wave_speed > 0.0f ? wave->front + r->wave_speed : r->radius;
    wave_hit(wave);
    if (wave->front >= r->radius)
        wave->used = 0;
}

static void blast(const Action *a, const Context *c, const Thing *t)
{
    static Wave instant; /* no event of a thing runs inside a blast, so there is one at a time */
    Wave *wave = &instant;
    int i;

    for (i = 0; i < WAVES_MAX && a->record.wave_speed > 0.0f; i++)
        if (!waves[i].used) {
            wave = &waves[i];
            break;
        }
    memset(wave, 0, sizeof *wave);
    wave->used = 1;
    wave->action = (int)(a - actions);
    wave->context = *c;
    wave->center = t->pos;
    /* A thing on the ground has its center almost in the ground. */
    wave->center.y += SURFACE_GAP;
    if (wave == &instant)
        wave->front = a->record.radius;
    blast_glass_start(&wave->center, a->record.glass_range == ACTION_GLASS_NOT_SET ? a->record.radius : a->record.glass_range, a->record.wave_speed);
    wave_tick(wave);
}

/* The place in the inventory for an item of a type: the hand that the keys use, the other hand, and then the pockets. -1 with no room. */
static int free_slot(const Human *hu, int type)
{
    const int hand = active_hand(hu), gun = sr_itemtypes[type].is_gun != 0;
    int slot;

    if (hu->inventory[hand].count < 1)
        return hand;
    if (hu->inventory[hand ^ 1].count < 1)
        return hand ^ 1;
    if (!item_fits_pocket(type))
        return -1;
    for (slot = FIRST_POCKET; slot < END_POCKET; slot++)
        if ((slot == FIRST_POCKET) == gun && hu->inventory[slot].count < 2)
            return slot;
    return -1;
}

static int new_item(int type, const vec3 *pos, const vec3 *vel, const vec3 rot[3], int owner)
{
    const int item = (int)createitem(type, pos, vel, rot);

    if (item != -1)
        items[item].owner = owner;
    return item;
}

static int give(const Action *a, const Thing *t)
{
    Human *hu = &sr_humans[t->index];
    vec3 rot[3];
    int i;

    if (t->kind != THING_HUMAN || a->item_type < 0)
        return 0;
    resetorientation(rot);
    for (i = 0; i < a->record.count; i++) {
        const int slot = free_slot(hu, a->item_type);
        const int item = slot != -1 ? new_item(a->item_type, &hu->pos, NULL, rot, hu->player_id) : -1;

        if (item == -1)
            break;
        linkitem((uint32_t)item, UINT32_MAX, t->index, slot);
    }
    return i > 0;
}

/* Take "count" items of a type from a human, or none of them. */
static int take(const Action *a, const Thing *t)
{
    const Human *hu = &sr_humans[t->index];
    int found[8 * 8], count = 0, slot, k;

    if (t->kind != THING_HUMAN || a->item_type < 0)
        return 0;
    for (slot = 0; slot < 8; slot++)
        for (k = 0; k < hu->inventory[slot].count && k < 8; k++)
            if (sr_items[hu->inventory[slot].items[k]].type == a->item_type)
                found[count++] = hu->inventory[slot].items[k];
    if (count < a->record.count)
        return 0;
    for (k = 0; k < a->record.count; k++)
        delete_whole(found[k]);
    return 1;
}

/* A frame with its back opposite to a direction. A new thing looks along the direction. */
static void frame_along(vec3 rot[3], const vec3 *dir)
{
    const vec3 up = {0.0f, 1.0f, 0.0f}, side = {1.0f, 0.0f, 0.0f};

    negvector(&rot[2], dir);
    normalizevector(&rot[2], &rot[2]);
    crossproduct(&rot[0], &rot[2], fabs(rot[2].y) < 0.99 ? &up : &side);
    normalizevector(&rot[0], &rot[0]);
    crossproduct(&rot[1], &rot[0], &rot[2]);
    normalizevector(&rot[1], &rot[1]);
}

/* Say if a target stands for the hands of the user: the user, or the item that the user holds. Then a new thing comes in front of the eyes. */
static int from_user(const Context *c, const Thing *t)
{
    return !c->hit && human_alive(c->human) &&
           ((t->kind == THING_HUMAN && t->index == c->human) || (t->kind == THING_ITEM && sr_items[t->index].parent_human == c->human));
}

float actions_object_height(int type)
{
    const ObjectType *t = &sr_objecttypes[type];
    float low = 0.0f;
    int i;

    for (i = 0; i < t->num_particles; i++)
        if (t->particles[i].pos.y < low)
            low = t->particles[i].pos.y;
    /* A fixed prop stands on the ground, and it can touch a wall or another thing. */
    return prop_is_static(type) ? -low : prop_is(type) ? PROP_ROOM - low : VEHICLE_ROOM - low;
}

int actions_object_place(int type, const vec3 *at, vec3 *out)
{
    const ObjectType *t = &sr_objecttypes[type];
    vec3 to = *at;
    int i;

    to.y -= GROUND_REACH;
    if (!lineintersectlevel((float *)&at->x, &to.x, 1))
        return 0;
    memcpy(out, sr_data_intersect.pos, sizeof *out);
    out->y += actions_object_height(type);
    if (prop_is_static(type))
        return 1;
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        if (sr_objects[i].active != 0 && vectordistance(out, &sr_objects[i].pos) < t->radius + sr_objecttypes[sr_objects[i].type].radius)
            return 0;
    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        if (sr_humans[i].active != 0 && vectordistance(out, &sr_humans[i].pos) < t->radius)
            return 0;
    /* A wall in one of the four directions is too near. */
    for (i = 0; i < 4; i++) {
        vec3 end = *out;

        end.x += i == 0 ? t->radius : i == 1 ? -t->radius : 0.0f;
        end.z += i == 2 ? t->radius : i == 3 ? -t->radius : 0.0f;
        if (lineintersectlevel(&out->x, &end.x, 1))
            return 0;
    }
    return 1;
}

/* Make a thing at a free one of the places of a list of names. Return its index, or -1. */
static int make_at(int item_type, int object_type, int owner, const char *mod, const char *location)
{
    const vec3 up = {0.0f, 1.0f, 0.0f}, still = {0.0f, 0.0f, 0.0f};
    const int vehicle = object_type >= 0;
    vec3 pos, rot[3];
    float heading;
    int made;

    if ((item_type < 0 && !vehicle) || !spawn_place_of(mod, location, vehicle ? object_type : SPAWN_ITEM, &pos, &heading))
        return -1;
    resetorientation(rot);
    rotateorientation(rot, &up, heading);
    if (!vehicle) {
        pos.y += ITEM_OVER_GROUND;
        return new_item(item_type, &pos, &still, rot, owner);
    }
    made = createobject(object_type, &pos, &still, rot, 0);
    if (made != -1)
        objects[made].owner = owner;
    return made;
}

/* Make one thing of an action: a spawn, or a launch with a speed. Return its index, or -1. */
static int make_thing(const Action *a, const Context *c, const Thing *t)
{
    const ActionRecord *r = &a->record;
    const int launch = r->kind == ACTION_LAUNCH, vehicle = a->object_type >= 0;
    const int owner = c->player;
    vec3 from = t->pos, dir = c->dir, at, vel = {0.0f, 0.0f, 0.0f}, rot[3];
    float ahead = vehicle ? sr_objecttypes[a->object_type].radius + SPAWN_AHEAD : launch || c->hit ? SURFACE_GAP * 2.0f : SPAWN_AHEAD;
    int made;

    if (a->item_type < 0 && !vehicle)
        return -1;
    if (r->location[0] != 0)
        return make_at(a->item_type, a->object_type, owner, a->mod, r->location);
    if (from_user(c, t)) {
        look_of(c->human, &from, &dir);
        vel = sr_humans[c->human].vel;
        if (!vehicle)
            ahead = SPAWN_AHEAD * 0.5f;
    }
    if (vehicle && !launch) {
        dir.y = 0.0f;
        if (vectorlength(&dir) < 0.01f)
            dir.z = -1.0f;
    }
    normalizevector(&dir, &dir);
    scaleaddvectors(&at, &from, &dir, ahead);
    if (lineintersectlevel(&from.x, &at.x, 1)) {
        if (vehicle)
            return -1;
        memcpy(&at, sr_data_intersect.pos, sizeof at);
        scaleaddvectors(&at, &at, &dir, -SURFACE_GAP);
    }
    if (vehicle && !launch && !actions_object_place(a->object_type, &at, &at))
        return -1;
    if (launch) {
        const vec3 from_speed = vel;
        vec3 other_way;

        if (r->spread > 0.0f) {
            getrandomvector3d(&other_way.x, r->spread, 0.0f);
            addvectors(&dir, &dir, &other_way);
        }
        scaleaddvectors(&vel, &vel, &dir, r->speed);
        cut_speed(&vel, &from_speed, vehicle ? VEHICLE_SPEED_LIMIT : UNSAFE_SPEED_LIMIT);
    } else {
        vel.x = vel.y = vel.z = 0.0f;
    }
    frame_along(rot, &dir);
    if (vehicle) {
        made = createobject(a->object_type, &at, &vel, rot, 0);
        if (made != -1)
            objects[made].owner = owner;
    } else {
        made = new_item(a->item_type, &at, &vel, rot, owner);
    }
    return made;
}

static int make_things(const Action *a, const Context *c, const Thing *t)
{
    int i, made = 0;

    for (i = 0; i < a->record.count; i++)
        made += make_thing(a, c, t) != -1;
    return made > 0;
}

static int remove_thing(const Action *a, const Thing *t)
{
    if (t->kind == THING_ITEM && type_wanted(a, THING_ITEM, sr_items[t->index].type)) {
        delete_whole(t->index);
        return 1;
    }
    if (t->kind == THING_OBJECT && type_wanted(a, THING_OBJECT, sr_objects[t->index].type)) {
        sr_objects[t->index].time_to_live = 0;
        return 1;
    }
    return 0;
}

int item_most_uses(int type)
{
    const GunRules *rules = gun_rules(type);

    if (item_is_money(type))
        return item_money_most(type);
    return sr_itemtypes[type].is_gun != 0 ? (rules->ammo_source == GUN_AMMO_INTERNAL ? rules->capacity : 0) : sr_itemtypes[type].ammo;
}

static int refill_item(const ActionRecord *r, int item)
{
    Item *it = &sr_items[item];
    const int most = item_most_uses(it->type), had = it->ammo;

    if (had >= most)
        return 0;
    it->ammo = r->amount == 0 || r->amount > most - had ? most : had + r->amount;
    return 1;
}

/* A player gets the refill in the hands. The item that gives it does not count. */
static int refill(const ActionRecord *r, const Context *c, const Thing *t)
{
    int slot, changed = 0;

    if (t->kind == THING_ITEM)
        return refill_item(r, t->index);
    for (slot = 0; t->kind == THING_HUMAN && slot < HANDS; slot++) {
        const InventorySlot *hand = &sr_humans[t->index].inventory[slot];

        if (hand->count > 0 && hand->items[0] != self_item(c))
            changed |= refill_item(r, hand->items[0]);
    }
    return changed;
}

/* Put self, or a new item, on a mount. A player has the thing with the mount in the hands. */
static int attach(const Action *a, const Context *c, const Thing *t)
{
    const int self = self_item(c);
    const int type = a->item_type >= 0 ? a->item_type : self != -1 ? sr_items[self].type : -1;
    int slot, mount, piece;

    if (type == -1)
        return 0;
    if (t->kind == THING_HUMAN) {
        for (slot = 0; slot < HANDS; slot++) {
            const InventorySlot *hand = &sr_humans[t->index].inventory[slot];
            const Thing held = {THING_ITEM, hand->count > 0 ? hand->items[0] : -1};

            if (held.index != -1 && (a->item_type >= 0 || held.index != self) && attach(a, c, &held))
                return 1;
        }
        return 0;
    }
    if (t->kind != THING_ITEM || (a->item_type < 0 && t->index == self))
        return 0;
    mount = item_mount_find(sr_items[t->index].type, a->record.mount);
    if (mount == -1 || !item_mount_takes(sr_items[t->index].type, type, mount))
        return 0;
    if (a->item_type < 0)
        return item_attach(t->index, self, mount);
    piece = new_item(type, &sr_items[t->index].pos, NULL, sr_items[t->index].rot, items[t->index].owner);
    if (piece != -1 && !item_attach(t->index, piece, mount)) {
        delete_whole(piece);
        piece = -1;
    }
    return piece != -1;
}

/* The item on a mount goes to an empty hand of the holder, or to the ground. */
static int detach(const Action *a, const Thing *t)
{
    const Item *it;
    int slot, hand = -1;

    if (t->kind == THING_HUMAN) {
        for (slot = 0; slot < HANDS; slot++) {
            const InventorySlot *held = &sr_humans[t->index].inventory[slot];
            const Thing item = {THING_ITEM, held->count > 0 ? held->items[0] : -1};

            if (item.index != -1 && detach(a, &item))
                return 1;
        }
        return 0;
    }
    if (t->kind != THING_ITEM)
        return 0;
    it = &sr_items[t->index];
    for (slot = 0; it->parent_human != -1 && hand == -1 && slot < HANDS; slot++)
        if (sr_humans[it->parent_human].inventory[slot].count == 0)
            hand = slot;
    return item_detach(t->index, item_mount_find(it->type, a->record.mount), hand != -1 ? it->parent_human : -1, hand != -1 ? hand : 0);
}

/* Open or lock a door or a container, or close or unlock it. A player has the container in the hands. */
static int change_container(const ActionRecord *r, const Thing *t, int human)
{
    int slot, now_on, changed = 0;

    if (t->kind == THING_HUMAN) {
        for (slot = 0; slot < HANDS; slot++) {
            const InventorySlot *hand = &sr_humans[t->index].inventory[slot];
            const Thing held = {THING_ITEM, hand->count > 0 ? hand->items[0] : -1};

            if (held.index != -1)
                changed |= change_container(r, &held, human);
        }
        return changed;
    }
    if (t->kind == THING_OBJECT) {
        now_on = r->kind == ACTION_OPEN ? prop_is_open(t->index) : prop_is_locked(t->index);
        now_on = r->value == ACTION_TOGGLE ? !now_on : r->value == ACTION_ON;
        return r->kind == ACTION_OPEN ? prop_open(t->index, now_on, human) : prop_lock(t->index, now_on);
    }
    if (t->kind != THING_ITEM)
        return 0;
    now_on = r->kind == ACTION_OPEN ? item_container_is_open(&sr_items[t->index]) : item_container_is_locked(t->index);
    now_on = r->value == ACTION_TOGGLE ? !now_on : r->value == ACTION_ON;
    return r->kind == ACTION_OPEN ? item_container_open(t->index, now_on) : item_container_lock(t->index, now_on);
}

/* A player changes the things in the hands. */
static int set_state(const ActionRecord *r, const Thing *t)
{
    const int number = entity_state_number(r->state);
    int slot, changed = 0;

    switch (t->kind) {
    case THING_HUMAN:
        for (slot = 0; slot < HANDS; slot++) {
            const InventorySlot *hand = &sr_humans[t->index].inventory[slot];

            /* An item for two hands is in both of them. */
            if (hand->count > 0 && (slot == 0 || sr_humans[t->index].inventory[0].count == 0 || hand->items[0] != sr_humans[t->index].inventory[0].items[0]))
                changed |= entity_state_set(STATES_ITEM, hand->items[0], number, r->value);
        }
        return changed;
    case THING_ITEM: return entity_state_set(STATES_ITEM, t->index, number, r->value);
    case THING_OBJECT: return entity_state_set(STATES_OBJECT, t->index, number, r->value);
    default: return 0;
    }
}

/* Move a human on foot to a free one of the places, with what it carries. It stands still there. */
static int teleport(const Action *a, const Thing *t)
{
    Human *hu = &sr_humans[t->index];
    vec3 to, way;
    float heading;
    int i, k;

    if (t->kind != THING_HUMAN || hu->vehicle_id != -1 || !spawn_place_of(a->mod, a->record.location, SPAWN_HUMAN, &to, &heading))
        return 0;
    to.y += SPAWN_HIP;
    subtractvectors(&way, &to, &hu->bones[0].pos);
    for (i = 0; i < (int)(sizeof hu->bones / sizeof hu->bones[0]); i++) {
        Bone *b = &hu->bones[i];

        addvectors(&b->pos, &b->pos, &way);
        b->pos_prev = b->pos;
        b->vel.x = b->vel.y = b->vel.z = 0.0f;
    }
    hu->pos = to;
    for (i = 0; i < 8; i++)
        for (k = 0; k < hu->inventory[i].count && k < 8; k++) {
            Item *it = &sr_items[hu->inventory[i].items[k]];

            addvectors(&it->pos, &it->pos, &way);
            it->pos_prev = it->pos;
            it->vel.x = it->vel.y = it->vel.z = 0.0f;
        }
    return 1;
}

/* Do the action to one target. Return 1 when something changed. */
static int apply(const Action *a, const Context *c, const Thing *t)
{
    switch (a->record.kind) {
    case ACTION_HEAL: return t->kind == THING_HUMAN && heal(&a->record, &sr_humans[t->index]);
    case ACTION_DAMAGE: return damage(a, c, t);
    case ACTION_BLAST: blast(a, c, t); return 1;
    case ACTION_GIVE: return give(a, t);
    case ACTION_TAKE: return take(a, t);
    case ACTION_MONEY: return pay(thing_player(t), a->record.amount);
    case ACTION_SPAWN:
    case ACTION_LAUNCH: return make_things(a, c, t);
    case ACTION_REMOVE: return remove_thing(a, t);
    case ACTION_MESSAGE: return thing_player(t) != -1;
    case ACTION_REFILL: return refill(&a->record, c, t);
    case ACTION_ATTACH: return attach(a, c, t);
    case ACTION_DETACH: return detach(a, t);
    case ACTION_OPEN:
    case ACTION_LOCK: return change_container(&a->record, t, c->human);
    case ACTION_SET_STATE: return set_state(&a->record, t);
    case ACTION_ADD_STATUS: return t->kind == THING_HUMAN && human_status_add(t->index, a->status, a->record.duration);
    case ACTION_REMOVE_STATUS: return t->kind == THING_HUMAN && human_status_remove(t->index, a->status);
    case ACTION_TELEPORT: return teleport(a, t);
    case ACTION_START_MISSION: return mission_mods_start(a->mod, a->record.mission, thing_player(t));
    case ACTION_COMPLETE_MISSION: return mission_mods_end(a->mod, a->record.mission, thing_player(t), MISSION_COMPLETE);
    case ACTION_FAIL_MISSION: return mission_mods_end(a->mod, a->record.mission, thing_player(t), MISSION_FAIL);
    case ACTION_CANCEL_MISSION: return mission_mods_end(a->mod, a->record.mission, thing_player(t), MISSION_CANCEL);
    case ACTION_COMPLETE_OBJECTIVE: return mission_mods_complete_objective(a->mod, a->record.mission, a->record.objective, thing_player(t));
    case ACTION_SHOW_OBJECTIVE: return mission_mods_show_objective(a->mod, a->record.mission, a->record.objective, thing_player(t));
    case ACTION_ADD_MISSION_PROGRESS:
        return mission_mods_add(a->mod, a->record.mission, a->record.objective, thing_player(t), a->record.amount != 0 ? a->record.amount : 1);
    default: return 1;
    }
}

/* ---- what the players see ---- */

static void show_effect(int effect, const Thing *t, const vec3 *dir)
{
    static const ActionFollow follow[] = {ACTION_AT_PLACE, ACTION_AT_HUMAN, ACTION_AT_ITEM, ACTION_AT_OBJECT, ACTION_AT_PLACE};
    ActionEffect shown = {effect, follow[t->kind], t->index, t->pos, *dir};

    if (output == NULL || output->effect == NULL || effect < 0 || t->kind == THING_PLAYER)
        return;
    /* A thing that the action took away has no index any more. */
    if (!thing_alive(t))
        shown.follow = ACTION_AT_PLACE;
    output->effect(&shown);
}

static void show_message(const Action *a, const Thing *t)
{
    actions_show_message(thing_player(t), a->record.message);
}

static void show_progress(const Task *task, int on)
{
    const ActionRecord *r = &actions[task->action].record;

    if (output != NULL && output->progress != NULL && r->progress_text[0] != 0 && task->context.player != -1)
        output->progress(task->context.player, on ? r->progress_text : NULL, r->time);
}

int actions_show_status(int player, int slot, int status, int ticks)
{
    return output == NULL || output->status == NULL || output->status(player, slot, status, ticks);
}

int actions_show_shop(int player, const WireShop *shop)
{
    return output == NULL || output->shop == NULL || output->shop(player, shop);
}

int actions_show_team(int player, const WireTeam *team)
{
    return output == NULL || output->team == NULL || output->team(player, team);
}

int actions_show_mission(int player, const WireMission *mission)
{
    return output == NULL || output->mission == NULL || output->mission(player, mission);
}

int actions_show_entity_state(int player, const WireEntityState *state)
{
    return output == NULL || output->entity_state == NULL || output->entity_state(player, state);
}

void actions_show_message(int player, const char *text)
{
    if (output != NULL && output->message != NULL && text[0] != 0 && player != -1)
        output->message(player, text);
}

int actions_player_has_records(int player)
{
    return output != NULL && output->has_records != NULL && output->has_records(player);
}

void actions_warn(const char *text)
{
    if (output != NULL && output->warning != NULL)
        output->warning(text);
}

/* ---- the run of an action ---- */

/* Bring the place and the look up to now. A hit keeps its place. */
static void refresh(Context *c)
{
    vec3 from;

    if (c->human != -1 && (!human_alive(c->human) || sr_humans[c->human].player_id != c->player))
        c->human = player_human(c->player);
    if (c->player != -1 && sr_players[c->player].active == 0)
        c->player = -1;
    if (c->hit || !has_self(c))
        return;
    c->pos = c->self.kind == THING_ITEM ? sr_items[c->self.index].pos : c->self.kind == THING_HUMAN ? sr_humans[c->self.index].pos : sr_objects[c->self.index].pos;
    if (c->human != -1 && (c->self.kind == THING_HUMAN || (self_item(c) != -1 && sr_items[c->self.index].parent_human == c->human))) {
        look_of(c->human, &from, &c->dir);
    } else {
        c->dir.x = c->dir.z = 0.0f;
        c->dir.y = 1.0f;
    }
}

static int cooldown_key(const Context *c)
{
    return c->player != -1 ? c->player : PLAYERS + c->human;
}

static int is_cooling(int action, const Context *c)
{
    int i;

    for (i = 0; i < COOLDOWNS_MAX; i++)
        if (cooldowns[i].until > now && cooldowns[i].action == action && cooldowns[i].player == cooldown_key(c))
            return 1;
    return 0;
}

static void start_cooldown(int action, const Context *c, int ticks)
{
    int i, best = 0;

    for (i = 1; i < COOLDOWNS_MAX; i++)
        if (cooldowns[i].until < cooldowns[best].until)
            best = i;
    cooldowns[best].action = action;
    cooldowns[best].player = cooldown_key(c);
    cooldowns[best].until = now + (unsigned)ticks;
}

/* A shop can sell an action for another price. */
static int price_of(int action, const Context *c)
{
    return c->priced == action + 1 ? c->price : actions[action].record.price;
}

/* Say if the user can pay and self has a use. An item with no key "ammo" serves one time. */
static int can_pay(const Action *a, const Context *c)
{
    const ActionRecord *r = &a->record;
    const int item = self_item(c), price = price_of((int)(a - actions), c);

    if (price > 0 && (c->player == -1 || sr_players[c->player].money < price))
        return 0;
    if (!r->consume)
        return 1;
    if (item == -1)
        return 0;
    return sr_items[item].ammo > 0 || (sr_itemtypes[sr_items[item].type].is_gun == 0 && sr_itemtypes[sr_items[item].type].ammo == 0);
}

static void take_price(int action, const Context *c)
{
    const ActionRecord *r = &actions[action].record;
    int item;

    pay(c->player, -price_of(action, c));
    if (r->cooldown > 0)
        start_cooldown(action, c, r->cooldown);
    /* The action itself can take the item away. */
    item = self_item(c);
    if (r->consume && item != -1) {
        Item *it = &sr_items[item];

        if (it->ammo > 0)
            it->ammo--;
        if (it->ammo < 1 && sr_itemtypes[it->type].is_gun == 0 && !keeps_when_empty[it->type])
            delete_whole(item);
    }
}

static Task *new_task(int action, const Context *c)
{
    int i;

    for (i = 0; i < TASKS_MAX; i++)
        if (!tasks[i].used) {
            Task *task = &tasks[i];

            memset(task, 0, sizeof *task);
            task->used = 1;
            task->action = action;
            task->context = *c;
            if (human_alive(c->human)) {
                task->health = sr_humans[c->human].health;
                task->start = sr_humans[c->human].pos;
            }
            return task;
        }
    return NULL;
}

static int same_thing(const Thing *a, const Thing *b)
{
    return a->kind == b->kind && a->index == b->index && a->life == b->life;
}

/* The wait that an item or a prop already has, or NULL. */
static Task *find_wait(int action, const Context *c)
{
    int i;

    for (i = 0; c->self.kind != THING_PLACE && !c->hit && i < TASKS_MAX; i++)
        if (tasks[i].used && tasks[i].repeats == 0 && tasks[i].action == action && same_thing(&tasks[i].context.self, &c->self))
            return &tasks[i];
    return NULL;
}

/* Do the action to its targets one time, with its effect. Return the count of the targets that changed. */
static int run_targets(const Action *a, Context *c, int first)
{
    const int count = find_targets(a, c);
    int i, changed = 0;

    if (first && a->record.target == ACTION_TO_AIM && count > 0) {
        c->aimed = things[0];
        c->has_aimed = 1;
    }
    for (i = 0; i < count; i++) {
        /* A thing of the list can be a part of one that is gone. */
        if (!thing_alive(&things[i]) || !apply(a, c, &things[i]))
            continue;
        if (changed++ < EFFECT_TARGETS_MAX)
            show_effect(a->effect, &things[i], &c->dir);
        if (first)
            show_message(a, &things[i]);
    }
    return changed;
}

typedef enum Result { FAILED, WORKED, LATER } Result;

static Result start_wait(int action, Context *c)
{
    const Action *a = &actions[action];
    const Thing self = self_of(c);
    Task *task;
    Thing user;

    /* The condition can only test the user, self and other: a wait changes nothing. */
    if (!is_true(&a->condition, c, NULL))
        return FAILED;
    if (find_wait(action, c) != NULL)
        return LATER;
    task = new_task(action, c);
    if (task == NULL)
        return FAILED;
    task->ticks = a->record.time > 0 ? a->record.time : -1;
    show_effect(a->effect, &self, &c->dir);
    if (human_alive(c->human)) {
        user = human_thing(c->human);
        show_message(a, &user);
    }
    show_progress(task, 1);
    return LATER;
}

static Result run_one(int action, Context *c)
{
    const Action *a = &actions[action];
    const ActionRecord *r = &a->record;

    if (!can_pay(a, c) || (r->cooldown > 0 && is_cooling(action, c)))
        return FAILED;
    if (r->chance < 1.0f && (os_rand() & 0x7fff) >= r->chance * 32768.0)
        return FAILED;
    if (r->kind == ACTION_WAIT)
        return start_wait(action, c);
    c->has_aimed = 0;
    if (run_targets(a, c, 1) == 0)
        return FAILED;
    take_price(action, c);
    if (r->repeat_count > 1) {
        Task *task = new_task(action, c);

        /* With no room for the rest, the chain goes on. */
        if (task != NULL) {
            task->repeats = r->repeat_count - 1;
            task->ticks = r->repeat_delay;
            return LATER;
        }
    }
    return WORKED;
}

/* Return 1 when the first action worked or waits. */
static int run_chain(int action, Context *c)
{
    int steps, worked = 0;

    for (steps = 0; action >= 0 && steps < ACTION_CHAIN_MAX; steps++) {
        const Action *a = &actions[action];
        Thing self;
        Result result;

        if (!a->used)
            return worked;
        refresh(c);
        self = self_of(c);
        result = run_one(action, c);
        if (steps == 0)
            worked = result != FAILED;
        if (result == LATER)
            return worked;
        if (result == FAILED)
            show_effect(a->fail_effect, &self, &c->dir);
        action = result == WORKED ? a->next : a->fail_action;
    }
    return worked;
}

static void run(int action, Context *c)
{
    run_chain(action, c);
}

/* ---- the waits and the repeats ---- */

static void cancel(Task *task)
{
    const Action *a = &actions[task->action];
    Context c = task->context;
    Thing self;

    show_progress(task, 0);
    task->used = 0;
    refresh(&c);
    self = self_of(&c);
    show_effect(a->cancel_effect, &self, &c.dir);
    run(a->cancel_action, &c);
}

/* Say if something happened to the user that stops the wait. */
static int user_cancels(Task *task, int cancels)
{
    const Context *c = &task->context;
    const Human *hu;
    int lost;

    if ((cancels & (1 << ACTION_CANCEL_DEATH)) != 0 && (!human_alive(c->human) || sr_humans[c->human].health < 1))
        return 1;
    if (!human_alive(c->human))
        return 0;
    hu = &sr_humans[c->human];
    lost = task->health - hu->health;
    task->health = hu->health;
    return ((cancels & (1 << ACTION_CANCEL_HURT)) != 0 && lost >= HURT_MIN) ||
           ((cancels & (1 << ACTION_CANCEL_MOVE)) != 0 && vectordistance(&task->start, &hu->pos) > MOVE_LIMIT);
}

static void wait_tick(Task *task)
{
    const Action *a = &actions[task->action];
    Context *c = &task->context;
    Context after;
    int ended;

    /* The wait ends with the thing. The wait of a bullet or of a destroyed prop has only a place. */
    if (c->outlives && !has_self(c))
        c->hit = 1;
    if (!c->hit && c->self.kind != THING_PLACE && !has_self(c)) {
        show_progress(task, 0);
        task->used = 0;
        return;
    }
    refresh(c);
    if (user_cancels(task, a->cancels)) {
        cancel(task);
        return;
    }
    ended = task->ticks > 0 && --task->ticks == 0;
    if (!ended && a->end_condition.count > 0)
        ended = is_true(&a->end_condition, c, NULL);
    if (!ended)
        return;
    show_progress(task, 0);
    task->used = 0;
    after = *c;
    if (!can_pay(a, &after)) {
        const Thing self = self_of(&after);

        show_effect(a->fail_effect, &self, &after.dir);
        run(a->fail_action, &after);
        return;
    }
    take_price(task->action, &after);
    run(a->next, &after);
}

static void repeat_tick(Task *task)
{
    const Action *a = &actions[task->action];
    Context after;

    if (--task->ticks > 0)
        return;
    refresh(&task->context);
    /* A run that changes nothing does not stop the ones after it. */
    run_targets(a, &task->context, 0);
    if (--task->repeats > 0) {
        task->ticks = a->record.repeat_delay;
        return;
    }
    task->used = 0;
    after = task->context;
    run(a->next, &after);
}

/* The engine goes on with a driver and off with none, or when the vehicle breaks. */
static void watch_engines(void)
{
    int i;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        const Object *o = &sr_objects[i];
        ObjectWatch *w = &objects[i];
        const int on = o->active && !prop_is(o->type) && o->rpm_net > 0, was_on = w->engine;

        if (on)
            w->driver = actions_driver(i);
        w->engine = on;
        if (o->active && on != was_on)
            actions_object_event(i, on ? EVENT_ENGINE_START : EVENT_ENGINE_STOP, w->driver);
    }
}

void actions_tick(void)
{
    int i;

    now++;
    if (sr_server && has_engine_events)
        watch_engines();
    if (!sr_server || action_count == 0)
        return;
    for (i = 0; i < TASKS_MAX; i++) {
        if (!tasks[i].used)
            continue;
        if (tasks[i].repeats > 0)
            repeat_tick(&tasks[i]);
        else
            wait_tick(&tasks[i]);
    }
    for (i = 0; i < WAVES_MAX; i++)
        if (waves[i].used) {
            refresh(&waves[i].context);
            wave_tick(&waves[i]);
        }
    blast_glass_tick();
    /* A new player can get the number of one that left. */
    for (i = 0; i < COOLDOWNS_MAX; i++)
        if (cooldowns[i].until > now && cooldowns[i].player < PLAYERS && sr_players[cooldowns[i].player].active == 0)
            cooldowns[i].until = 0;
}

/* ---- the events ---- */

void actions_item_created(int item)
{
    ItemWatch *watch = &items[item];
    const unsigned life = watch->life + 1;

    entity_states_created(STATES_ITEM, item);
    memset(watch, 0, sizeof *watch);
    watch->life = life;
    watch->human = watch->slot = watch->owner = -1;
    watch->in_air = 1;
}

void actions_object_created(int object)
{
    entity_states_created(STATES_OBJECT, object);
    objects[object].life++;
    objects[object].owner = objects[object].driver = -1;
    objects[object].engine = 0;
}

void actions_object_owner(int object, int player)
{
    if ((unsigned)object < SR_OBJECT_CAPACITY)
        objects[object].owner = player;
}

unsigned actions_item_life(int item)
{
    return items[item].life;
}

unsigned actions_object_life(int object)
{
    return objects[object].life;
}

int actions_driver(int object)
{
    int i;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        if (sr_humans[i].active != 0 && sr_humans[i].vehicle_id == object && sr_humans[i].vehicle_seat == 0)
            return i;
    return -1;
}

void actions_item_event(int item, EntityEvent event)
{
    const int chest = item_storage_object(&sr_items[item]);

    if (chest != -1) {
        prop_event(chest, event);
        return;
    }
    if (event == EVENT_LAND && !items[item].in_air)
        return;
    if (event == EVENT_LAND)
        items[item].in_air = 0;
    items[item].events |= EVENT_BIT(event);
}

/* The effect of an event of an item. The one of a piece on it wins. The client chooses the effects that it plays with no help. */
static int item_effect(int item, EntityEvent event)
{
    const int piece = client_plays(event) ? EFFECT_NOT_SET : attachment_effect(item, entity_event_name(event));

    return piece != EFFECT_NOT_SET ? piece : item_effects[sr_items[item].type][event];
}

int actions_item_shows(int item, EntityEvent event)
{
    const int chest = item_storage_object(&sr_items[item]);

    if (chest != -1 && prop_is(sr_objects[chest].type))
        return prop_effects[sr_objects[chest].type - CONTENT_PROP_TYPES_BASE][event] != NOT_SET;
    return item_effect(item, event) != NOT_SET;
}

/* Compare the place of an item with its place at the last tick. The game moves an item in many functions, so the watch looks at the result. */
static void watch_place(const Item *it, ItemWatch *w)
{
    const int was_in_hand = w->human != -1 && w->slot < HANDS;
    const int in_hand = it->parent_human != -1 && it->parent_slot < HANDS;

    if (it->parent_human != w->human) {
        /* A magazine that goes into a gun is not on the ground. */
        if (w->human != -1 && it->parent_item == -1)
            w->events |= EVENT_BIT(EVENT_DROP);
        if (it->parent_human != -1)
            w->events |= EVENT_BIT(EVENT_PICKUP);
    }
    if (was_in_hand && (!in_hand || it->parent_human != w->human))
        w->events |= EVENT_BIT(EVENT_UNEQUIP);
    if (in_hand && (!was_in_hand || it->parent_human != w->human))
        w->events |= EVENT_BIT(EVENT_EQUIP);
    if (it->parent_human != -1 || it->parent_item != -1)
        w->in_air = 0;
    else if (w->human != -1)
        w->in_air = 1;
}

static void watch_keys(const Item *it, ItemWatch *w)
{
    const uint32_t pressed = it->flags & ~it->flags_prev, released = it->flags_prev & ~it->flags;

    if (pressed & 1)
        w->events |= EVENT_BIT(EVENT_USE);
    if (released & 1)
        w->events |= EVENT_BIT(EVENT_USE_RELEASE);
    if (pressed & 2)
        w->events |= EVENT_BIT(EVENT_USE2);
    if (released & 2)
        w->events |= EVENT_BIT(EVENT_USE2_RELEASE);
}

int actions_use_released(int human)
{
    const int taken = use_taken[human];

    use_taken[human] = 0;
    return taken;
}

/* One event of an item or a prop. "human" is the user, or -1. Then the owner is. */
static void thing_event(const Thing *self, EntityEvent event, int action, int effect, int human, int owner)
{
    Context c = {-1, -1};
    int i;

    for (i = 0; i < TASKS_MAX; i++) {
        Task *task = &tasks[i];

        if (!task->used || task->repeats > 0 || task->context.hit || !same_thing(&task->context.self, self) ||
            (actions[task->action].cancels & (1 << event)) == 0)
            continue;
        /* The key that stops a wait does not start it again. */
        if (task->action == action)
            action = NOT_SET;
        cancel(task);
        if (!thing_alive(self))
            return;
    }
    if (action < 0 && effect < 0)
        return;
    c.human = human_alive(human) ? human : player_human(owner);
    c.player = human_alive(human) ? sr_humans[human].player_id : owner;
    c.self = *self;
    c.part = PART_COUNT;
    c.pos = self->pos;
    c.other = place_thing(&c.pos);
    c.outlives = event == EVENT_DESTROY;
    refresh(&c);
    if (effect >= 0) {
        const Thing shown = self_of(&c);

        show_effect(effect, &shown, &c.dir);
    }
    run(action, &c);
}

/* The holder before the event is the user of a drop. */
static void item_event(int item, EntityEvent event, int holder)
{
    const Thing self = item_thing(item);
    const int action = item_actions[sr_items[item].type][event];

    if (event == EVENT_USE && action >= 0 && human_alive(holder))
        use_taken[holder] = 1;
    thing_event(&self, event, action, item_effect(item, event), holder, items[item].owner);
}

void actions_object_event(int object, EntityEvent event, int human)
{
    const int place = prop_is(sr_objects[object].type) ? sr_objects[object].type - CONTENT_PROP_TYPES_BASE : -1;
    const Thing self = object_thing(object);

    if (place >= 0)
        thing_event(&self, event, prop_actions[place][event], prop_effects[place][event], human, objects[object].owner);
    else if (event == EVENT_ENGINE_START || event == EVENT_ENGINE_STOP)
        thing_event(&self, event, vehicle_actions[sr_objects[object].type][event - EVENT_ENGINE_START],
                    vehicle_effects[sr_objects[object].type][event - EVENT_ENGINE_START], human, objects[object].owner);
}

void actions_status_event(int human, int status, EntityEvent event)
{
    const int place = event - EVENT_START;
    Context c = {-1, -1};

    if (!human_alive(human) || (status_actions[status][place] < 0 && status_effects[status][place] < 0))
        return;
    c.human = human;
    c.player = sr_humans[human].player_id;
    c.self = c.other = human_thing(human);
    c.part = PART_COUNT;
    refresh(&c);
    show_effect(status_effects[status][place], &c.self, &c.dir);
    run(status_actions[status][place], &c);
}

void actions_thing_event(ActionFollow kind, int index, int action, int effect)
{
    const int human = kind == ACTION_AT_HUMAN ? index : kind == ACTION_AT_OBJECT ? actions_driver(index) : -1;
    const int owner = kind == ACTION_AT_HUMAN ? -1 : kind == ACTION_AT_ITEM ? items[index].owner : objects[index].owner;
    Context c = {-1, -1};

    if (action < 0 && effect < 0)
        return;
    c.human = human_alive(human) ? human : player_human(owner);
    c.player = human_alive(human) ? sr_humans[human].player_id : owner;
    c.self = c.other = kind == ACTION_AT_HUMAN ? human_thing(index) : kind == ACTION_AT_ITEM ? item_thing(index) : object_thing(index);
    c.part = PART_COUNT;
    refresh(&c);
    show_effect(effect, &c.self, &c.dir);
    run(action, &c);
}

void actions_player_event(int player, int action)
{
    Context c = player_context(player);

    if (action < 0)
        return;
    refresh(&c);
    run(action, &c);
}

/* ---- the keys of the mods ---- */

ActionSelf actions_input_self(int player)
{
    ActionSelf self = {ACTION_AT_PLACE, -1, 0};
    const int human = player_human(player);
    const Human *hu;

    if (human == -1)
        return self;
    hu = &sr_humans[human];
    self.kind = ACTION_AT_HUMAN;
    self.index = human;
    if (hu->vehicle_id != -1) {
        self.kind = ACTION_AT_OBJECT;
        self.index = hu->vehicle_id;
        self.life = actions_object_life(hu->vehicle_id);
    } else {
        const InventorySlot *hand = &hu->inventory[active_hand(hu)];

        if (hand->count > 0) {
            self.kind = ACTION_AT_ITEM;
            self.index = hand->items[0];
            self.life = actions_item_life(self.index);
        }
    }
    return self;
}

int actions_input_event(int player, const ActionSelf *self, const Condition *condition, int action, int effect)
{
    Context c = player_context(player);
    Thing thing;

    if (self->kind == ACTION_AT_ITEM || self->kind == ACTION_AT_OBJECT) {
        thing = self->kind == ACTION_AT_ITEM ? item_thing(self->index) : object_thing(self->index);
        thing.life = self->life;
        if (thing_alive(&thing))
            c.self = c.other = thing;
    }
    refresh(&c);
    if (condition != NULL && !is_true(condition, &c, NULL))
        return 0;
    show_effect(effect, &c.self, &c.dir);
    run(action, &c);
    return 1;
}

/* ---- the things of a shop ---- */

static Context human_context(int human)
{
    Context c = {-1, -1};

    c.human = human;
    c.player = sr_humans[human].player_id;
    c.self = c.other = human_thing(human);
    c.part = PART_COUNT;
    refresh(&c);
    return c;
}

int actions_run(int action, int human, int price)
{
    Context c;

    if (action < 0 || action >= action_count || !actions[action].used || !human_alive(human))
        return 0;
    c = human_context(human);
    c.priced = action + 1;
    c.price = price;
    return run_chain(action, &c);
}

void actions_human_effect(int human, int effect)
{
    const Context c = human_context(human);

    show_effect(effect, &c.self, &c.dir);
}

int actions_pay(int player, int money)
{
    if (!pay(player, money))
        return 0;
    if (money != 0)
        createevent_updateplayer(player);
    return 1;
}

int actions_new_item(int type, int human)
{
    static const int order[] = {2, 3, 4, 5, 6, 0, 1};
    vec3 rot[3];
    int item, i;

    resetorientation(rot);
    item = new_item(type, &sr_humans[human].pos, NULL, rot, sr_humans[human].player_id);
    for (i = 0; item != -1 && i < (int)(sizeof order / sizeof order[0]); i++)
        if ((order[i] < FIRST_POCKET || item_fits_pocket(type)) && linkitem((uint32_t)item, UINT32_MAX, human, order[i]))
            break;
    return item;
}

int actions_new_object(int type, int human)
{
    static Action spawn;
    const Context c = human_context(human);

    memset(&spawn, 0, sizeof spawn);
    spawn.record.kind = ACTION_SPAWN;
    spawn.item_type = NOT_SET;
    spawn.object_type = type;
    return make_thing(&spawn, &c, &c.self);
}

int actions_new_object_at(int type, int human, const char *mod, const char *location)
{
    return make_at(NOT_SET, type, sr_humans[human].player_id, mod, location);
}

void actions_delete_item(int item)
{
    delete_whole(item);
}

int actions_item_tick(int item)
{
    const Item *it = &sr_items[item];
    ItemWatch *w = &items[item];
    const unsigned life = w->life;
    const int before = w->human;
    EntityEvents events;
    int e, holder, top = item, steps;

    if (!sr_server || (unsigned)it->type >= SR_ITEMTYPE_CAPACITY)
        return 1;
    watch_place(it, w);
    watch_keys(it, w);
    events = w->events;
    w->events = 0;
    w->human = it->parent_human;
    w->slot = it->parent_slot;
    if (it->parent_human != -1 && sr_humans[it->parent_human].player_id != -1)
        w->owner = sr_humans[it->parent_human].player_id;
    /* The holder of a magazine is the holder of its gun, and the one of a stored gun is the holder of the bag. */
    for (steps = 0; sr_items[top].parent_item != -1 && steps < 2 * CONTAINER_LEVELS; steps++)
        top = sr_items[top].parent_item;
    holder = sr_items[top].parent_human;
    for (e = 0; e < ITEM_EVENT_COUNT && events != 0; e++) {
        const int left = e == EVENT_DROP || e == EVENT_UNEQUIP;

        if ((events & EVENT_BIT(e)) == 0)
            continue;
        item_event(item, (EntityEvent)e, left && holder == -1 ? before : holder);
        if (!item_alive(item, life))
            return 0;
    }
    return 1;
}

/* The action or the effect of a hit. The more exact name wins, and the key of the gun wins over the one of the bullet. "from_gun" gets 1 for the
 * gun. */
static int hit_row(const short *gun, const short *bullet, EntityEvent event, int *from_gun)
{
    const EntityEvent names[3] = {event, event == EVENT_HIT_VEHICLE ? EVENT_HIT_METAL : EVENT_HIT, EVENT_HIT};
    int i;

    for (i = 0; i < 3; i++) {
        *from_gun = gun != NULL && gun[names[i]] != NOT_SET;
        if (*from_gun)
            return gun[names[i]];
        if (bullet[names[i]] != NOT_SET)
            return bullet[names[i]];
        if (event == EVENT_EXPIRE)
            break;
    }
    return NOT_SET;
}

static void bullet_event(int bullet, EntityEvent event, const Thing *other, BodyPart part, const vec3 *pos, const vec3 *normal)
{
    const Bullet *b = &sr_bullets[bullet];
    const BulletSource *source = bullet_source(bullet);
    const int place = mod_type_place(&mod_type_bullet, b->type);
    const short *gun = (unsigned)source->type < SR_ITEMTYPE_CAPACITY ? item_actions[source->type] : NULL;
    Context c = {-1, -1};
    int from_gun, action, effect;

    if (!sr_server)
        return;
    action = hit_row(gun, bullet_actions[place >= 0 ? place : BULLET_CATALOG_PLACES], event, &from_gun);
    c.player = (unsigned)b->owner < PLAYERS && sr_players[b->owner].active != 0 ? b->owner : -1;
    c.human = player_human(c.player);
    c.part = part;
    c.hit = 1;
    c.dir = *normal;
    scaleaddvectors(&c.pos, pos, normal, SURFACE_GAP);
    c.other = other != NULL ? *other : place_thing(&c.pos);
    if (from_gun && source->item != -1 && item_alive(source->item, source->life))
        c.self = item_thing(source->item);
    effect = place >= 0 && event == EVENT_EXPIRE ? bullet_effects[place][EVENT_EXPIRE] : NOT_SET;
    if (effect >= 0) {
        const Thing here = place_thing(&c.pos);

        show_effect(effect, &here, &c.dir);
    }
    run(action, &c);
}

void actions_bullet_hit(int bullet, EntityEvent event, int other, BodyPart part, const vec3 *pos, const vec3 *normal)
{
    Thing thing;

    if (event == EVENT_HIT_BODY)
        thing = human_thing(other);
    else if (event == EVENT_HIT_VEHICLE)
        thing = object_thing(other);
    bullet_event(bullet, event, event == EVENT_HIT_WALL ? NULL : &thing, part, pos, normal);
}

void actions_bullet_expired(int bullet)
{
    const Bullet *b = &sr_bullets[bullet];

    bullet_event(bullet, EVENT_EXPIRE, NULL, PART_COUNT, &b->pos, &b->back);
}
