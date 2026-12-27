/* The containers of the mods. See item_containers.h. */
#include "item_containers.h"

#include <string.h>

#include "actions.h"
#include "events.h"
#include "gun_rules.h"
#include "item_mods.h"
#include "item_mounts.h"
#include "items.h"
#include "sr_runtime.h"

#define TYPES CONTENT_ITEM_TYPES_WIRE
#define CHILDREN 8
/* The game sends Item.phone_line in 2 bits, and a phone uses the first one only. */
#define OPEN_BIT 2

typedef struct Container {
    int slots;
    int has_accepts;
    unsigned accepts[TYPES / 32], rejects[TYPES / 32];
    Condition condition;
    float max_mass, max_item_length;
    int nesting, requires_open, locked;
} Container;

static Container containers[ITEM_CATALOG_PLACES];
static unsigned char slot_sizes[SR_ITEMTYPE_CAPACITY];
static unsigned char is_locked[SR_ITEM_CAPACITY];

static const Container *container_of(int type)
{
    const Container *c = item_mods_entry(type) != NULL ? &containers[mod_type_place(&mod_type_item, type)] : NULL;

    return c != NULL && c->slots > 0 ? c : NULL;
}

static int in_list(const unsigned *list, int type)
{
    return (unsigned)type < TYPES && (list[type / 32] & (1u << (type % 32))) != 0;
}

static void read_list(unsigned *list, const char *names, const char *mod)
{
    char ref[MOD_REF_SIZE];

    while (mod_list_next(&names, ref, sizeof ref)) {
        const int type = item_catalog_resolve(item_mods_catalog(), mod, ref);

        if (type >= 0 && type < TYPES)
            list[type / 32] |= 1u << (type % 32);
    }
}

void item_containers_reload(void)
{
    int i;

    memset(containers, 0, sizeof containers);
    memset(slot_sizes, 1, sizeof slot_sizes);
    for (i = 0; i < ITEM_CATALOG_PLACES; i++) {
        const ItemCatalogEntry *entry = &item_mods_catalog()->entries[i];
        const ModContainer *r = &entry->record.container;
        const int type = mod_type_number(&mod_type_item, i);
        Container *c = &containers[i];

        if (entry->mod[0] == 0)
            continue;
        if ((unsigned)type < SR_ITEMTYPE_CAPACITY && entry->record.slot_size > 0)
            slot_sizes[type] = (unsigned char)entry->record.slot_size;
        c->slots = r->slots;
        c->has_accepts = r->accepts[0] != 0;
        read_list(c->accepts, r->accepts, entry->mod);
        read_list(c->rejects, r->rejects, entry->mod);
        condition_read(r->condition, &c->condition, NULL, 0);
        c->max_mass = r->max_mass;
        c->max_item_length = r->max_item_length;
        c->nesting = r->nesting;
        c->requires_open = r->requires_open;
        c->locked = r->locked;
    }
}

int item_is_container(int type)
{
    return container_of(type) != NULL;
}

int item_is_stored(const Item *it)
{
    return it->parent_item != -1 && it->parent_slot >= CONTAINER_FIRST && item_is_container(sr_items[it->parent_item].type);
}

/* ---- the state ---- */

int item_container_is_open(const Item *it)
{
    const Container *c = container_of(it->type);

    return c != NULL && c->requires_open && (it->phone_line & OPEN_BIT) != 0;
}

int item_container_is_locked(int item)
{
    return item_is_container(sr_items[item].type) && is_locked[item];
}

/* Say if items go in and out now. */
static int is_reachable(int item)
{
    const Container *c = container_of(sr_items[item].type);

    return c != NULL && !is_locked[item] && (!c->requires_open || item_container_is_open(&sr_items[item]));
}

int item_container_open(int item, int open)
{
    Item *it = &sr_items[item];
    const Container *c = container_of(it->type);

    if (c == NULL || !c->requires_open || (open && is_locked[item]) || item_container_is_open(it) == (open != 0))
        return 0;
    it->phone_line = (it->phone_line & ~OPEN_BIT) | (open ? OPEN_BIT : 0);
    createevent_updateiteminfo((uint32_t)item);
    actions_item_event(item, open ? EVENT_OPEN : EVENT_CLOSE);
    return 1;
}

int item_container_lock(int item, int locked)
{
    if (!item_is_container(sr_items[item].type) || is_locked[item] == (locked != 0))
        return 0;
    if (locked)
        item_container_open(item, 0);
    is_locked[item] = locked != 0;
    return 1;
}

void item_container_created(int item)
{
    const Container *c = container_of(sr_items[item].type);

    is_locked[item] = c != NULL && c->locked;
    /* A client keeps the state of the item that had this number before. */
    if (c != NULL && c->requires_open)
        createevent_updateiteminfo((uint32_t)item);
}

int item_container_use(int item)
{
    const Container *c = container_of(sr_items[item].type);

    /* The use key of a gun fires. */
    if (c == NULL || !c->requires_open || sr_itemtypes[sr_items[item].type].is_gun != 0)
        return 0;
    item_container_open(item, !item_container_is_open(&sr_items[item]));
    return 1;
}

/* ---- what an item is ---- */

static int used_slots(const Item *it)
{
    int i, used = 0;

    for (i = 0; i < it->num_children; i++)
        if (item_is_stored(&sr_items[it->children[i]]))
            used += slot_sizes[sr_items[it->children[i]].type];
    return used;
}

int item_is_empty(int item)
{
    const Item *it = &sr_items[item];
    int i;

    /* A piece such as a sight is a part of its gun. */
    for (i = 0; i < it->num_children; i++)
        if (!item_is_piece(&sr_items[it->children[i]]))
            return 0;
    return it->ammo <= 0;
}

int item_is_full(int item)
{
    const Item *it = &sr_items[item];
    const Container *c = container_of(it->type);
    const int most = item_most_uses(it->type);

    return c != NULL ? used_slots(it) >= c->slots : most > 0 && it->ammo >= most;
}

/* The levels stop a table of a plugin that has a circle. No good chain is as long. */
static float mass_with(int item, int depth)
{
    const Item *it = &sr_items[item];
    float mass = it->mass;
    int i;

    for (i = 0; i < it->num_children && depth < 2 * CONTAINER_LEVELS; i++)
        mass += mass_with(it->children[i], depth + 1);
    return mass;
}

float item_whole_mass(int item)
{
    return mass_with(item, 0);
}

static float longest_side(const vec3 *size)
{
    const float most = size->x > size->y ? size->x : size->y;

    return most > size->z ? most : size->z;
}

/* ---- the rules ---- */

/* The containers one in the other, from the item down. */
static int levels_in(int item, int depth)
{
    const Item *it = &sr_items[item];
    int i, most = 0;

    for (i = 0; i < it->num_children && depth < 2 * CONTAINER_LEVELS; i++) {
        const int levels = levels_in(it->children[i], depth + 1);

        most = levels > most ? levels : most;
    }
    return most + item_is_container(it->type);
}

/* The containers one in the other, from the item up. Return CONTAINER_LEVELS when "child" is one of them, so it never goes into itself. */
static int levels_out(int item, int child)
{
    int levels = 0, steps;

    for (steps = 0; item != -1 && steps < 2 * CONTAINER_LEVELS; steps++) {
        if (item == child)
            return CONTAINER_LEVELS;
        levels += item_is_container(sr_items[item].type);
        item = sr_items[item].parent_item;
    }
    return levels;
}

static int nests(int child)
{
    const Container *c = container_of(sr_items[child].type);

    return c == NULL || c->nesting == CONTAINER_NESTS || (c->nesting == CONTAINER_NESTS_EMPTY && item_is_empty(child));
}

static int takes(const Container *c, int parent, int child)
{
    const int type = sr_items[child].type;
    const Item *p = &sr_items[parent];
    float mass = item_whole_mass(child);
    int parent_of = parent;
    int i, steps, human = sr_items[child].parent_human;

    if (in_list(c->rejects, type) || (c->has_accepts && !in_list(c->accepts, type) && sr_itemtypes[type].fits_in[p->type] == 0))
        return 0;
    if (c->max_item_length > 0.0f && longest_side(&sr_itemtypes[type].size) > c->max_item_length)
        return 0;
    for (i = 0; i < p->num_children; i++)
        if (item_is_stored(&sr_items[p->children[i]]))
            mass += item_whole_mass(p->children[i]);
    if (c->max_mass > 0.0f && mass > c->max_mass)
        return 0;
    for (steps = 0; human == -1 && parent_of != -1 && steps < 2 * CONTAINER_LEVELS; steps++) {
        human = sr_items[parent_of].parent_human;
        parent_of = sr_items[parent_of].parent_item;
    }
    return actions_condition_true(&c->condition, human, parent, child);
}

int item_container_place(int parent, int child)
{
    const Item *p = &sr_items[parent];
    const Container *c = container_of(p->type);
    unsigned taken = 0;
    int i;

    if (c == NULL || p->num_children >= CHILDREN || !is_reachable(parent) || used_slots(p) + slot_sizes[sr_items[child].type] > c->slots ||
        !nests(child) || levels_out(parent, child) + levels_in(child, 0) > CONTAINER_LEVELS || !takes(c, parent, child))
        return -1;
    for (i = 0; i < p->num_children; i++)
        taken |= 1u << (sr_items[p->children[i]].parent_slot & 31);
    for (i = CONTAINER_FIRST; i < CONTAINER_FIRST + c->slots; i++)
        if ((taken & (1u << i)) == 0)
            return i;
    return -1;
}

int item_store(int parent, int child)
{
    if (sr_items[child].parent_item != -1 || item_container_place(parent, child) == -1 || !linkitem((uint32_t)parent, (uint32_t)child, -1, 0))
        return 0;
    item_container_open(child, 0);
    item_mount_tell(parent, child, EVENT_STORE);
    return 1;
}

int item_retrieve(int child, int human, int hand)
{
    const int parent = sr_items[child].parent_item;

    if (!item_is_stored(&sr_items[child]) || !is_reachable(parent) || !linkitem((uint32_t)child, UINT32_MAX, human, hand))
        return 0;
    if (human == -1) {
        sr_items[child].pos = sr_items[parent].pos;
        sr_items[child].vel = sr_items[parent].vel;
    }
    item_mount_tell(parent, child, EVENT_RETRIEVE);
    return 1;
}

/* ---- between two rounds ---- */

void item_contents_clear(SavedContents *saved)
{
    saved->count = 0;
    memset(saved->locked, 0, sizeof saved->locked);
}

/* The things on "item". The first level has only the stored ones, because the caller keeps the magazine and the pieces of its item. */
static void save_things(SavedContents *saved, int item, int parent, int (*stays)(int type), int depth)
{
    const Item *it = &sr_items[item];
    int i;

    for (i = 0; i < it->num_children && depth < 2 * CONTAINER_LEVELS; i++) {
        const Item *child = &sr_items[it->children[i]];
        SavedThing *thing = &saved->things[saved->count];

        if ((depth == 0 && !item_is_stored(child)) || !stays(child->type))
            continue;
        if (saved->count == SAVED_THINGS_MAX)
            return;
        thing->type = (short)child->type;
        thing->ammo = (short)child->ammo;
        thing->parent = (short)parent;
        thing->slot = (unsigned char)child->parent_slot;
        thing->locked = is_locked[it->children[i]];
        saved->count++;
        save_things(saved, it->children[i], saved->count - 1, stays, depth + 1);
    }
}

void item_contents_save(SavedContents *saved, int root, int item, int (*stays)(int type))
{
    if ((unsigned)root >= SAVED_ROOTS || !item_is_container(sr_items[item].type))
        return;
    saved->locked[root] = is_locked[item];
    save_things(saved, item, -1 - root, stays, 0);
}

void item_contents_load(const SavedContents *saved, int root, int item)
{
    int made[SAVED_THINGS_MAX], i;

    if ((unsigned)root >= SAVED_ROOTS || !item_is_container(sr_items[item].type))
        return;
    is_locked[item] = saved->locked[root];
    for (i = 0; i < saved->count; i++) {
        const SavedThing *thing = &saved->things[i];
        /* The parent of a thing is always before it in the list. */
        const int parent = thing->parent == -1 - root ? item : thing->parent >= 0 && thing->parent < i ? made[thing->parent] : -1;

        made[i] = -1;
        if (parent == -1 || sr_items[parent].num_children >= CHILDREN)
            continue;
        made[i] = (int)createitem(thing->type, &sr_items[item].pos, NULL, sr_items[item].rot);
        if (made[i] == -1)
            continue; /* The table of the items is full. */
        item_mounts_clear(made[i]);
        sr_items[made[i]].ammo = thing->ammo;
        is_locked[made[i]] = thing->locked;
        item_mount_link(parent, made[i], thing->slot);
        createevent_updateitem((uint32_t)made[i]);
    }
}
