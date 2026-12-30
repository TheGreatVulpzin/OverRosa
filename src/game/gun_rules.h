/* The rules of a gun and of a bullet that the tables of the game (ItemType and BulletType) have no field for: the fire mode, the burst, the
 * pellets, the rounds in the gun, and what a hit does. The base types get the rules of the game, and a record of a mod gives its own
 * (item_mods.c), so the simulation has no test of a fixed type. */
#ifndef SR_GUN_RULES_H
#define SR_GUN_RULES_H

#include "mod_parts.h"
#include "sr_runtime.h"

typedef struct GunRules {
    int fire_mode;     /* GunFireMode */
    int release_resets; /* 1: the release of the trigger ends the fire delay. Only a pistol of the game with no record */
    int trigger_delay; /* ticks */
    int burst_count, burst_delay;
    int pellets;
    int bullet_origin; /* GunOrigin */
    /* Speeds in meters for each tick, as ItemType.spread. The recovery is for each tick. */
    float spread_growth, spread_max, spread_recovery;
    float moving_spread_scale;
    float recoil, recoil_up, recoil_side;
    float speed_limit; /* what a shot can give the gun, in meters for each tick (cut_speed) */
    float turn_limit;  /* the same for the turn of the gun, in radians for each tick. 0: no limit */
    int ammo_source; /* GunAmmoSource */
    int capacity;
    int ammo_item; /* an item type, or -1 */
    int reload_time, reload_count;
    int shot_stops_reload;
    int show_ammo;
    char loaded_text[GUN_TEXT_SIZE], empty_text[GUN_TEXT_SIZE];
    float view_recoil;       /* degrees for each shot */
    float zoom;
    float zoom_spread_scale;
    int zoom_overlay;        /* a texture of the registry, or -1 */
} GunRules;

/* All that a shot of a gun needs. The pieces of a gun change these values (attachments.h). */
typedef struct GunValues {
    GunRules rules;
    int bullet_type, fire_delay;
    float bullet_speed, spread;
    vec3 muzzle;
} GunValues;

typedef enum BodyPart { PART_HEAD, PART_TORSO, PART_ARM, PART_LEG, PART_VEHICLE, PART_COUNT } BodyPart;

typedef struct BulletRules {
    float damage[PART_COUNT]; /* 1 is the damage of the game */
    float stun;               /* ticks for each point of damage */
    float bleed_chance;       /* below 0: the rule of the game */
    float push, gravity;
    int lifetime;
    float speed_limit; /* what a hit can give a body or a vehicle, in meters for each tick (cut_speed) */
} BulletRules;

/* The rules of an item type or a bullet type. A number that no table holds gives the usual rules. */
const GunRules *gun_rules(int item_type);
const BulletRules *bullet_rules(int bullet_type);

/* Put the rules of a type of a mod, or give a type its rules of the game back with NULL. */
void gun_rules_set(int item_type, const GunRules *rules);
void bullet_rules_set(int bullet_type, const BulletRules *rules);

/* The speeds that a mod can give a thing, in meters for each tick. A push of an action moves the whole body, and at 200 m/s a player already flies
 * 200 meters. A bullet or a shot moves one part (a bone, a gun, a corner of a vehicle), and the bonds share the speed with the other parts, so a part
 * can get more. A type of the game has the limit 0, which is no limit. */
#define BODY_SPEED_LIMIT (100.0f / 60.0f)
#define PART_SPEED_LIMIT 5.0f
/* A record with unsafe_limits=true has these limits, the highest speeds that the simulation was measured with. The bonds of a vehicle hold a corner at
 * 100, and at 1000 its numbers are not finite any more. */
#define UNSAFE_SPEED_LIMIT 10000.0f
#define VEHICLE_SPEED_LIMIT 100.0f
#define UNSAFE_TURN_LIMIT 1000.0f
/* A shot that turns a gun by this many radians in a tick knocks its owner over. Ten times more throws the owner 30 meters. */
#define GUN_TURN_LIMIT 100.0f

/* Cut the speed after a push. A thing that was faster before the push keeps its old speed as the limit. Return the share that stays: 1 with no cut. */
float cut_speed(vec3 *vel, const vec3 *before, float limit);
/* The limit for a corner of a vehicle. */
float vehicle_speed_limit(float limit);

/* A whole number of points or ticks. A number past the limit gives the limit, so a sum of a few of them stays in an int. */
#define POINTS_MAX 1000000
int whole_points(double value);

/* What a gun does between two ticks and has no field in Item. */
typedef struct GunState {
    int burst_left;     /* the shots of the burst that come */
    int reload_ticks;   /* the time to the end of the load. 0: no load */
    float added_spread; /* from gun.spread_growth */
} GunState;

GunState *gun_state(int item);
void gun_state_reset(int item);

/* Say if a gun of the type "gun" takes an item of the type "ammo": a magazine that fits, or the ammo of an internal gun. */
int gun_takes(int gun, int ammo);
/* The rounds in an item. An item type with no key "ammo" is one round. */
int gun_item_rounds(const Item *item);

/* What the display knows about a gun in a hand, in the 8 bits over the type in Player.hud_inventory. The game has these three values. A gun
 * with "show_ammo" has its rounds plus one in place of them, and 0 is still a gun with nothing to show. */
enum { GUN_HUD_NOTHING = 0, GUN_HUD_LOADED = 1, GUN_HUD_EMPTY = 3 };
int gun_hud_state(const Item *gun);
/* The value of the game for a state of a gun, for a client of the original game and for the help lines. */
int gun_hud_plain(int type, int state);

#endif /* SR_GUN_RULES_H */
