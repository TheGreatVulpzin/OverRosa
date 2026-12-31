/* The parts that more than one type of record can have. A part is a struct in the record and a group of rows of the key table (mod_keys.h).
 * A type takes a part with one line in its list of groups: MOD_PART(mod_part_sale, ItemRecord, sale). */
#ifndef SR_MOD_PARTS_H
#define SR_MOD_PARTS_H

#include "entity_look.h"
#include "mod_keys.h"

/* The sale of a thing: the keys "price" and "shop". The client has them too, because it draws the pages of a shop. */
#define MOD_SHOPS_MAX 4
#define MOD_SHOPS_SIZE 160
#define MOD_PRICE_NOT_SET (-1) /* a vehicle with no key "price" keeps the price of its base */

typedef struct ModSale {
    int price;
    char shop[MOD_SHOPS_SIZE]; /* a list of names: overrosa:guns, toy_store. Empty: no shop sells it */
} ModSale;

/* Say if a shop with this label sells the thing. The label is "overrosa:guns", or the label of a building of a map. */
int mod_sale_in(const ModSale *sale, const char *label);

/* The order of the words of the rows. */
typedef enum GunFireMode { GUN_AUTO, GUN_SEMI, GUN_BURST } GunFireMode;
typedef enum GunOrigin { GUN_FROM_CENTER, GUN_FROM_MUZZLE } GunOrigin;
typedef enum GunAmmoSource { GUN_AMMO_MAGAZINE, GUN_AMMO_INTERNAL, GUN_AMMO_NONE } GunAmmoSource;

#define GUN_EVENTS_SIZE 64

#define GUN_TEXT_SIZE 24

/* The keys "gun.": a thing with a bullet is a gun. A time is in ticks. A spread is a part of the way of the bullet: 0.05 is 5 cm after one meter,
 * so it does not change with the speed of the bullet. */
typedef struct ModGun {
    char bullet[MOD_REF_SIZE]; /* empty: not a gun */
    float bullet_speed;        /* meters for each tick */
    int bullet_origin;         /* GunOrigin */
    int fire_mode;             /* GunFireMode */
    int fire_delay;
    int trigger_delay;
    int burst_count, burst_delay;
    int pellets;
    float spread;
    float spread_growth;   /* for each shot */
    float spread_max;
    float spread_recovery; /* for each second */
    float moving_spread_scale;
    float recoil, recoil_up, recoil_side; /* 1 is normal */
    int ammo_source;           /* GunAmmoSource */
    int capacity;              /* GUN_AMMO_INTERNAL */
    char ammo_item[MOD_REF_SIZE];
    int reload_time;
    int reload_count; /* 0 fills the gun */
    char reload_cancel[GUN_EVENTS_SIZE]; /* a list of events */
    int show_ammo;
    char loaded_text[GUN_TEXT_SIZE], empty_text[GUN_TEXT_SIZE]; /* empty: no text. mod_gun_texts gives the usual ones */
    float view_recoil;       /* degrees */
    float zoom;              /* while the player aims. 1 is the view of a player that walks */
    float zoom_spread_scale;
    char zoom_overlay[MOD_REF_SIZE]; /* a texture */
} ModGun;

/* Say what is wrong with the keys of a gun. Return 1 with a text in "why", or 0. "ammo" is the key "ammo" of the item. */
int mod_gun_problem(const ModGun *gun, int ammo, char *why, size_t why_size);
/* Give a gun with no key for a text the usual text of its ammo source. The value "none" becomes an empty text. */
void mod_gun_texts(ModGun *gun);

/* The keys "wheel." of a vehicle. 0 and an empty text keep the wheel of the base. */
typedef struct ModWheel {
    char model[MOD_REF_SIZE];
    char texture[MOD_REF_SIZE];
    float mass;
    float radius;
    float ride_height;
} ModWheel;

/* The keys "drive." of a vehicle. */
typedef struct ModDrive {
    float power; /* 0 keeps the engine of the base */
} ModDrive;

/* The keys "phone.": a thing with phone.number is a phone. */
#define PHONE_NUMBER_MIN 1000 /* a call starts after the fourth digit */
#define PHONE_NUMBER_MAX 9999
typedef struct ModPhone {
    int number; /* 0: each phone gets a number of its own */
    int used;   /* 1: the record has the part (mod_phone_problem) */
} ModPhone;

/* The keys "key.". */
#define KEY_UNLOCKS_MAX 16
#define KEY_UNLOCKS_SIZE 512
#define KEY_OWNED "owned" /* the word for the one vehicle that the key came with */
typedef struct ModLockKey {
    char unlocks[KEY_UNLOCKS_SIZE]; /* a list of names of items and vehicles, and KEY_OWNED */
} ModLockKey;

/* The keys "money.": a thing with money.value is money. The pieces of a stack are in Item.ammo, and the packet of the display has 8 bits for it. */
#define MONEY_STACK_MAX 255
typedef struct ModMoney {
    int value; /* of one piece */
    int max_stack_size;
    int used;  /* 1: the record has the part (mod_money_problem) */
} ModMoney;

/* The keys "door.": a prop with door.hinge turns on it. */
typedef enum DoorDirection { DOOR_BOTH, DOOR_FRONT, DOOR_BACK } DoorDirection;
typedef struct ModDoor {
    float hinge[3]; /* from the center: right, up, back */
    float hinge_axis[3];
    float max_angle; /* degrees */
    int direction;   /* DoorDirection */
    float speed;     /* degrees for each second */
    float spring;
    int close_delay; /* ticks. 0: it stays open */
    int locked;
    int used; /* 1: the record has the part (mod_door_problem) */
} ModDoor;

/* Say what is wrong with the keys of the part. Return 1 with a text in "why", or 0. They also write "used". "ammo" is the key "ammo" of the item. */
int mod_phone_problem(ModPhone *phone, const ModSeen *seen, char *why, size_t why_size);
int mod_door_problem(ModDoor *door, const ModSeen *seen, char *why, size_t why_size);
int mod_money_problem(ModMoney *money, const ModSeen *seen, int is_gun, int ammo, char *why, size_t why_size);

/* The rows. The number in the brackets lets each type count them. */
extern const ModKey mod_part_sale[2];
extern const ModKey mod_part_gun[30];
extern const ModKey mod_part_phone[1];
extern const ModKey mod_part_key[1];
extern const ModKey mod_part_money[2];
extern const ModKey mod_part_door[8];
extern const ModKey mod_part_wheel[5];
extern const ModKey mod_part_drive[1];
extern const ModKey mod_part_look[2];
extern const ModKey mod_part_event[1];
extern const ModKey mod_part_loop[1];
extern const ModKey mod_part_loop_effect[1]; /* for a thing with a place: a name can be an effect too */

#define MOD_COUNT(rows) ((int)(sizeof(rows) / sizeof(rows)[0]))
#define MOD_PART(rows, record, field) {rows, MOD_COUNT(rows), offsetof(record, field)}
/* The rows of the type itself: their offsets are in the record. */
#define MOD_OWN(rows) {rows, MOD_COUNT(rows), 0}

#endif /* SR_MOD_PARTS_H */
