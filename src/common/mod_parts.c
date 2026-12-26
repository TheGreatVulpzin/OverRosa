/* The rows of the parts that more than one type of record can have. See mod_parts.h. */
#include "mod_parts.h"

#define SALE(f) offsetof(ModSale, f), sizeof(((ModSale *)0)->f)
#define GUN(f) offsetof(ModGun, f), sizeof(((ModGun *)0)->f)
#define WHEEL(f) offsetof(ModWheel, f), sizeof(((ModWheel *)0)->f)
#define DRIVE(f) offsetof(ModDrive, f), sizeof(((ModDrive *)0)->f)

const ModKey mod_part_sale[2] = {
    {"price", MOD_KEY_WHOLE, MOD_UNIT_NONE, SALE(price), .min = 0, .max = 1000000, .flags = MOD_KEY_SERVER,
     .help = "The price in each shop"},
    {"shop", MOD_KEY_NAMES, MOD_UNIT_NONE, SALE(shop), .max = MOD_SHOPS_MAX, .flags = MOD_KEY_SERVER, .target = MOD_TARGET_SHOP,
     .help = "The shops that sell it"},
};

const ModKey mod_part_gun[5] = {
    {"gun.bullet", MOD_KEY_NAME, MOD_UNIT_NONE, GUN(bullet), .target = MOD_TARGET_BULLET, .help = "The bullet. This key makes the item a gun"},
    {"gun.bullet_speed", MOD_KEY_NUMBER, MOD_UNIT_SPEED, GUN(bullet_speed), .min = 0, .max = 100, .help = "The speed of the bullet"},
    {"gun.fire_delay", MOD_KEY_TIME, MOD_UNIT_TIME, GUN(fire_delay), .min = 0, .max = 600, .help = "The time between two shots"},
    {"gun.spread", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(spread), .min = 0, .max = 1, .help = "How far a shot can go from the line"},
    {"gun.recoil", MOD_KEY_NUMBER, MOD_UNIT_NONE, GUN(recoil), .min = 0, .max = 10, .standard = "1", .help = "The push on the gun. 1 is normal"},
};

const ModKey mod_part_wheel[5] = {
    {"wheel.model", MOD_KEY_FILE, MOD_UNIT_NONE, WHEEL(model), .target = MOD_TARGET_MODEL, .help = "The model of each wheel. It keeps the size of its file"},
    {"wheel.texture", MOD_KEY_FILE, MOD_UNIT_NONE, WHEEL(texture), .target = MOD_TARGET_TEXTURE, .help = "The picture of each wheel"},
    {"wheel.mass", MOD_KEY_NUMBER, MOD_UNIT_MASS, WHEEL(mass), .min = 4, .max = 200, .help = "The weight of one wheel"},
    {"wheel.radius", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, WHEEL(radius), .min = 0.2, .max = 1, .help = "The size of a wheel"},
    {"wheel.ride_height", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, WHEEL(ride_height), .min = -1, .max = 1, .help = "How high the body is"},
};

const ModKey mod_part_drive[1] = {
    {"drive.power", MOD_KEY_NUMBER, MOD_UNIT_NONE, DRIVE(power), .min = 0.1, .max = 4, .help = "The engine. 1 is the engine of a normal car"},
};

const ModKey mod_part_look[2] = {
    {"<event>_effect", MOD_KEY_CUSTOM, .target = MOD_TARGET_EFFECT, .expected = "effect name, mod:name, overrosa:name or none",
     .read = entity_look_read_event, .help = "The effect that starts when the event happens"},
    {"point.<name>", MOD_KEY_CUSTOM, .unit = MOD_UNIT_LENGTH, .min = -LOOK_POINT_LIMIT, .max = LOOK_POINT_LIMIT,
     .expected = "three numbers x, y, z from -32m to 32m", .read = entity_look_read_point, .help = "A place on the thing, from its center: right, up, back"},
};

int mod_sale_in(const ModSale *sale, const char *label)
{
    const char *at = sale->shop;
    char one[MOD_REF_SIZE];

    while (label[0] != 0 && mod_list_next(&at, one, sizeof one))
        if (mod_name_equal(one, label))
            return 1;
    return 0;
}
