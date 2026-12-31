/* The rows of the parts that more than one type of record can have. See mod_parts.h. */
#include "mod_parts.h"

#include <stdio.h>

#define SALE(f) offsetof(ModSale, f), sizeof(((ModSale *)0)->f)
#define GUN(f) offsetof(ModGun, f), sizeof(((ModGun *)0)->f)
#define PHONE(f) offsetof(ModPhone, f), sizeof(((ModPhone *)0)->f)
#define KEY(f) offsetof(ModLockKey, f), sizeof(((ModLockKey *)0)->f)
#define MONEY(f) offsetof(ModMoney, f), sizeof(((ModMoney *)0)->f)
#define DOOR(f) offsetof(ModDoor, f), sizeof(((ModDoor *)0)->f)
#define WHEEL(f) offsetof(ModWheel, f), sizeof(((ModWheel *)0)->f)
#define DRIVE(f) offsetof(ModDrive, f), sizeof(((ModDrive *)0)->f)

const ModKey mod_part_sale[2] = {
    {"price", MOD_KEY_WHOLE, MOD_UNIT_NONE, SALE(price), .min = 0, .max = 1000000,
     .help = "The price in each shop"},
    {"shop", MOD_KEY_NAMES, MOD_UNIT_NONE, SALE(shop), .max = MOD_SHOPS_MAX, .target = MOD_TARGET_SHOP,
     .help = "The shops that sell it"},
};

/* The orders of GunFireMode, GunOrigin and GunAmmoSource. */
static const char *const fire_mode_words[] = {"auto", "semi", "burst", NULL};
static const char *const origin_words[] = {"center", "muzzle", NULL};
static const char *const ammo_source_words[] = {"magazine", "internal", "none", NULL};
static const char *const reload_cancel_words[] = {"fire", NULL};

const ModKey mod_part_gun[30] = {
    {"gun.bullet", MOD_KEY_NAME, MOD_UNIT_NONE, GUN(bullet), .target = MOD_TARGET_BULLET, .help = "The bullet. This key makes the item a gun"},
    {"gun.bullet_speed", MOD_KEY_NUMBER, MOD_UNIT_SPEED, GUN(bullet_speed), .min = 0, .max = 100, .flags = MOD_KEY_PLAY, .help = "The speed of the bullet"},
    {"gun.bullet_origin", MOD_KEY_CHOICE, MOD_UNIT_NONE, GUN(bullet_origin), .words = origin_words, .standard = "center",
     .help = "Where the bullet starts. A bullet from the muzzle can start behind a thin wall"},
    {"gun.fire_mode", MOD_KEY_CHOICE, MOD_UNIT_NONE, GUN(fire_mode), .words = fire_mode_words, .standard = "auto",
     .help = "One press fires until the release, one shot, or one burst"},
    {"gun.fire_delay", MOD_KEY_TIME, MOD_UNIT_TIME, GUN(fire_delay), .min = 0, .max = 600, .help = "The time between two shots, or between two bursts"},
    {"gun.trigger_delay", MOD_KEY_TIME, MOD_UNIT_TIME, GUN(trigger_delay), .min = 1, .max = 600, .standard = "2",
     .help = "The time from the press of the trigger to the shot"},
    {"gun.burst_count", MOD_KEY_WHOLE, MOD_UNIT_NONE, GUN(burst_count), .min = 1, .max = 16, .standard = "3", .help = "The shots of a burst"},
    {"gun.burst_delay", MOD_KEY_TIME, MOD_UNIT_TIME, GUN(burst_delay), .min = 1, .max = 600, .standard = "4", .help = "The time between two shots of a burst"},
    {"gun.pellets", MOD_KEY_WHOLE, MOD_UNIT_NONE, GUN(pellets), .min = 1, .max = 16, .standard = "1", .help = "The bullets of one shot. They use one round"},
    {"gun.spread", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(spread), .min = 0, .max = 1, .flags = MOD_KEY_PLAY,
     .help = "How far a shot can go from the line: 0.05 is 5 cm after one meter"},
    {"gun.spread_growth", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(spread_growth), .min = 0, .max = 1, .flags = MOD_KEY_PLAY, .help = "What each shot adds to the spread"},
    {"gun.spread_max", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(spread_max), .min = 0, .max = 1, .flags = MOD_KEY_PLAY, .standard = "1", .help = "The largest spread"},
    {"gun.spread_recovery", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(spread_recovery), .min = 0, .max = 1, .standard = "0.1",
     .help = "How much of the added spread goes away in one second"},
    {"gun.moving_spread_scale", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(moving_spread_scale), .min = 0, .max = 10, .flags = MOD_KEY_PLAY, .standard = "1",
     .help = "The spread of a player that walks or runs. 1 is no change"},
    {"gun.recoil", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(recoil), .min = 0, .max = 1000, .flags = MOD_KEY_PLAY, .standard = "1", .help = "The push on the gun. 1 is normal"},
    {"gun.recoil_up", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(recoil_up), .min = 0, .max = 1000, .flags = MOD_KEY_PLAY, .help = "How much the push turns the muzzle up"},
    {"gun.recoil_side", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(recoil_side), .min = 0, .max = 1000, .flags = MOD_KEY_PLAY,
     .help = "How much the push turns the muzzle to a random side"},
    {"gun.ammo_source", MOD_KEY_CHOICE, MOD_UNIT_NONE, GUN(ammo_source), .flags = MOD_KEY_FIXED, .words = ammo_source_words, .standard = "magazine",
     .help = "Where the rounds are: in a magazine, or in the gun. With none the gun never ends"},
    {"gun.capacity", MOD_KEY_WHOLE, MOD_UNIT_NONE, GUN(capacity), .min = 1, .max = 1000, .standard = "1", .help = "The rounds that an internal gun holds"},
    {"gun.ammo_item", MOD_KEY_NAME, MOD_UNIT_NONE, GUN(ammo_item), .target = MOD_TARGET_ITEM, .flags = MOD_KEY_FIXED, .help = "The item that fills an internal gun"},
    {"gun.reload_time", MOD_KEY_TIME, MOD_UNIT_TIME, GUN(reload_time), .min = 0, .max = 1200, .help = "The time of one load. The gun does not fire in it"},
    {"gun.reload_count", MOD_KEY_WHOLE, MOD_UNIT_NONE, GUN(reload_count), .min = 0, .max = 1000,
     .help = "The rounds of one load of an internal gun. It loads again until it is full. 0 fills the gun in one load"},
    {"gun.reload_cancel", MOD_KEY_WORDS, MOD_UNIT_NONE, GUN(reload_cancel), .words = reload_cancel_words, .max = 1,
     .help = "What stops the load of an internal gun"},
    {"gun.show_ammo", MOD_KEY_BOOL, MOD_UNIT_NONE, GUN(show_ammo), .standard = "false",
     .flags = MOD_KEY_FIXED, .help = "The display shows the number of rounds in the gun, in place of the two texts"},
    {"gun.loaded_text", MOD_KEY_TEXT, MOD_UNIT_NONE, GUN(loaded_text), .flags = MOD_KEY_HIDE | MOD_KEY_FIXED,
     .help = "The text under the name of a gun with rounds. With no key it is +magazine, or +ammo for an internal gun"},
    {"gun.empty_text", MOD_KEY_TEXT, MOD_UNIT_NONE, GUN(empty_text), .flags = MOD_KEY_HIDE | MOD_KEY_FIXED,
     .help = "The text under the name of an empty gun. With no key it is +empty magazine, or +empty ammo for an internal gun"},
    {"gun.view_recoil", MOD_KEY_NUMBER, MOD_UNIT_ANGLE, GUN(view_recoil), .min = 0, .max = 10, .flags = MOD_KEY_PLAY,
     .help = "How many degrees one shot turns the view of the player up, and up to half of it to a random side"},
    {"gun.zoom", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(zoom), .min = 1, .max = 16, .standard = "2", .help = "The zoom while the player aims. The guns of the game have 2"},
    {"gun.zoom_spread_scale", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(zoom_spread_scale), .min = 0, .max = 1, .standard = "1",
     .help = "The spread while the player aims. 1 is no change"},
    {"gun.zoom_overlay", MOD_KEY_FILE, MOD_UNIT_NONE, GUN(zoom_overlay), .target = MOD_TARGET_TEXTURE,
     .help = "The picture over the screen while the player aims. It is a square in the middle, the rest is black, and the gun does not show"},
};

const ModKey mod_part_phone[1] = {
    {"phone.number", MOD_KEY_WHOLE, MOD_UNIT_NONE, PHONE(number), .min = 0, .max = PHONE_NUMBER_MAX, .standard = "0",
     .help = "The number that calls it: 1000 to 9999. 0 gives each phone a number of its own. This key makes the item a phone"},
};

static const char *const unlock_words[] = {KEY_OWNED, NULL};

const ModKey mod_part_key[1] = {
    {"key.unlocks", MOD_KEY_NAMES, MOD_UNIT_NONE, KEY(unlocks), .max = KEY_UNLOCKS_MAX, .target = MOD_TARGET_ENTITY,
     .words = unlock_words, .help = "The vehicles, the doors and the containers that it opens. owned is the one vehicle that the key came with"},
};

/* A client gets both keys: with no money.value it would refuse the record. */
const ModKey mod_part_money[2] = {
    {"money.value", MOD_KEY_WHOLE, MOD_UNIT_NONE, MONEY(value), .min = 0, .max = 1000000,
     .help = "What one piece is worth at the bank. This key makes the item money"},
    {"money.max_stack_size", MOD_KEY_WHOLE, MOD_UNIT_NONE, MONEY(max_stack_size), .min = 1, .max = MONEY_STACK_MAX, .standard = "1",
     .help = "How many pieces one item can hold"},
};

int mod_phone_problem(ModPhone *phone, const ModSeen *seen, char *why, size_t why_size)
{
    char text[16];

    phone->used = mod_seen(seen, "phone.number");
    if (phone->number == 0 || phone->number >= PHONE_NUMBER_MIN)
        return 0;
    snprintf(text, sizeof text, "%d", phone->number);
    message_value(why, why_size, "phone.number", text, "0 or a number from 1000 to 9999");
    return 1;
}

int mod_money_problem(ModMoney *money, const ModSeen *seen, int is_gun, int ammo, char *why, size_t why_size)
{
    money->used = mod_seen(seen, "money.value");
    if (!money->used && mod_seen(seen, "money.max_stack_size"))
        snprintf(why, why_size, "money.max_stack_size: requires money.value");
    else if (money->used && (is_gun || ammo > 0))
        snprintf(why, why_size, "%s: cannot be used with money.value", is_gun ? "gun.bullet" : "ammo");
    else
        return 0;
    return 1;
}

static const char *const direction_words[] = {"both", "front", "back", NULL};

/* The keys that move the door are on the server only, because the clients see the angle in the frame of the prop. */
const ModKey mod_part_door[8] = {
    {"door.hinge", MOD_KEY_VEC3, MOD_UNIT_LENGTH, DOOR(hinge), .min = -16, .max = 16,
     .help = "The place of the hinge, from the center: right, up, back. This key makes the prop a door"},
    {"door.hinge_axis", MOD_KEY_VEC3, MOD_UNIT_NONE, DOOR(hinge_axis), .min = -1, .max = 1, .standard = "0, 1, 0", .flags = MOD_KEY_SERVER,
     .help = "The line that the door turns on: right, up, back. 1, 0, 0 is a hatch"},
    {"door.max_angle", MOD_KEY_NUMBER, MOD_UNIT_ANGLE, DOOR(max_angle), .min = 1, .max = 180, .standard = "90", .flags = MOD_KEY_SERVER,
     .help = "How many degrees it opens"},
    {"door.direction", MOD_KEY_CHOICE, MOD_UNIT_NONE, DOOR(direction), .words = direction_words, .standard = "both", .flags = MOD_KEY_SERVER,
     .help = "The side that it opens to. With both it opens away from the player. The front of a hatch is up"},
    {"door.speed", MOD_KEY_NUMBER, MOD_UNIT_NONE, DOOR(speed), .min = 1, .max = 720, .standard = "180", .flags = MOD_KEY_SERVER | MOD_KEY_PLAY,
     .help = "How many degrees it turns in a second"},
    {"door.spring", MOD_KEY_NUMBER, MOD_UNIT_NONE, DOOR(spring), .min = 0, .max = 10, .flags = MOD_KEY_SERVER | MOD_KEY_PLAY,
     .help = "The force that closes a door that a player pushed. With 0 it stays where it is"},
    {"door.close_delay", MOD_KEY_TIME, MOD_UNIT_TIME, DOOR(close_delay), .min = 1, .max = 60 * 60 * 60, .flags = MOD_KEY_SERVER,
     .help = "The time after which an open door closes by itself. With no key it stays open"},
    {"door.locked", MOD_KEY_BOOL, MOD_UNIT_NONE, DOOR(locked), .standard = "false", .flags = MOD_KEY_SERVER,
     .help = "It starts locked. A key with key.unlocks or action=lock changes it"},
};

int mod_door_problem(ModDoor *door, const ModSeen *seen, char *why, size_t why_size)
{
    const float *axis = door->hinge_axis;
    const char *key = mod_seen_prefix(seen, "door.");

    door->used = mod_seen(seen, "door.hinge");
    if (key == NULL)
        return 0;
    if (!door->used)
        snprintf(why, why_size, "%s: requires door.hinge", key);
    else if (axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2] < 0.01f)
        snprintf(why, why_size, "door.hinge_axis: invalid value \"0, 0, 0\", expected a direction such as 0, 1, 0");
    else
        return 0;
    return 1;
}

const ModKey mod_part_wheel[5] = {
    {"wheel.model", MOD_KEY_FILE, MOD_UNIT_NONE, WHEEL(model), .target = MOD_TARGET_MODEL, .help = "The model of each wheel. It keeps the size of its file"},
    {"wheel.texture", MOD_KEY_FILE, MOD_UNIT_NONE, WHEEL(texture), .target = MOD_TARGET_TEXTURE, .help = "The picture of each wheel"},
    {"wheel.mass", MOD_KEY_NUMBER, MOD_UNIT_MASS, WHEEL(mass), .min = 4, .max = 200, .help = "The weight of one wheel"},
    {"wheel.radius", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, WHEEL(radius), .min = 0.2, .max = 1, .help = "The size of a wheel"},
    {"wheel.ride_height", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, WHEEL(ride_height), .min = -1, .max = 1, .help = "How high the body is"},
};

const ModKey mod_part_drive[1] = {
    {"drive.power", MOD_KEY_NUMBER, MOD_UNIT_NONE, DRIVE(power), .min = 0.1, .max = 4, .flags = MOD_KEY_PLAY, .help = "The engine. 1 is the engine of a normal car"},
};

const ModKey mod_part_look[2] = {
    {"<event>_effect", MOD_KEY_CUSTOM, .target = MOD_TARGET_EFFECT, .expected = "effect or sound name, mod:name, overrosa:name or none",
     .read = entity_look_read_event, .help = "The effect that starts when the event happens"},
    {"point.<name>", MOD_KEY_CUSTOM, .unit = MOD_UNIT_LENGTH, .min = -LOOK_POINT_LIMIT, .max = LOOK_POINT_LIMIT,
     .expected = "three numbers x, y, z from -32m to 32m", .read = entity_look_read_point, .help = "A place on the thing, from its center: right, up, back"},
};

/* The field is the EntityLook too. A type takes this part when the game runs its events on the server. */
const ModKey mod_part_event[1] = {
    {"<event>_action", MOD_KEY_CUSTOM, .flags = MOD_KEY_SERVER, .target = MOD_TARGET_ACTION, .expected = "action name, mod:name or none",
     .read = entity_look_read_action, .help = "The action that runs when the event happens"},
};

/* The field is the LookLoops. */
static const ModList loops = {offsetof(LookLoops, count), offsetof(LookLoops, list), sizeof(LookLoop), LOOK_LOOPS_MAX, "loops", NULL};

const ModKey mod_part_loop[1] = {
    {"loop.<state>", MOD_KEY_FILES, MOD_UNIT_NONE, offsetof(LookLoop, sounds), LOOK_LOOP_SIZE, .max = LOOK_LOOP_SOUNDS, .flags = MOD_KEY_RECORD | MOD_KEY_HIDE,
     .target = MOD_TARGET_SOUND, .list = &loops, .help = "The sounds that go on while the thing is in the state. They play together, each with its own volume and pitch"},
};

const ModKey mod_part_loop_effect[1] = {
    {"loop.<state>", MOD_KEY_FILES, MOD_UNIT_NONE, offsetof(LookLoop, sounds), LOOK_LOOP_SIZE, .max = LOOK_LOOP_SOUNDS, .flags = MOD_KEY_RECORD | MOD_KEY_HIDE | MOD_KEY_GAME,
     .target = MOD_TARGET_EFFECT, .list = &loops, .help = "The sounds and the effects that go on while the thing is in the state. They all play together. An effect goes on by its rate"},
};

int mod_gun_problem(const ModGun *gun, int ammo, char *why, size_t why_size)
{
    if (gun->ammo_source != GUN_AMMO_INTERNAL)
        return 0;
    if (gun->ammo_item[0] == 0)
        snprintf(why, why_size, "gun.ammo_source=internal: requires gun.ammo_item");
    else if (ammo > gun->capacity)
        snprintf(why, why_size, "ammo: %d is more than gun.capacity (%d)", ammo, gun->capacity);
    else
        return 0;
    return 1;
}

static void usual_text(char *text, const char *usual)
{
    if (text[0] == 0)
        snprintf(text, GUN_TEXT_SIZE, "%s", usual);
    else if (mod_name_equal(text, MOD_NONE))
        text[0] = 0;
}

void mod_gun_texts(ModGun *gun)
{
    const int magazine = gun->ammo_source == GUN_AMMO_MAGAZINE;

    usual_text(gun->loaded_text, magazine ? "+magazine" : "+ammo");
    usual_text(gun->empty_text, magazine ? "+empty magazine" : "+empty ammo");
}

int mod_sale_in(const ModSale *sale, const char *label)
{
    const char *at = sale->shop;
    char one[MOD_REF_SIZE];

    while (label[0] != 0 && mod_list_next(&at, one, sizeof one))
        if (mod_name_equal(one, label))
            return 1;
    return 0;
}
