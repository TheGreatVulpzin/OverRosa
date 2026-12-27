/* The places of an item that hold other items. See item_mounts.h. */
#include "item_mounts.h"

#include <string.h>

#include "actions.h"
#include "events.h"
#include "item_containers.h"
#include "item_mods.h"
#include "items.h"
#include "vectors.h"

#define TYPES CONTENT_ITEM_TYPES_WIRE
#define DEGREE (3.14159265358979 / 180.0)

typedef struct Mount {
    char name[MOD_WORD_SIZE];
    int placed; /* 0: the game has its own place */
    int turned;
    vec3 place;
    vec3 turn[3]; /* the axes of the item, in the axes of the thing that holds it */
    int item;     /* a type, or -1 */
    int locked;
    unsigned accepts[TYPES / 32];
} Mount;

typedef struct Mounts {
    int count;
    Mount list[MOUNTS_MAX];
} Mounts;

static Mounts mounts[ITEM_CATALOG_PLACES];
/* A new item gets no items while it is itself one of the first items of another. */
static int filling;

static const Mounts *mounts_of(int type)
{
    return item_mods_entry(type) != NULL ? &mounts[mod_type_place(&mod_type_item, type)] : NULL;
}

static const Mount *mount_at(int type, int mount)
{
    const Mounts *m = mounts_of(type);

    return m != NULL && mount >= 0 && mount < m->count ? &m->list[mount] : NULL;
}

static void read_mount(Mount *m, const ModMount *r, const char *mod)
{
    const char *at = r->accepts;
    char ref[MOD_REF_SIZE];

    strcpy(m->name, r->name);
    m->placed = 1;
    m->place = (vec3){r->place[0], r->place[1], r->place[2]};
    m->turned = r->rotation[0] != 0.0f || r->rotation[1] != 0.0f || r->rotation[2] != 0.0f;
    if (m->turned) {
        static const vec3 axes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
        int i;

        memcpy(m->turn, axes, sizeof m->turn);
        for (i = 0; i < 3; i++)
            rotateorientation(m->turn, &axes[i], (float)(r->rotation[i] * DEGREE));
    }
    m->locked = r->locked;
    m->item = r->item[0] != 0 ? item_catalog_resolve(item_mods_catalog(), mod, r->item) : -1;
    while (mod_list_next(&at, ref, sizeof ref)) {
        const int type = item_catalog_resolve(item_mods_catalog(), mod, ref);

        if (type >= 0 && type < TYPES)
            m->accepts[type / 32] |= 1u << (type % 32);
    }
}

void item_mounts_reload(void)
{
    int i, k;

    memset(mounts, 0, sizeof mounts);
    for (i = 0; i < ITEM_CATALOG_PLACES; i++) {
        const ItemCatalogEntry *entry = &item_mods_catalog()->entries[i];
        Mounts *m = &mounts[i];

        if (entry->mod[0] == 0)
            continue;
        m->count = 1;
        strcpy(m->list[MAGAZINE_MOUNT].name, MOUNT_MAGAZINE);
        m->list[MAGAZINE_MOUNT].item = -1;
        for (k = 0; k < entry->record.mounts.count; k++) {
            const ModMount *r = &entry->record.mounts.list[k];

            /* The reader keeps one place free for the magazine. */
            if (mod_name_equal(r->name, MOUNT_MAGAZINE))
                read_mount(&m->list[MAGAZINE_MOUNT], r, entry->mod);
            else if (m->count < MOUNTS_MAX)
                read_mount(&m->list[m->count++], r, entry->mod);
        }
    }
}

int item_mount_count(int type)
{
    const Mounts *m = mounts_of(type);

    return m != NULL ? m->count : 1;
}

int item_mount_find(int type, const char *name)
{
    const Mounts *m = mounts_of(type);
    int i;

    if (m == NULL)
        return mod_name_equal(name, MOUNT_MAGAZINE) ? MAGAZINE_MOUNT : -1;
    for (i = 0; i < m->count; i++)
        if (mod_name_equal(m->list[i].name, name))
            return i;
    return -1;
}

int item_mount_takes(int parent, int child, int mount)
{
    const Mount *m = mount_at(parent, mount);
    const ItemCatalogEntry *entry = item_mods_entry(child);

    /* A bag has no magazine. What fits in it goes into the container. */
    if (mount == MAGAZINE_MOUNT && item_is_container(parent) && sr_itemtypes[parent].is_gun == 0 && (m == NULL || !m->placed))
        return 0;
    if (m != NULL && (m->item == child || (child < TYPES && (m->accepts[child / 32] & (1u << (child % 32))) != 0)))
        return 1;
    if (sr_itemtypes[child].fits_in[parent] == 0)
        return 0;
    return mod_name_equal(entry != NULL ? entry->record.fits_mount : MOUNT_MAGAZINE, m != NULL ? m->name : MOUNT_MAGAZINE);
}

int item_mount_free(int parent, int child)
{
    const int type = sr_items[parent].type, count = item_mount_count(type);
    int on[MOUNTS_MAX], i;

    item_mounts_read(parent, on);
    for (i = 0; i < count; i++) {
        if (i != MAGAZINE_MOUNT && (sr_items[child].num_children > 0 || sr_items[parent].parent_item != -1))
            return -1;
        if (on[i] == -1 && item_mount_takes(type, sr_items[child].type, i))
            return i;
    }
    return -1;
}

int item_mount_locked(int type, int mount)
{
    const Mount *m = mount_at(type, mount);

    return m != NULL && m->locked;
}

void item_mounts_read(int item, int on[MOUNTS_MAX])
{
    int i;

    for (i = 0; i < MOUNTS_MAX; i++)
        on[i] = -1;
    if (sr_server) {
        for (i = 0; i < sr_items[item].num_children; i++) {
            const int child = sr_items[item].children[i], slot = sr_items[child].parent_slot;

            if (slot >= 0 && slot < MOUNTS_MAX)
                on[slot] = child;
        }
        return;
    }
    for (i = 0; i < SR_ITEM_CAPACITY; i++) {
        const Item *it = &sr_items[i];

        if (it->active != 0 && it->parent_item == item && it->parent_slot >= 0 && it->parent_slot < MOUNTS_MAX)
            on[it->parent_slot] = i;
    }
}

int item_magazine(const Item *gun)
{
    int i;

    if (item_mount_count(gun->type) < 2 && !item_is_container(gun->type))
        return gun->num_children > 0 ? gun->children[0] : -1;
    for (i = 0; i < gun->num_children; i++)
        if (sr_items[gun->children[i]].parent_slot == MAGAZINE_MOUNT)
            return gun->children[i];
    return -1;
}

int item_is_piece(const Item *it)
{
    return it->parent_item != -1 && it->parent_slot != MAGAZINE_MOUNT && it->parent_slot < MOUNTS_MAX && item_mount_count(sr_items[it->parent_item].type) > 1;
}

int item_mount_place(Item *child, const Item *parent)
{
    const Mount *m = mount_at(parent->type, item_mount_count(parent->type) > 1 ? child->parent_slot : MAGAZINE_MOUNT);
    int i;

    if (m == NULL || !m->placed)
        return 0;
    child->pos = parent->pos;
    scaleaddvectors(&child->pos, &child->pos, &parent->rot[0], m->place.x);
    scaleaddvectors(&child->pos, &child->pos, &parent->rot[1], m->place.y);
    scaleaddvectors(&child->pos, &child->pos, &parent->rot[2], m->place.z);
    for (i = 0; i < 3; i++) {
        child->rot[i] = parent->rot[i];
        if (m->turned) {
            scalevector(&child->rot[i], &parent->rot[0], m->turn[i].x);
            scaleaddvectors(&child->rot[i], &child->rot[i], &parent->rot[1], m->turn[i].y);
            scaleaddvectors(&child->rot[i], &child->rot[i], &parent->rot[2], m->turn[i].z);
        }
    }
    return 1;
}

void item_mount_link(int parent, int child, int mount)
{
    Item *p = &sr_items[parent], *c = &sr_items[child];

    if (p->num_children >= MOUNTS_MAX)
        return;
    p->children[p->num_children++] = child;
    c->parent_item = parent;
    c->parent_slot = mount;
}

/* The game has these two pitches for a magazine. The client tells a piece from a magazine by the pitch, and plays the load effect of the gun only for
 * a magazine (events.c of the client). */
#define PITCH_LOAD 1.0f
#define PITCH_UNLOAD 0.875f
#define PITCH_ATTACH 1.25f
#define PITCH_DETACH 0.75f

/* Only a magazine always has the sound of the game. Any other thing can have an effect of its own in place of it. */
void item_mount_tell(int parent, int child, EntityEvent event)
{
    const int piece = event != EVENT_LOAD && event != EVENT_UNLOAD;
    const float pitch = event == EVENT_LOAD ? PITCH_LOAD : event == EVENT_UNLOAD ? PITCH_UNLOAD
                      : event == EVENT_ATTACH || event == EVENT_STORE ? PITCH_ATTACH : PITCH_DETACH;

    actions_item_event(parent, event);
    if (piece)
        actions_item_event(child, event);
    if (!piece || (!actions_item_shows(parent, event) && !actions_item_shows(child, event)))
        createevent_sound(sr_data_soundlist.magazine, &sr_items[child].pos, 1.0f, pitch);
}

int item_attach(int parent, int child, int mount)
{
    Item *c = &sr_items[child];
    int on[MOUNTS_MAX], first;

    if (parent == child || c->parent_item != -1)
        return 0;
    item_mounts_read(parent, on);
    first = mount == -1 ? item_mount_free(parent, child) : mount;
    if (first < 0 || first >= item_mount_count(sr_items[parent].type) || on[first] != -1 || !item_mount_takes(sr_items[parent].type, c->type, first) ||
        (first != MAGAZINE_MOUNT && (c->num_children > 0 || sr_items[parent].parent_item != -1)))
        return 0;
    if (c->parent_human != -1)
        item_removehumanlink((uint32_t)child, c->parent_human, c->parent_slot);
    item_mount_link(parent, child, first);
    createevent_updateitem((uint32_t)parent);
    createevent_updateitem((uint32_t)child);
    item_mount_tell(parent, child, first == MAGAZINE_MOUNT ? EVENT_LOAD : EVENT_ATTACH);
    return 1;
}

int item_detach(int parent, int mount, int human, int hand)
{
    int on[MOUNTS_MAX];

    item_mounts_read(parent, on);
    if (mount < 0 || mount >= MOUNTS_MAX || on[mount] == -1 || item_mount_locked(sr_items[parent].type, mount) ||
        !linkitem((uint32_t)on[mount], UINT32_MAX, human, hand))
        return 0;
    if (human == -1)
        sr_items[on[mount]].vel = sr_items[parent].vel;
    item_mount_tell(parent, on[mount], mount == MAGAZINE_MOUNT ? EVENT_UNLOAD : EVENT_DETACH);
    return 1;
}

/* A new item of a type on a mount. */
static void add(int item, int type, int mount)
{
    const Item *it = &sr_items[item];
    int made;

    filling = 1;
    made = (int)createitem(type, &it->pos, NULL, it->rot);
    filling = 0;
    if (made == -1)
        return; /* The table of the items is full. */
    item_mount_link(item, made, mount);
    createevent_updateitem((uint32_t)made);
}

void item_mounts_fill(int item)
{
    const Mounts *m = mounts_of(sr_items[item].type);
    int i;

    if (!sr_server || filling || m == NULL)
        return;
    for (i = 0; i < m->count; i++)
        if (m->list[i].item >= 0)
            add(item, m->list[i].item, i);
}

void item_mounts_clear(int item)
{
    int on[MOUNTS_MAX], i;

    item_mounts_read(item, on);
    for (i = 0; i < MOUNTS_MAX; i++)
        if (on[i] != -1)
            deleteitem(on[i]);
}

void item_pieces_save(int item, SavedPieces *out)
{
    int on[MOUNTS_MAX], i;

    item_mounts_read(item, on);
    for (i = 0; i < MOUNTS_MAX; i++)
        out->types[i] = (short)(on[i] != -1 && item_is_piece(&sr_items[on[i]]) ? sr_items[on[i]].type : -1);
}

void item_pieces_load(int item, const SavedPieces *saved)
{
    const int type = sr_items[item].type;
    int i;

    for (i = 1; i < item_mount_count(type); i++)
        if (saved->types[i] >= 0 && item_mount_takes(type, saved->types[i], i))
            add(item, saved->types[i], i);
}
