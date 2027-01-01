/* itemlogic and itemweaponsimulation: what the items do each tick.
 *
 * itemlogic runs the life counter of the loose items, the guns, the keys, the phones, the
 * briefcases and the bandages. flags holds the use bits of the tick: the bit is set by the
 * human that holds the item (human_itemsimulation). itemlogic copies flags to flags_prev and
 * clears flags at the end, so (flags & 1) and not (flags_prev & 1) is the press of the use key.
 */
#include "items.h"

#include "actions.h"
#include "attachments.h"
#include "bullets.h"
#include "combat.h"
#include "events.h"
#include "gun_rules.h"
#include "input_mods.h"
#include "item_containers.h"
#include "item_mounts.h"
#include "item_parts.h"
#include "mission_mods.h"
#include "random.h"
#include "sr_runtime.h"
#include "shops.h"
#include "teams.h"
#include "entity_states.h"
#include "placements.h"
#include "statuses.h"
#include "locations.h"
#include "vectors.h"

#define MAX_ITEMS SR_ITEM_CAPACITY
#define MAX_HUMANS SR_HUMAN_CAPACITY
#define NO_LIMIT 0xffff       /* time_to_live of an item that stays */
#define LOOSE_LIFE 18000      /* the longest life of a loose item, in ticks */
#define PHONE_RING_LIFE 0x2ff /* the ticks that a phone rings before the call ends */
#define PHONE_REDIAL 180      /* the wait after a number is dialed */
#define GAMETYPE_FFA 3
#define MOVE_AIM 2           /* Human.move_mode of a human that raises its gun */
#define MOVING_SPEED 0.0125f /* a human walks or runs from 0.75 m/s */

/* The phone states. */
enum {
    PHONE_IDLE = 0,
    PHONE_DIAL = 1,    /* the number is typed */
    PHONE_RINGING = 2, /* the call goes out */
    PHONE_TALK = 3
};

/* Game globals. */
#define g_object sr_data_object
#define g_soundlist sr_data_soundlist

/* The press of the use key. */
static int use_pressed(const Item *it)
{
    return (it->flags & 1) && !(it->flags_prev & 1);
}

/* Moves one round from the magazine in the gun to the chamber. */
static void chamber(Item *it)
{
    if (it->ammo == 0 && it->num_children > 0) {
        int mag = item_magazine(it);

        if (mag != -1 && sr_items[mag].ammo > 0) {
            it->ammo = 1;
            sr_items[mag].ammo--;
        }
    }
}

/* Say if the human walks or runs. */
static int human_moves(const Human *hu)
{
    return hu->vehicle_id == -1 && hu->vel.x * hu->vel.x + hu->vel.z * hu->vel.z > MOVING_SPEED * MOVING_SPEED;
}

/* The range of the random speed of a shot. */
static float shot_spread(const GunValues *gun, const GunState *state, const Human *hu)
{
    const GunRules *rules = &gun->rules;
    float spread = gun->spread;

    if (state->added_spread > 0.0f) {
        spread += state->added_spread;
        if (spread > rules->spread_max)
            spread = gun->spread > rules->spread_max ? gun->spread : rules->spread_max;
    }
    if (rules->moving_spread_scale != 1.0f && human_moves(hu))
        spread *= rules->moving_spread_scale;
    if (rules->zoom_spread_scale != 1.0f && hu->move_mode == MOVE_AIM)
        spread *= rules->zoom_spread_scale;
    return spread;
}

/* The push of a shot also turns the gun: a negative turn around its right axis moves the muzzle up, and a turn around its up axis
 * moves it to a side. */
static void turn_gun(Item *it, float up, float side, float limit)
{
    if (limit > 0.0f) {
        up = up > limit ? limit : up;
        side = side > limit ? limit : side < -limit ? -limit : side;
    }
    scaleaddvectors(&it->ang_momentum, &it->ang_momentum, &it->rot[0], -up * it->inertia.x);
    scaleaddvectors(&it->ang_momentum, &it->ang_momentum, &it->rot[1], side * it->inertia.y);
}

/* The shot: each bullet leaves the muzzle at the speed of the type plus a random spread, the gun
 * moves back and the human gets a random kick. */
static void gun_shot(Item *it, int item, const GunValues *gun, Human *hu)
{
    const ItemType *type = &sr_itemtypes[it->type];
    const GunRules *rules = &gun->rules;
    GunState *state = gun_state(item);
    const vec3 before = it->vel;
    vec3 line, v, rnd, muzzle;
    float rnd2[2];
    float speed = -gun->bullet_speed;
    float bm = bullettype_get(gun->bullet_type)->mass;
    float spread = shot_spread(gun, state, hu);
    float k;
    int owner = hu->player_id;
    int i;

    line.x = (float)(speed * it->rot[2].x + it->vel.x);
    line.y = (float)(it->rot[2].y * speed + it->vel.y);
    line.z = (float)(speed * it->rot[2].z + it->vel.z);
    /* The gun gets the opposite momentum of the bullets. */
    k = (float)((bm * gun->bullet_speed) / (it->mass + bm));
    k *= rules->recoil * (float)rules->pellets;
    it->vel.x = (float)(k * it->rot[2].x + it->vel.x);
    it->vel.y = (float)(it->rot[2].y * k + it->vel.y);
    it->vel.z = (float)(k * it->rot[2].z + it->vel.z);
    k *= cut_speed(&it->vel, &before, rules->speed_limit);
    if (rules->recoil_up != 0.0f || rules->recoil_side != 0.0f)
        turn_gun(it, k * rules->recoil_up, k * rules->recoil_side * getrandomfloat(), rules->turn_limit);
    if (rules->bullet_origin == GUN_FROM_MUZZLE) {
        item_point(&muzzle, it, &gun->muzzle);
    } else {
        /* The muzzle offset is 0. The sums stay, as they decide the sign of a zero. */
        muzzle.x = (float)(it->pos.x + it->rot[2].x * 0.0);
        muzzle.y = (float)(it->rot[2].y * 0.0 + it->pos.y);
        muzzle.z = (float)(it->rot[2].z * 0.0 + it->pos.z);
    }
    for (i = 0; i < rules->pellets; i++) {
        getrandomvector3d(&rnd.x, spread, 0.0f);
        v.x = (float)(line.x + rnd.x);
        v.y = (float)(line.y + rnd.y);
        v.z = (float)(rnd.z + line.z);
        bullet_set_source(createbullet(gun->bullet_type, &muzzle, &v, owner), item);
        /* The event has the center of the gun. The client finds the muzzle. */
        createevent_bullet(gun->bullet_type, &it->pos, &v, item);
    }
    combat_shot(it->parent_human, &it->pos, &line);
    actions_item_event(item, EVENT_FIRE);
    state->added_spread += rules->spread_growth;
    if (state->added_spread > rules->spread_max)
        state->added_spread = rules->spread_max;

    getrandomvector2d(rnd2, type->recoil, 0.0f);
    rnd2[0] = (float)(type->recoil + rnd2[0]);
    hu->recoil[0] = (float)(hu->recoil[0] + rnd2[0] * 0.25);
    hu->recoil[1] = (float)(rnd2[1] * 0.25 + hu->recoil[1]);
}

/* The item that fills an internal gun: the one in the other hand of the same human. Return -1 when it is not there. */
static int ammo_in_other_hand(const Item *gun, const GunRules *rules)
{
    const InventorySlot *other;

    if (gun->parent_human == -1 || (unsigned)gun->parent_slot > 1)
        return -1;
    other = &sr_humans[gun->parent_human].inventory[gun->parent_slot ^ 1];
    if (other->count < 1 || sr_items[other->items[0]].type != rules->ammo_item || gun_item_rounds(&sr_items[other->items[0]]) < 1)
        return -1;
    return other->items[0];
}

int gun_load(int gun)
{
    const Item *it = &sr_items[gun];
    const GunRules *rules;
    GunValues values;

    if (sr_itemtypes[it->type].is_gun == 0 || gun_rules(it->type)->ammo_source != GUN_AMMO_INTERNAL)
        return 0;
    gun_now(gun, &values);
    rules = &values.rules;
    if (gun_state(gun)->reload_ticks == 0 && it->ammo < rules->capacity && ammo_in_other_hand(it, rules) != -1)
        gun_state(gun)->reload_ticks = rules->reload_time + 1;
    return 1;
}

/* One tick of a load. At its end the rounds go into an internal gun, and the next load starts while there is room and ammo. */
static void load_tick(Item *it, int item, const GunRules *rules, GunState *state)
{
    int ammo = -1, rounds;

    if (state->reload_ticks == 0)
        return;
    if (rules->ammo_source == GUN_AMMO_INTERNAL) {
        ammo = ammo_in_other_hand(it, rules);
        if (ammo == -1 || (rules->shot_stops_reload && (it->flags & 1) && it->ammo > 0)) {
            state->reload_ticks = 0;
            return;
        }
    }
    if (--state->reload_ticks > 0 || ammo == -1)
        return;
    rounds = rules->capacity - it->ammo;
    if (rules->reload_count > 0 && rounds > rules->reload_count)
        rounds = rules->reload_count;
    if (rounds > gun_item_rounds(&sr_items[ammo]))
        rounds = gun_item_rounds(&sr_items[ammo]);
    /* A piece that comes off can take a part of the capacity with it. */
    if (rounds < 1) {
        state->reload_ticks = 0;
        return;
    }
    it->ammo += rounds;
    sr_items[ammo].ammo -= rounds;
    if (sr_items[ammo].ammo < 1)
        sr_items[ammo].time_to_live = 0;
    createevent_sound(g_soundlist.magazine, &it->pos, 1.0f, 1.0f);
    actions_item_event(item, EVENT_LOAD);
    if (it->ammo < rules->capacity && ammo_in_other_hand(it, rules) != -1)
        state->reload_ticks = rules->reload_time + 1;
}

/* A gun held by a human. The trigger needs some ticks. A gun that is not automatic fires once, or one burst, for each press.
 * Outside game state 2 only the top player of a team can shoot. */
void itemweaponsimulation(int item)
{
    Item *it = &sr_items[item];
    const GunRules *rules;
    GunState *state = gun_state(item);
    GunValues gun;
    int human = it->parent_human;
    int need;
    int use, player, in_burst;

    gun_now(item, &gun);
    rules = &gun.rules;
    need = rules->trigger_delay;

    if (it->cooldown > 0)
        it->cooldown--;
    if (state->added_spread > 0.0f)
        state->added_spread = state->added_spread > rules->spread_recovery ? state->added_spread - rules->spread_recovery : 0.0f;
    if (human == -1) {
        gun_state_reset(item);
        return;
    }
    load_tick(it, item, rules, state);
    player = sr_humans[human].player_id;
    if (!(sr_game.state == 2 || (player != -1 && sr_players[player].team != -1 && sr_players[player].top_of_team != 0)))
        return;

    use = it->flags & 1;
    if (!locations_allow_weapons(human)) {
        use = 0;
        state->burst_left = 0;
    }
    if (use == 0)
        it->trigger_ticks = 0;
    if (rules->release_resets && use != 1)
        it->cooldown = 0;
    /* A gun of the game loses a press that comes too early. In any other gun the press waits, and the shot uses it. */
    if (use == 1 && (it->trigger_ticks < need || rules->release_resets))
        it->trigger_ticks++;
    if (state->reload_ticks > 0)
        return;
    if (rules->ammo_source == GUN_AMMO_MAGAZINE)
        chamber(it);
    else if (rules->ammo_source == GUN_AMMO_NONE)
        it->ammo = 1;
    if (it->ammo < 1)
        state->burst_left = 0;
    in_burst = state->burst_left > 0;
    /* A press with no round is lost too, so a gun that gets a magazine does not fire by itself. */
    if (it->ammo < 1 && rules->fire_mode != GUN_AUTO && !rules->release_resets && it->trigger_ticks == need)
        it->trigger_ticks++;
    if (it->cooldown < 1 && (it->trigger_ticks == need || in_burst) && it->ammo > 0) {
        if (rules->fire_mode == GUN_BURST)
            state->burst_left = in_burst ? state->burst_left - 1 : rules->burst_count - 1;
        gun_shot(it, item, &gun, &sr_humans[human]);
        if (rules->ammo_source != GUN_AMMO_NONE)
            it->ammo--;
        it->cooldown = state->burst_left > 0 ? rules->burst_delay : gun.fire_delay;
        /* The press is used. */
        if (rules->fire_mode != GUN_AUTO && !rules->release_resets && !in_burst)
            it->trigger_ticks++;
        if (it->ammo == 0 && rules->ammo_source == GUN_AMMO_MAGAZINE)
            chamber(it);
    }
}

/* Say if a loose item keeps its life because of what is in it. The pieces of a gun do not count, because they go away with it. */
static int holds_items(const Item *it)
{
    int i;

    if (item_contents_last((int)(it - sr_items)) != -1)
        return 1;
    for (i = 0; i < it->num_children; i++)
        if (!item_is_piece(&sr_items[it->children[i]]))
            return 1;
    return 0;
}

/* The life of an item. A loose item (on the ground, not a phone and not cash) and an item
 * inside a loose gun lose one tick each tick, and stay for ever in game type 3. Any other item
 * with a life goes back to "no limit". */
static void item_life(Item *it)
{
    int loose = it->parent_human == -1 && it->parent_item == -1 && !item_is_phone(it->type) &&
                it->type != ITEM_CASH && it->type != ITEM_CASH_2 && !item_is_money(it->type);
    int parent = it->parent_item;

    if ((parent != -1 && !item_is_piece(it) && sr_itemtypes[sr_items[parent].type].is_gun != 0 && sr_items[parent].parent_human == -1) ||
        loose) {
        if (it->time_to_live > LOOSE_LIFE)
            it->time_to_live = LOOSE_LIFE;
        it->time_to_live--;
        if (holds_items(it) || placements_holds((int)(it - sr_items)))
            it->time_to_live = LOOSE_LIFE;
        if (sr_game.gametype == GAMETYPE_FFA)
            it->time_to_live = NO_LIMIT;
    } else if (it->time_to_live > 0) {
        it->time_to_live = NO_LIMIT;
    }
}

/* The key of a vehicle: key_away stays 1 unless a human that sits in the vehicle holds it. */
static void key_logic(const Item *it)
{
    uint32_t vehicle = (uint32_t)it->vehicle_id;
    int human;

    if (vehicle >= SR_OBJECT_CAPACITY)
        return;
    human = it->parent_human;
    g_object[vehicle].key_away = 1;
    if (human != -1 && sr_humans[human].vehicle_id == (int)vehicle)
        g_object[vehicle].key_away = 0;
}

/* A phone dialed a number of 4 digits: the first idle phone with this id gets the call. */
static void phone_dial(Item *it, int item)
{
    int number = it->phone_number;
    int j;

    it->phone_number = 0;
    it->cooldown = PHONE_REDIAL;
    for (j = 0; j < MAX_ITEMS; j++) {
        Item *other = &sr_items[j];

        if (other->active != 0 && j != item && item_is_phone(other->type) &&
            (other->call_state == PHONE_IDLE || other->call_state == PHONE_DIAL) && other->linked_item == -1 &&
            other->phone_id == number) {
            it->call_state = PHONE_RINGING;
            other->call_state = PHONE_RINGING;
            it->linked_item = j;
            it->info = 0;
            other->info = it->phone_id;
            createevent_updateiteminfo(item);
            createevent_updateiteminfo(j);
            return;
        }
    }
}

/* A phone that rings: the other phone rings too, for PHONE_RING_LIFE ticks. */
static void phone_ring(Item *it, int item)
{
    int other = it->linked_item;

    if (other == -1 || sr_items[other].linked_item != -1) {
        it->ring_ticks = 0;
        return;
    }
    if ((sr_game_ticks & 0x7f) == 0) {
        actions_item_event(other, EVENT_RING);
        if (!actions_item_shows(other, EVENT_RING))
            createevent_sound(g_soundlist.phone_ring, &sr_items[other].pos, 1.0f, 1.0f);
        /* The player that calls hears the tone of the line, and not the ring of the other phone. */
        createevent_sound(g_soundlist.phone_ring, &it->pos, 0.5f, 1.0f);
    }
    it->ring_ticks++;
    if (it->ring_ticks > PHONE_RING_LIFE) {
        it->call_state = PHONE_IDLE;
        sr_items[other].call_state = PHONE_IDLE;
        sr_items[it->linked_item].info = 0;
        createevent_updateiteminfo(it->linked_item);
        it->linked_item = -1;
        it->info = 0;
        createevent_updateiteminfo(item);
    }
}

/* The use key on a phone that rings: every phone that calls this one gets the answer. With a
 * call open, the same key ends it. */
static void phone_use(Item *it, int item)
{
    int other = it->linked_item;
    int j;

    if (other == -1) {
        for (j = 0; j < MAX_ITEMS; j++) {
            Item *caller = &sr_items[j];

            if (caller->active != 0 && j != item && item_is_phone(caller->type) && caller->linked_item == item) {
                it->call_state = PHONE_TALK;
                caller->call_state = PHONE_TALK;
                it->linked_item = j;
                it->info = caller->phone_id;
                createevent_updateiteminfo(item);
                caller->info = it->phone_id;
                createevent_updateiteminfo(j);
            }
        }
    } else {
        it->call_state = PHONE_IDLE;
        sr_items[other].call_state = PHONE_IDLE;
        sr_items[it->linked_item].linked_item = -1;
        sr_items[it->linked_item].info = 0;
        createevent_updateiteminfo(it->linked_item);
        it->linked_item = -1;
        it->info = 0;
        createevent_updateiteminfo(item);
    }
}

/* A phone: the state machine of the number, the call and the ring. */
static void phone_logic(Item *it, int item)
{
    if (it->cooldown > 0)
        it->cooldown--;
    if (it->call_state == PHONE_IDLE) {
        it->ring_ticks = 0;
        if (item_phone_shown(item) != 0 && it->info != it->phone_id) {
            it->info = it->phone_id;
            createevent_updateiteminfo(item);
        }
        if (use_pressed(it)) {
            it->call_state = PHONE_DIAL;
            it->phone_number = 0;
            it->info = 0;
            createevent_updateiteminfo(item);
        }
    } else if (it->call_state == PHONE_DIAL) {
        it->ring_ticks = 0;
        if (use_pressed(it)) {
            it->call_state = PHONE_IDLE;
            it->phone_number = 0;
            it->info = 0;
            createevent_updateiteminfo(item);
        }
        if (it->phone_number > 999)
            phone_dial(it, item);
    } else {
        if (it->call_state == PHONE_TALK && (it->linked_item == -1 || sr_items[it->linked_item].active == 0)) {
            it->call_state = PHONE_IDLE;
            it->linked_item = -1;
            it->info = 0;
            createevent_updateiteminfo(item);
        }
        if (it->call_state == PHONE_RINGING)
            phone_ring(it, item);
        if (use_pressed(it))
            phone_use(it, item);
    }
}

/* A bandage that the human lets go (the use key is released) heals the nearest human that
 * bleeds or has less than 10 health, within 2 units. */
static void bandage_logic(Item *it)
{
    float best = 2.0f;
    int target = -1;
    int h;

    for (h = 0; h < MAX_HUMANS; h++) {
        const Human *hu = &sr_humans[h];

        if (hu->active != 0 && hu->health > -5 && (hu->bleeding != 0 || hu->health < 10)) {
            float d = vectordistance(&it->pos, &hu->pos);

            if (d < best) {
                target = h;
                best = d;
            }
        }
    }
    if (target != -1) {
        sr_humans[target].bleeding = 0;
        if (sr_humans[target].health < 10)
            sr_humans[target].health = 10;
        it->ammo--;
        if (it->ammo < 1)
            it->time_to_live = 0;
    }
}

void itemlogic(void)
{
    int i;

    for (i = 0; i < MAX_ITEMS; i++) {
        Item *it = &sr_items[i];

        if (it->active == 0)
            continue;
        item_life(it);
        if (sr_itemtypes[it->type].is_gun != 0)
            itemweaponsimulation(i);
        if (item_key_owns(it->type))
            key_logic(it);
        if (item_is_phone(it->type))
            phone_logic(it, i);
        if (use_pressed(it) && !item_container_use(i) && !item_key_use(i)) {
            if (it->type == ITEM_BRIEFCASE) {
                it->type = ITEM_OPEN_BRIEFCASE;
                createevent_updateitem(i);
            } else if (it->type == ITEM_OPEN_BRIEFCASE) {
                it->type = ITEM_BRIEFCASE;
                createevent_updateitem(i);
            }
        }
        if (!(it->flags & 1) && (it->flags_prev & 1) && it->type == ITEM_BANDAGE)
            bandage_logic(it);
        /* An action can take the item away. */
        if (!actions_item_tick(i))
            continue;
        it->flags_prev = it->flags;
        it->flags = 0;
    }
    item_keys_tick();
    actions_tick();
    locations_tick();
    placements_tick();
    statuses_tick();
    shops_tick();
    teams_tick();
    entity_states_tick();
    mission_mods_tick();
    combat_tick();
    input_mods_tick();
}
