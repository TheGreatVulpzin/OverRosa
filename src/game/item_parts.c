/* The phone, the key and the money of an item. See item_parts.h. */
#include "item_parts.h"

#include <string.h>

#include "item_containers.h"
#include "item_mods.h"
#include "items.h"
#include "sr_runtime.h"
#include "sr_server.h"
#include "prop_mods.h"
#include "props.h"
#include "teams.h"

#define ITEM_TYPES CONTENT_ITEM_TYPES_WIRE
#define OBJECT_TYPES SR_OBJECTTYPE_CAPACITY
#define HANDS 2
#define PHONE_NUMBERS 9000 /* 1000 to 9999 */
/* The game gives its phones the numbers with four equal digits. */
#define PHONE_OF_GAME 1111
/* It has no factor in common with PHONE_NUMBERS, so the numbers come back only after all the others. */
#define PHONE_STEP 2677

typedef struct Unlocks {
    int owned;
    int any_object;
    unsigned char items[ITEM_TYPES], objects[OBJECT_TYPES]; /* a vehicle or a prop */
} Unlocks;

static Unlocks unlocks[ITEM_CATALOG_PLACES];
static int object_keys; /* 1: some key opens a type of vehicle or prop */
static int last_number;

static const ItemRecord *record_of(int type)
{
    const ItemCatalogEntry *entry = type >= 0 ? item_mods_entry(type) : NULL;

    return entry != NULL ? &entry->record : NULL;
}

static const Unlocks *unlocks_of(int type)
{
    return record_of(type) != NULL ? &unlocks[mod_type_place(&mod_type_item, type)] : NULL;
}

/* A name can be the one of an item and the one of a vehicle or a prop. The key then opens both. */
static void read_unlocks(Unlocks *u, const char *names, const char *mod)
{
    char ref[MOD_REF_SIZE];

    while (mod_list_next(&names, ref, sizeof ref)) {
        int item, object;

        if (mod_name_equal(ref, KEY_OWNED)) {
            u->owned = 1;
            continue;
        }
        item = item_catalog_resolve(item_mods_catalog(), mod, ref);
        object = object_mods_resolve(mod, ref);
        if (item >= 0 && item < ITEM_TYPES)
            u->items[item] = 1;
        if (object >= 0 && object < OBJECT_TYPES) {
            u->objects[object] = 1;
            u->any_object = object_keys = 1;
        }
    }
}

void item_parts_reload(void)
{
    int i;

    memset(unlocks, 0, sizeof unlocks);
    object_keys = 0;
    for (i = 0; i < ITEM_CATALOG_PLACES; i++) {
        const ItemCatalogEntry *entry = &item_mods_catalog()->entries[i];

        if (entry->mod[0] != 0)
            read_unlocks(&unlocks[i], entry->record.key.unlocks, entry->mod);
    }
}

/* ---- the phone ---- */

int item_is_phone(int type)
{
    const ItemRecord *r = record_of(type);

    return r != NULL ? r->phone.used : type == ITEM_CELL_PHONE;
}

int item_phone_is_free(int number)
{
    int i;

    if (number % PHONE_OF_GAME == 0 || team_has_phone(number))
        return 0;
    for (i = 0; i < ITEM_CATALOG_PLACES; i++)
        if (item_mods_catalog()->entries[i].mod[0] != 0 && item_mods_catalog()->entries[i].record.phone.number == number)
            return 0;
    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active != 0 && sr_items[i].phone_id == number)
            return 0;
    return 1;
}

static int own_number(void)
{
    int tries, number = 0;

    for (tries = 0; tries < PHONE_NUMBERS; tries++) {
        last_number = (last_number + PHONE_STEP) % PHONE_NUMBERS;
        number = PHONE_NUMBER_MIN + last_number;
        if (item_phone_is_free(number))
            break;
    }
    return number;
}

int item_phone_shown(int item)
{
    const ItemRecord *r = record_of(sr_items[item].type);

    return r != NULL && r->phone.used ? sr_items[item].phone_id : 0;
}

void item_parts_created(int item)
{
    Item *it = &sr_items[item];
    const ItemRecord *r = record_of(it->type);

    if (r == NULL)
        return;
    if (r->phone.used && sr_server)
        it->phone_id = r->phone.number > 0 ? r->phone.number : own_number();
    if (r->money.used)
        it->ammo = 1;
}

/* ---- the key ---- */

int item_key_owns(int type)
{
    const Unlocks *u = unlocks_of(type);

    return u != NULL ? u->owned : type == ITEM_KEY;
}

void item_keys_tick(void)
{
    int i;

    for (i = 0; object_keys && i < SR_ITEM_CAPACITY; i++) {
        const Item *it = &sr_items[i];
        const Unlocks *u = it->active != 0 && it->parent_human != -1 ? unlocks_of(it->type) : NULL;
        const int vehicle = u != NULL && u->any_object ? sr_humans[it->parent_human].vehicle_id : -1;

        if ((unsigned)vehicle < SR_OBJECT_CAPACITY && (unsigned)sr_objects[vehicle].type < OBJECT_TYPES && u->objects[sr_objects[vehicle].type])
            sr_objects[vehicle].key_away = 0;
    }
}

int item_key_fits(int key, int container)
{
    const Unlocks *u = unlocks_of(key);

    return u != NULL && (unsigned)container < ITEM_TYPES && u->items[container] && item_is_container(container);
}

int item_key_opens(int key, int object)
{
    const Unlocks *u = unlocks_of(key);

    return u != NULL && (unsigned)object < SR_OBJECT_CAPACITY && u->objects[sr_objects[object].type];
}

int item_key_use(int item)
{
    const Item *it = &sr_items[item];
    const InventorySlot *other;
    int target;

    if (it->parent_human == -1 || it->parent_slot >= HANDS)
        return 0;
    other = &sr_humans[it->parent_human].inventory[it->parent_slot ^ 1];
    target = other->count > 0 ? other->items[0] : -1;
    if (target != -1 && item_key_fits(it->type, sr_items[target].type))
        return item_container_lock(target, !item_container_is_locked(target));
    target = prop_looked_at(&sr_humans[it->parent_human]);
    return target != -1 && item_key_opens(it->type, target) && prop_lock(target, !prop_is_locked(target));
}

/* ---- the money ---- */

int item_is_money(int type)
{
    const ItemRecord *r = record_of(type);

    return r != NULL && r->money.used;
}

int item_money_most(int type)
{
    return item_is_money(type) ? record_of(type)->money.max_stack_size : 0;
}

int item_money_count(int item)
{
    return item_is_money(sr_items[item].type) ? sr_items[item].ammo : 0;
}

int item_money_value(int item)
{
    return item_is_money(sr_items[item].type) ? record_of(sr_items[item].type)->money.value * sr_items[item].ammo : 0;
}

int item_money_move(int human, int hand)
{
    Human *hu = &sr_humans[human];
    const int from = hu->inventory[hand].items[0];
    Item *it = &sr_items[from];
    const int most = item_money_most(it->type);
    int to, count, room;

    if (!sr_server || most == 0)
        return 0;
    if (hu->inventory[hand ^ 1].count == 0) {
        if (hand != 0 || it->ammo < 2)
            return 0;
        to = (int)createitem(it->type, &it->pos, &it->vel, it->rot);
        if (to == -1)
            return 0;
        linkitem((uint32_t)to, UINT32_MAX, human, hand ^ 1);
        it->ammo--;
        return 1;
    }
    to = hu->inventory[hand ^ 1].items[0];
    room = most - sr_items[to].ammo;
    count = hand == 0 ? 1 : it->ammo;
    if (count > room)
        count = room;
    if (count > it->ammo)
        count = it->ammo;
    if (sr_items[to].type != it->type || count < 1)
        return 0;
    sr_items[to].ammo += count;
    it->ammo -= count;
    if (it->ammo < 1)
        deleteitem(from);
    return 1;
}
