/* The states of the things now. See entity_states.h. */
#include "entity_states.h"

#ifdef SR_OVERROSA_TABLES

#include <math.h>
#include <string.h>

#include "action_records.h"
#include "actions.h"
#include "item_containers.h"
#include "item_mods.h"
#include "item_mounts.h"
#include "prop_mods.h"
#include "props.h"
#include "sr_runtime.h"
#include "sr_server.h"
#include "vehicle_mods.h"
#include "wire.h"

#define PLAYERS 256
#define HANDS 2
#define INDEXES (SR_ITEM_CAPACITY > SR_OBJECT_CAPACITY ? SR_ITEM_CAPACITY : SR_OBJECT_CAPACITY)
#define WORDS (INDEXES / 32 + 1)
#define TELL_STEP 4 /* ticks between two looks at what a player must know */
#define TIRES 4
/* The slip of the tires where the game starts its own sound (sound.c). */
#define SLIP_SCALE 8.0f
#define SLIP_LEAST 0.125f
#define TOLD_STATES (STATE_BIT(ENTITY_BRAKE) | STATE_BIT(ENTITY_BROKEN))

typedef struct ThingStates {
    int is_changed; /* 0: the own states are the ones of the record */
    uint32_t own;
    unsigned game; /* TOLD_STATES in the last tick */
} ThingStates;

static ThingStates things[STATES_KINDS][INDEXES];
static uint32_t to_tell[PLAYERS][STATES_KINDS][WORDS]; /* one bit for each thing that the player does not know */
static int known_account[PLAYERS];
static unsigned char told_uses[SR_OBJECTTYPE_CAPACITY]; /* 1: the record of the vehicle type uses one of TOLD_STATES */
static unsigned now;
static int (*told_by_server)(StatesOf kind, int index, ToldStates *out);

/* ---- the records ---- */

const ModStates *entity_states_record(StatesOf kind, int index, const char **mod)
{
    const char *none;

    if (mod == NULL)
        mod = &none;
    if (kind == STATES_ITEM) {
        const ItemCatalogEntry *item = (unsigned)index < SR_ITEM_CAPACITY && sr_items[index].active ? item_mods_entry(sr_items[index].type) : NULL;

        *mod = item != NULL ? item->mod : "";
        return item != NULL ? &item->record.states : NULL;
    }
    if ((unsigned)index < SR_OBJECT_CAPACITY && sr_objects[index].active) {
        const VehicleCatalogEntry *vehicle = vehicle_mods_entry(sr_objects[index].type);
        const PropCatalogEntry *prop = vehicle == NULL ? prop_catalog_entry(prop_mods_catalog(), sr_objects[index].type) : NULL;

        *mod = vehicle != NULL ? vehicle->mod : prop != NULL ? prop->mod : "";
        return vehicle != NULL ? &vehicle->record.states : prop != NULL ? &prop->record.states : NULL;
    }
    *mod = "";
    return NULL;
}

static int uses_told(const char *text)
{
    Condition condition;
    int i;

    condition_read(text, &condition, NULL, 0);
    for (i = 0; i < condition.count; i++)
        if (condition.terms[i].value == CONDITION_STATE && condition.terms[i].number < ENTITY_STATE_COUNT &&
            (STATE_BIT(condition.terms[i].number) & TOLD_STATES) != 0)
            return 1;
    return 0;
}

void entity_states_reload(void)
{
    int type, i;

    memset(told_uses, 0, sizeof told_uses);
    memset(things, 0, sizeof things);
    memset(to_tell, 0, sizeof to_tell);
    for (type = 0; type < SR_OBJECTTYPE_CAPACITY; type++) {
        const VehicleCatalogEntry *vehicle = vehicle_mods_entry(type);
        int uses;

        if (vehicle == NULL)
            continue;
        uses = entity_look_loop(&vehicle->record.loops, ENTITY_BRAKE) != NULL || entity_look_loop(&vehicle->record.loops, ENTITY_BROKEN) != NULL;
        for (i = 0; i < vehicle->record.states.light_count && !uses; i++)
            uses = uses_told(vehicle->record.states.lights[i].condition);
        for (i = 0; i < vehicle->record.states.part_count && !uses; i++)
            uses = uses_told(vehicle->record.states.parts[i].condition);
        told_uses[type] = (unsigned char)uses;
    }
}

/* ---- the states ---- */

static int is_told(StatesOf kind, int index, ToldStates *out)
{
    return !sr_server && told_by_server != NULL && told_by_server(kind, index, out);
}

/* An item in a hand, or a piece on the mount of one. */
static int is_held(const Item *it)
{
    int steps;

    for (steps = 0; steps < 8 && it->parent_human == -1 && (unsigned)it->parent_item < SR_ITEM_CAPACITY && !item_is_stored(it); steps++)
        it = &sr_items[it->parent_item];
    return it->parent_human != -1 && (unsigned)it->parent_slot < HANDS;
}

static int skids(const Object *o)
{
    float slip = 0.0f;
    int i;

    for (i = 0; i < TIRES; i++)
        slip += o->wheels[i].slip * SLIP_SCALE;
    return slip > SLIP_LEAST;
}

unsigned entity_states_game(StatesOf kind, int index)
{
    unsigned states = STATE_BIT(ENTITY_ALWAYS);
    ToldStates told;

    if (kind == STATES_ITEM) {
        const Item *it = &sr_items[index];

        if (is_held(it))
            states |= STATE_BIT(ENTITY_HELD);
        if (item_container_is_open(it))
            states |= STATE_BIT(ENTITY_OPEN);
        if (item_container_is_locked(index))
            states |= STATE_BIT(ENTITY_LOCKED);
        return states;
    }
    {
        const Object *o = &sr_objects[index];

        if (prop_is(o->type))
            return states | (prop_is_open(index) ? STATE_BIT(ENTITY_OPEN) : 0) | (prop_is_locked(index) ? STATE_BIT(ENTITY_LOCKED) : 0);
        if (o->rpm_net > 0)
            states |= STATE_BIT(ENTITY_ENGINE);
        if (skids(o))
            states |= STATE_BIT(ENTITY_SKID);
        if (actions_driver(index) != -1)
            states |= STATE_BIT(ENTITY_OCCUPIED);
        if (!sr_server)
            return states | (is_told(kind, index, &told) ? told.game & TOLD_STATES : 0);
        /* The game brakes a vehicle with no driver too. */
        if ((states & STATE_BIT(ENTITY_OCCUPIED)) != 0 && o->brake > 0.0f)
            states |= STATE_BIT(ENTITY_BRAKE);
        if (o->health < 1)
            states |= STATE_BIT(ENTITY_BROKEN);
        return states;
    }
}

uint32_t entity_states_own(StatesOf kind, int index)
{
    const ModStates *record = entity_states_record(kind, index, NULL);
    ToldStates told;

    if (record == NULL)
        return 0;
    if (is_told(kind, index, &told))
        return told.own;
    return things[kind][index].is_changed ? things[kind][index].own : mod_states_start(record);
}

int entity_state_is(StatesOf kind, int index, int number)
{
    const ModStates *record;
    int place;

    if (number < ENTITY_STATE_COUNT)
        return (entity_states_game(kind, index) & STATE_BIT(number)) != 0;
    record = entity_states_record(kind, index, NULL);
    place = record != NULL ? mod_states_find(record, number) : -1;
    return place >= 0 && (entity_states_own(kind, index) >> place & 1u) != 0;
}

/* ---- the server ---- */

static void tell_all(StatesOf kind, int index)
{
    int player;

    for (player = 0; player < PLAYERS; player++)
        to_tell[player][kind][index / 32] |= 1u << index % 32;
}

void entity_states_created(StatesOf kind, int index)
{
    int player;

    memset(&things[kind][index], 0, sizeof things[kind][index]);
    /* A client knows from the events that this is a new thing, so nothing goes out for it. */
    for (player = 0; player < PLAYERS; player++)
        to_tell[player][kind][index / 32] &= ~(1u << index % 32);
}

int entity_state_set(StatesOf kind, int index, int number, int value)
{
    const ModStates *record = entity_states_record(kind, index, NULL);
    const int place = record != NULL ? mod_states_find(record, number) : -1;
    int i, changed = 0;

    if (place >= 0) {
        const uint32_t bit = 1u << place, old = entity_states_own(kind, index);
        const uint32_t own = value == ACTION_TOGGLE ? old ^ bit : value == ACTION_ON ? old | bit : old & ~bit;

        if (own != old) {
            things[kind][index].is_changed = 1;
            things[kind][index].own = own;
            tell_all(kind, index);
            changed = 1;
        }
    }
    if (kind == STATES_ITEM && item_mount_count(sr_items[index].type) > 0)
        for (i = 0; i < sr_items[index].num_children && i < 8; i++)
            if (!item_is_stored(&sr_items[sr_items[index].children[i]]))
                changed |= entity_state_set(kind, sr_items[index].children[i], number, value);
    return changed;
}

/* See which vehicles brake and are broken now. */
static void watch_vehicles(void)
{
    int i;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        const Object *o = &sr_objects[i];
        unsigned game;

        if (!o->active || (unsigned)o->type >= SR_OBJECTTYPE_CAPACITY || !told_uses[o->type])
            continue;
        game = entity_states_game(STATES_OBJECT, i) & TOLD_STATES;
        if (game == things[STATES_OBJECT][i].game)
            continue;
        things[STATES_OBJECT][i].game = game;
        tell_all(STATES_OBJECT, i);
    }
}

/* A new player gets each thing that is not as its record says. */
static void mark_all(int player)
{
    int kind, i;

    memset(to_tell[player], 0, sizeof to_tell[player]);
    for (kind = 0; kind < STATES_KINDS; kind++)
        for (i = 0; i < INDEXES; i++)
            if (things[kind][i].is_changed || things[kind][i].game != 0)
                to_tell[player][kind][i / 32] |= 1u << i % 32;
}

static void tell_player(int player)
{
    int kind, word, bit;

    if (!actions_player_has_records(player))
        return;
    for (kind = 0; kind < STATES_KINDS; kind++)
        for (word = 0; word < WORDS; word++)
            for (bit = 0; bit < 32 && to_tell[player][kind][word] != 0; bit++) {
                const int index = word * 32 + bit;
                WireEntityState shown;

                if ((to_tell[player][kind][word] >> bit & 1u) == 0)
                    continue;
                if (entity_states_record((StatesOf)kind, index, NULL) != NULL) {
                    shown.entity = kind == STATES_ITEM ? WIRE_LOOK_ITEM : WIRE_LOOK_OBJECT;
                    shown.index = (uint16_t)index;
                    shown.own = entity_states_own((StatesOf)kind, index);
                    shown.game = (uint8_t)(((things[kind][index].game & STATE_BIT(ENTITY_BRAKE)) != 0 ? WIRE_ENTITY_STATE_BRAKE : 0) |
                                           ((things[kind][index].game & STATE_BIT(ENTITY_BROKEN)) != 0 ? WIRE_ENTITY_STATE_BROKEN : 0));
                    if (!actions_show_entity_state(player, &shown))
                        return;
                }
                to_tell[player][kind][word] &= ~(1u << bit);
            }
}

void entity_states_tick(void)
{
    int i;

    now++;
    if (!sr_server)
        return;
    watch_vehicles();
    for (i = 0; i < PLAYERS; i++) {
        /* Another player can have the place of one that left. */
        if (sr_players[i].active == 0) {
            known_account[i] = -1;
            continue;
        }
        if (sr_players[i].account != known_account[i]) {
            known_account[i] = sr_players[i].account;
            mark_all(i);
        }
        if (sr_players[i].is_bot == 0 && (now + (unsigned)i) % TELL_STEP == 0)
            tell_player(i);
    }
}

/* ---- the client ---- */

void entity_states_set_told(int (*told)(StatesOf kind, int index, ToldStates *out))
{
    told_by_server = told;
}

#endif /* SR_OVERROSA_TABLES */
