/* The containers of the mods. See item_containers.h. */
#include "item_containers.h"

#include <string.h>

#include "actions.h"
#include "events.h"
#include "gun_rules.h"
#include "item_mods.h"
#include "item_mounts.h"
#include "items.h"
#include "prop_mods.h"
#include "props.h"
#include "sr_runtime.h"
#include "statuses.h"

#define TYPES CONTENT_ITEM_TYPES_WIRE
/* The game sends Item.phone_line in 2 bits, and only a phone of the game uses it, so the two bits of a container are free. */
#define LOCKED_BIT 1
#define OPEN_BIT 2

typedef struct Container {
    int slots;
    int has_accepts;
    unsigned accepts[TYPES / 32], rejects[TYPES / 32];
    Condition condition;
    float max_mass, max_item_length;
    int nesting, requires_open, locked;
} Container;

static Container containers[ITEM_CATALOG_PLACES], chests[CONTENT_NEW_PROP_TYPES];
static unsigned char slot_sizes[SR_ITEMTYPE_CAPACITY];
static unsigned char is_locked[SR_ITEM_CAPACITY];

static const Container *container_of(int type)
{
    const Container *c = item_mods_entry(type) != NULL ? &containers[mod_type_place(&mod_type_item, type)] : NULL;

    return c != NULL && c->slots > 0 ? c : NULL;
}

/* The storage of a chest has the rules of its prop. */
static const Container *container_in(const Item *it)
{
    const int object = item_storage_object(it), type = object != -1 ? sr_objects[object].type : -1;
    const PropRecord *r = prop_mods_record(type);

    if (it->type != CONTENT_ITEM_TYPE_STORAGE)
        return container_of(it->type);
    return r != NULL && r->container.slots > 0 ? &chests[type - CONTENT_PROP_TYPES_BASE] : NULL;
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

static void read_container(Container *c, const ModContainer *r, const char *mod)
{
    memset(c, 0, sizeof *c);
    c->slots = r->slots;
    c->has_accepts = r->accepts[0] != 0;
    read_list(c->accepts, r->accepts, mod);
    read_list(c->rejects, r->rejects, mod);
    condition_read(r->condition, &c->condition, NULL, 0);
    condition_find_names(&c->condition, mod, actions_condition_name);
    c->max_mass = r->max_mass;
    c->max_item_length = r->max_item_length;
    c->nesting = r->nesting;
    c->requires_open = r->requires_open;
    c->locked = r->locked;
}

void item_storage_reload(void)
{
    ItemType *t = &sr_itemtypes[CONTENT_ITEM_TYPE_STORAGE];
    int i;

    memset(t, 0, sizeof *t);
    t->mass = 1.0f;
    t->inv_inertia.x = t->inv_inertia.y = t->inv_inertia.z = 1.0f;
    for (i = 0; i < CONTENT_NEW_PROP_TYPES; i++)
        read_container(&chests[i], &prop_mods_catalog()->entries[i].record.container, prop_mods_catalog()->entries[i].mod);
}

void item_containers_reload(void)
{
    int i;

    memset(containers, 0, sizeof containers);
    memset(slot_sizes, 1, sizeof slot_sizes);
    for (i = 0; i < ITEM_CATALOG_PLACES; i++) {
        const ItemCatalogEntry *entry = &item_mods_catalog()->entries[i];
        const int type = mod_type_number(&mod_type_item, i);

        if (entry->mod[0] == 0)
            continue;
        if ((unsigned)type < SR_ITEMTYPE_CAPACITY && entry->record.slot_size > 0)
            slot_sizes[type] = (unsigned char)entry->record.slot_size;
        read_container(&containers[i], &entry->record.container, entry->mod);
    }
}

int item_is_container(int type)
{
    return type == CONTENT_ITEM_TYPE_STORAGE || container_of(type) != NULL;
}

int item_container_has_lid(int type)
{
    const Container *c = container_of(type);

    return c != NULL && c->requires_open;
}

int item_container_slots(int type)
{
    const Container *c = container_of(type);

    return c != NULL ? c->slots : 0;
}

int item_is_stored(const Item *it)
{
    return it->parent_item != -1 && it->parent_slot >= CONTAINER_SLOT && item_is_container(sr_items[it->parent_item].type);
}

/* ---- the state ---- */

/* Each stored item knows its neighbors, so a container has no limit of its own. A place that is not in use has any value: item_container_created
 * empties the list of a new item. */
typedef struct Contents {
    int last;          /* of a container */
    int before, after; /* of a stored item */
    unsigned mark;     /* the order on a client */
} Contents;

static Contents contents[SR_ITEM_CAPACITY];
static unsigned marks;

int item_container_is_open(const Item *it)
{
    const Container *c = container_in(it);

    return c != NULL && c->requires_open && (it->phone_line & OPEN_BIT) != 0;
}

int item_container_is_locked(int item)
{
    if (!item_is_container(sr_items[item].type))
        return 0;
    return sr_server ? is_locked[item] : (sr_items[item].phone_line & LOCKED_BIT) != 0;
}

/* ---- the storage of a chest ---- */

int item_storage_make(int object)
{
    const Object *o = &sr_objects[object];
    const int item = (int)createitem(CONTENT_ITEM_TYPE_STORAGE, &o->pos, NULL, o->rot);

    if (item == -1)
        return -1;
    sr_items[item].info = object;
    sr_items[item].at_rest = 1;
    item_container_created(item);
    createevent_updateiteminfo((uint32_t)item);
    return item;
}

int item_storage_object(const Item *it)
{
    return it->active != 0 && it->type == CONTENT_ITEM_TYPE_STORAGE && (unsigned)it->info < SR_OBJECT_CAPACITY ? it->info : -1;
}

int item_storage_find(int object)
{
    int i;

    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (item_storage_object(&sr_items[i]) == object)
            return i;
    return -1;
}

int item_is_loose(const Item *it)
{
    return it->active != 0 && it->parent_human == -1 && it->parent_item == -1 && it->type != CONTENT_ITEM_TYPE_STORAGE;
}

/* A player that tries a locked container hears it (locked_effect, locked_action). */
static int is_shut(int item)
{
    if (!item_container_is_locked(item))
        return 0;
    actions_item_event(item, EVENT_LOCKED);
    return 1;
}

int item_container_is_reachable(int item)
{
    const Container *c = container_in(&sr_items[item]);

    return c != NULL && !is_locked[item] && (!c->requires_open || item_container_is_open(&sr_items[item]));
}

int item_container_open(int item, int open)
{
    Item *it = &sr_items[item];
    const Container *c = container_in(it);

    if (c == NULL || !c->requires_open || (open && is_locked[item]) || item_container_is_open(it) == (open != 0))
        return 0;
    it->phone_line = (it->phone_line & ~OPEN_BIT) | (open ? OPEN_BIT : 0);
    createevent_updateiteminfo((uint32_t)item);
    actions_item_event(item, open ? EVENT_OPEN : EVENT_CLOSE);
    return 1;
}

/* Lock or unlock with no other effect. The client gets the bit with the next update of the item. */
static void set_locked(int item, int locked)
{
    is_locked[item] = locked != 0;
    if (container_of(sr_items[item].type) != NULL)
        sr_items[item].phone_line = (sr_items[item].phone_line & ~LOCKED_BIT) | (locked ? LOCKED_BIT : 0);
}

int item_container_lock(int item, int locked)
{
    if (!item_is_container(sr_items[item].type) || is_locked[item] == (locked != 0))
        return 0;
    if (locked)
        item_container_open(item, 0);
    set_locked(item, locked);
    createevent_updateiteminfo((uint32_t)item);
    return 1;
}

void item_container_created(int item)
{
    const Container *c = container_in(&sr_items[item]);

    contents[item].last = -1;
    set_locked(item, c != NULL && c->locked);
    /* A client keeps the state of the item that had this number before. */
    if (c != NULL && (c->requires_open || c->locked))
        createevent_updateiteminfo((uint32_t)item);
}

int item_container_use(int item)
{
    const Container *c = container_in(&sr_items[item]);

    /* The use key of a gun fires. */
    if (c == NULL || !c->requires_open || sr_itemtypes[sr_items[item].type].is_gun != 0)
        return 0;
    if (!is_shut(item))
        item_container_open(item, !item_container_is_open(&sr_items[item]));
    return 1;
}

/* ---- the contents ---- */

void item_contents_add(int parent, int child)
{
    Contents *in = &contents[parent];

    contents[child].before = in->last;
    contents[child].after = -1;
    if (in->last != -1)
        contents[in->last].after = child;
    in->last = child;
    item_contents_mark(child);
    sr_items[child].parent_item = parent;
    sr_items[child].parent_slot = CONTAINER_SLOT;
}

void item_contents_remove(int child)
{
    const Contents *c = &contents[child];
    Contents *in = &contents[sr_items[child].parent_item];

    if (c->after != -1)
        contents[c->after].before = c->before;
    else
        in->last = c->before;
    if (c->before != -1)
        contents[c->before].after = c->after;
    sr_items[child].parent_item = -1;
}

int item_contents_last(int item)
{
    return sr_server && item_is_container(sr_items[item].type) ? contents[item].last : -1;
}

int item_contents_before(int child)
{
    return contents[child].before;
}

void item_contents_mark(int child)
{
    contents[child].mark = ++marks;
}

int item_contents_list(int item, int *out, int most)
{
    int i, k, count = 0;

    for (i = 0; i < SR_ITEM_CAPACITY && count < most; i++) {
        const Item *it = &sr_items[i];

        if (it->active == 0 || it->parent_item != item || !item_is_stored(it))
            continue;
        for (k = count++; k > 0 && contents[out[k - 1]].mark > contents[i].mark; k--)
            out[k] = out[k - 1];
        out[k] = i;
    }
    return count;
}

/* The things on the mounts of an item, and then the ones in it. */
typedef struct Walk {
    const Item *item;
    int place, stored;
} Walk;

static Walk walk(int item)
{
    Walk w = {&sr_items[item], 0, item_contents_last(item)};

    return w;
}

static int walk_next(Walk *w)
{
    const int stored = w->stored;

    if (w->place < w->item->num_children)
        return w->item->children[w->place++];
    if (stored != -1)
        w->stored = contents[stored].before;
    return stored;
}

/* ---- what an item is ---- */

static int used_slots(int item)
{
    int i, used = 0;

    for (i = item_contents_last(item); i != -1; i = contents[i].before)
        used += slot_sizes[sr_items[i].type];
    return used;
}

int item_is_empty(int item)
{
    Walk w = walk(item);
    int child;

    /* A piece such as a sight is a part of its gun. */
    while ((child = walk_next(&w)) != -1)
        if (!item_is_piece(&sr_items[child]))
            return 0;
    return sr_items[item].ammo <= 0;
}

int item_is_full(int item)
{
    const Item *it = &sr_items[item];
    const Container *c = container_in(it);
    const int most = item_most_uses(it->type);

    return c != NULL ? used_slots(item) >= c->slots : most > 0 && it->ammo >= most;
}

int item_container_hud(int item)
{
    return is_locked[item] ? CONTAINER_HUD_LOCKED : used_slots(item);
}

/* The levels stop a table of a plugin that has a circle. No good chain is as long. */
static float mass_with(int item, int depth)
{
    Walk w = walk(item);
    float mass = sr_items[item].mass;
    int child;

    while (depth < 2 * CONTAINER_LEVELS && (child = walk_next(&w)) != -1)
        mass += mass_with(child, depth + 1);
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
    Walk w = walk(item);
    int child, most = 0;

    while (depth < 2 * CONTAINER_LEVELS && (child = walk_next(&w)) != -1) {
        const int levels = levels_in(child, depth + 1);

        most = levels > most ? levels : most;
    }
    return most + item_is_container(sr_items[item].type);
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
    const Container *c = container_in(&sr_items[child]);

    return c == NULL || c->nesting == CONTAINER_NESTS || (c->nesting == CONTAINER_NESTS_EMPTY && item_is_empty(child));
}

static int takes(const Container *c, int parent, int child)
{
    const int type = sr_items[child].type;
    float mass = item_whole_mass(child);
    int parent_of = parent;
    int i, steps, human = sr_items[child].parent_human;

    if (in_list(c->rejects, type) || (c->has_accepts && !in_list(c->accepts, type) && sr_itemtypes[type].fits_in[sr_items[parent].type] == 0))
        return 0;
    if (c->max_item_length > 0.0f && longest_side(&sr_itemtypes[type].size) > c->max_item_length)
        return 0;
    for (i = item_contents_last(parent); i != -1; i = contents[i].before)
        mass += item_whole_mass(i);
    if (c->max_mass > 0.0f && mass > c->max_mass)
        return 0;
    for (steps = 0; human == -1 && parent_of != -1 && steps < 2 * CONTAINER_LEVELS; steps++) {
        human = sr_items[parent_of].parent_human;
        parent_of = sr_items[parent_of].parent_item;
    }
    return actions_condition_true(&c->condition, human, parent, child);
}

int item_container_takes(int parent, int child)
{
    const Container *c = container_in(&sr_items[parent]);

    return c != NULL && item_container_is_reachable(parent) && used_slots(parent) + slot_sizes[sr_items[child].type] <= c->slots && nests(child) &&
           levels_out(parent, child) + levels_in(child, 0) <= CONTAINER_LEVELS && takes(c, parent, child);
}

int item_store(int parent, int child)
{
    if (!item_is_container(sr_items[parent].type) || sr_items[child].parent_item != -1 || is_shut(parent) || !linkitem((uint32_t)parent, (uint32_t)child, -1, 0))
        return 0;
    item_container_open(child, 0);
    item_mount_tell(parent, child, EVENT_STORE);
    return 1;
}

int item_retrieve(int child, int human, int hand)
{
    const int parent = sr_items[child].parent_item;

    if (!item_is_stored(&sr_items[child]) || is_shut(parent) || !item_container_is_reachable(parent) || !linkitem((uint32_t)child, UINT32_MAX, human, hand))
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

static void save_things(SavedContents *saved, int item, int parent, int (*stays)(int type), int depth);

static void save_thing(SavedContents *saved, int item, int parent, int (*stays)(int type), int depth)
{
    const Item *it = &sr_items[item];
    SavedThing *thing = &saved->things[saved->count];

    if (saved->count == SAVED_THINGS_MAX || !stays(it->type))
        return;
    thing->type = (short)it->type;
    thing->ammo = (short)it->ammo;
    thing->parent = (short)parent;
    thing->slot = (unsigned char)it->parent_slot;
    thing->locked = is_locked[item];
    save_things(saved, item, saved->count++, stays, depth + 1);
}

/* The things on "item" and in it. On the first level only the ones in it count, because the caller keeps the magazine and the pieces of its item. */
static void save_things(SavedContents *saved, int item, int parent, int (*stays)(int type), int depth)
{
    const Item *it = &sr_items[item];
    int i, first = item_contents_last(item);

    if (depth >= 2 * CONTAINER_LEVELS)
        return;
    for (i = 0; i < it->num_children && depth > 0; i++)
        save_thing(saved, it->children[i], parent, stays, depth);
    while (first != -1 && contents[first].before != -1)
        first = contents[first].before;
    for (; first != -1; first = contents[first].after)
        save_thing(saved, first, parent, stays, depth);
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
    set_locked(item, saved->locked[root]);
    createevent_updateiteminfo((uint32_t)item);
    for (i = 0; i < saved->count; i++) {
        const SavedThing *thing = &saved->things[i];
        /* The parent of a thing is always before it in the list. */
        const int parent = thing->parent == -1 - root ? item : thing->parent >= 0 && thing->parent < i ? made[thing->parent] : -1;

        made[i] = -1;
        if (parent == -1)
            continue;
        made[i] = (int)createitem(thing->type, &sr_items[item].pos, NULL, sr_items[item].rot);
        if (made[i] == -1)
            continue; /* The table of the items is full. */
        item_mounts_clear(made[i]);
        sr_items[made[i]].ammo = thing->ammo;
        if (item_is_container(thing->type)) {
            set_locked(made[i], thing->locked);
            createevent_updateiteminfo((uint32_t)made[i]);
        }
        if (thing->slot == CONTAINER_SLOT)
            item_contents_add(parent, made[i]);
        else
            item_mount_link(parent, made[i], thing->slot);
        createevent_updateitem((uint32_t)made[i]);
    }
}
