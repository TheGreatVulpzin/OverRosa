/* The rules of the guns and the bullets. See gun_rules.h. */
#include "gun_rules.h"

#include <string.h>

#include "bullets.h"
#include "items.h"

#define TRIGGER_TICKS 2
#define MAGNUM_TRIGGER_TICKS 6
#define BULLET_LIFE 600
#define MAGNUM_BULLET 3
#define BULLET_TYPES (BULLET_TYPES_BASE + CONTENT_NEW_BULLET_TYPES)

#define USUAL .trigger_delay = TRIGGER_TICKS, .burst_count = 1, .burst_delay = 1, .pellets = 1, .spread_max = 1.0f, .moving_spread_scale = 1.0f, \
              .recoil = 1.0f, .ammo_item = -1

static const GunRules usual_gun = {USUAL};
/* A pistol of the game fires once for each press, and a new press can come at once. */
static const GunRules pistol = {USUAL, .fire_mode = GUN_SEMI, .release_resets = 1};
static const GunRules magnum = {USUAL, .fire_mode = GUN_SEMI, .release_resets = 1, .trigger_delay = MAGNUM_TRIGGER_TICKS};

static const BulletRules usual_bullet = {{1.0f, 1.0f, 1.0f, 1.0f, 1.0f}, 3.0f, -1.0f, 1.0f, 1.0f, BULLET_LIFE};
static const BulletRules magnum_bullet = {{1.0f, 1.0f, 1.0f, 1.0f, 1.0f}, 6.0f, -1.0f, 1.0f, 1.0f, BULLET_LIFE};

/* The types of the game with other rules than the usual ones. */
static const GunRules *const game_guns[NUM_ITEM_TYPES] = {[ITEM_9MM] = &pistol, [ITEM_MAGNUM] = &magnum};
static const BulletRules *const game_bullets[BULLET_TYPES_BASE] = {[MAGNUM_BULLET] = &magnum_bullet};

/* The rules of the mods. A type with "set" at 0 has the ones of the game. */
static GunRules guns[SR_ITEMTYPE_CAPACITY];
static BulletRules bullets[BULLET_TYPES];
static unsigned char gun_set[SR_ITEMTYPE_CAPACITY], bullet_set[BULLET_TYPES];
static GunState states[SR_ITEM_CAPACITY];

const GunRules *gun_rules(int type)
{
    if ((unsigned)type < SR_ITEMTYPE_CAPACITY && gun_set[type])
        return &guns[type];
    return (unsigned)type < NUM_ITEM_TYPES && game_guns[type] != NULL ? game_guns[type] : &usual_gun;
}

const BulletRules *bullet_rules(int type)
{
    if ((unsigned)type < BULLET_TYPES && bullet_set[type])
        return &bullets[type];
    return (unsigned)type < BULLET_TYPES_BASE && game_bullets[type] != NULL ? game_bullets[type] : &usual_bullet;
}

void gun_rules_set(int type, const GunRules *rules)
{
    if ((unsigned)type >= SR_ITEMTYPE_CAPACITY)
        return;
    gun_set[type] = rules != NULL;
    if (rules != NULL)
        guns[type] = *rules;
}

void bullet_rules_set(int type, const BulletRules *rules)
{
    if ((unsigned)type >= BULLET_TYPES)
        return;
    bullet_set[type] = rules != NULL;
    if (rules != NULL)
        bullets[type] = *rules;
}

GunState *gun_state(int item)
{
    return &states[item];
}

void gun_state_reset(int item)
{
    memset(&states[item], 0, sizeof states[item]);
}

int gun_takes(int gun, int ammo)
{
    const GunRules *rules = gun_rules(gun);

    if (sr_itemtypes[gun].is_gun != 0 && rules->ammo_source == GUN_AMMO_INTERNAL)
        return rules->ammo_item == ammo;
    return sr_itemtypes[ammo].fits_in[gun] != 0;
}

int gun_item_rounds(const Item *item)
{
    if (item->active == 0 || item->time_to_live == 0)
        return 0;
    return sr_itemtypes[item->type].ammo > 0 ? item->ammo : 1;
}

int gun_shows_rounds(int type)
{
    return sr_itemtypes[type].ammo > 0 || (sr_itemtypes[type].is_gun != 0 && gun_rules(type)->ammo_source == GUN_AMMO_INTERNAL);
}
