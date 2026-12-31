/* The keys of an item type. See item_records.h. */
#include "item_records.h"

#include <stdio.h>
#include <string.h>

#include "content_limits.h"

#define FIELD(f) offsetof(ItemRecord, f), sizeof(((ItemRecord *)0)->f)

static const char *const hold_words[] = {"rifle", "pistol", NULL};

/* The limits are wide enough for a real item and small enough that a wrong number cannot break the physics. */
static const ModKey own[] = {
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The name that a player sees. With no key it is the name of the section"},
    {"mass", MOD_KEY_NUMBER, MOD_UNIT_MASS, FIELD(mass), .min = 0.001, .max = 1000, .flags = MOD_KEY_PLAY | MOD_KEY_NEEDED, .help = "The weight"},
    {"size", MOD_KEY_VEC3, MOD_UNIT_LENGTH, FIELD(size), .min = 0.001, .max = 32, .flags = MOD_KEY_NEEDED, .help = "Width, height, length"},
    {"model", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(model), .flags = MOD_KEY_GAME, .target = MOD_TARGET_MODEL,
     .help = "The model. A model of the game also brings its picture"},
    {"texture", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(texture), .target = MOD_TARGET_TEXTURE, .help = "The picture of the model"},
    {"hold_type", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(hold_type), .words = hold_words, .standard = "rifle",
     .help = "How the hands hold a gun: two hands or one hand"},
    {"ammo", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(ammo), .min = 0, .max = 1000, .help = "The rounds of a magazine, the rounds in a new gun with gun.ammo_source=internal, or the uses of the thing"},
    {"keep_when_empty", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(keep_when_empty), .standard = "false", .flags = MOD_KEY_SERVER,
     .help = "An item with no use left stays, and an action with consume=true fails. With false the item goes away"},
    {"fits_in", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(fits_in), .max = ITEM_FITS_MAX, .target = MOD_TARGET_ITEM, .help = "The items that this item goes into"},
    {"fits_mount", MOD_KEY_POINT, MOD_UNIT_NONE, FIELD(fits_mount), .standard = MOUNT_MAGAZINE, .expected = "the name of a mount",
     .help = "The mount that it goes on, on each item of fits_in"},
    {"slot_size", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(slot_size), .min = 1, .max = CONTAINER_SLOTS_MAX, .standard = "1", .flags = MOD_KEY_SERVER,
     .help = "How many slots of a container it takes"},
};

static const ModKeyGroup groups[] = {
    MOD_OWN(own),
    MOD_PART(mod_part_gun, ItemRecord, gun),
    MOD_PART(mod_part_look, ItemRecord, look),
    MOD_PART(mod_part_event, ItemRecord, look),
    MOD_PART(mod_part_loop_effect, ItemRecord, loops),
    MOD_PART(mod_part_states, ItemRecord, states),
    MOD_PART(mod_part_mount, ItemRecord, mounts),
    MOD_PART(mod_part_attachment, ItemRecord, attachment),
    MOD_PART(mod_part_container, ItemRecord, container),
    MOD_PART(mod_part_phone, ItemRecord, phone),
    MOD_PART(mod_part_key, ItemRecord, key),
    MOD_PART(mod_part_money, ItemRecord, money),
    MOD_PART(mod_part_sale, ItemRecord, sale),
};

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    ItemRecord *r = data;
    const char *gun_key = mod_seen_prefix(seen, "gun.");

    if (mod_name_equal(r->gun.bullet, MOD_NONE))
        r->gun.bullet[0] = 0;
    if (gun_key == NULL && mod_seen(seen, "hold_type"))
        gun_key = "hold_type";
    if (gun_key != NULL && r->gun.bullet[0] == 0 && !mod_seen(seen, "gun.bullet")) {
        snprintf(why, why_size, "%s: requires gun.bullet", gun_key);
        return 0;
    }
    if (mod_name_equal(r->gun.ammo_item, MOD_NONE))
        r->gun.ammo_item[0] = 0;
    if (r->gun.bullet[0] != 0 && mod_gun_problem(&r->gun, r->ammo, why, why_size))
        return 0;
    if (r->gun.bullet[0] != 0)
        mod_gun_texts(&r->gun);
    if (r->keep_when_empty && r->ammo == 0) {
        snprintf(why, why_size, "keep_when_empty: requires ammo");
        return 0;
    }
    if (!entity_look_check(&r->look, ITEM_EVENTS, why, why_size) || !mod_states_check(&r->states, &r->look, &r->loops, ITEM_STATES, why, why_size) ||
        !mod_attachment_check(&r->attachment, ITEM_OWN_EVENTS, why, why_size))
        return 0;
    /* The mount of the magazine is there with no key. */
    if (r->mounts.count == MOUNTS_MAX && mod_mount_find(&r->mounts, MOUNT_MAGAZINE) == NULL) {
        snprintf(why, why_size, "too many mounts (max %d with mount.magazine)", MOUNTS_MAX);
        return 0;
    }
    if (mod_container_problem(&r->container, seen, why, why_size) || mod_phone_problem(&r->phone, seen, why, why_size) ||
        mod_money_problem(&r->money, seen, r->gun.bullet[0] != 0, r->ammo, why, why_size))
        return 0;
    if (r->title[0] == 0)
        snprintf(r->title, sizeof r->title, "%.*s", MOD_TITLE_SIZE - 1, r->name);
    return 1;
}

const ModType mod_type_item = {
    .name = "item", .record_size = sizeof(ItemRecord), .max_sections = 1024, .max_records = CONTENT_NEW_ITEM_TYPES, .first_number = CONTENT_ITEM_TYPES_BASE,
    .game = MOD_TARGET_ITEM, .game_count = CONTENT_ITEM_TYPES_BASE, .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish, .stand_in = "mass=1\nsize=0.2, 0.2, 0.2\n",
    .help = "An item: a gun, a magazine or a thing for the hands",
};
