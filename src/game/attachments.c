/* The values of one gun with its pieces. See attachments.h. */
#include "attachments.h"

#include <string.h>

#include "effect_mods.h"
#include "item_mods.h"
#include "item_mounts.h"

/* The guns with the same pieces have the same values. A shooter needs them in each tick, so the last ones stay here. */
#define KEPT 64

typedef struct Kept {
    int used;
    int types[MOUNTS_MAX + 1]; /* the gun, and then the item on each mount or -1 */
    GunValues values;
} Kept;

static Kept kept[KEPT];
static int next_kept;
/* 1: the active mods have an attachment. */
static int any;

void attachments_reload(void)
{
    int i;

    memset(kept, 0, sizeof kept);
    any = 0;
    for (i = 0; i < ITEM_CATALOG_PLACES && !any; i++) {
        const ItemCatalogEntry *entry = &item_mods_catalog()->entries[i];

        any = entry->mod[0] != 0 && mod_attachment_any(&entry->record.attachment);
    }
}

/* The attachment on each mount of an item, or NULL. Return 0 when there is none. */
static int read_pieces(int item, const ItemCatalogEntry *pieces[MOUNTS_MAX])
{
    int on[MOUNTS_MAX], i, count = 0;

    if (!any)
        return 0;
    item_mounts_read(item, on);
    for (i = 0; i < MOUNTS_MAX; i++) {
        pieces[i] = on[i] != -1 ? item_mods_entry(sr_items[on[i]].type) : NULL;
        if (pieces[i] != NULL && !mod_attachment_any(&pieces[i]->record.attachment))
            pieces[i] = NULL;
        count += pieces[i] != NULL;
    }
    return count;
}

static void add_pieces(GunValues *out, int type, const ItemCatalogEntry *const pieces[MOUNTS_MAX])
{
    static const char ops[] = "=*+-";
    const char *mod;
    int i, op, k, unsafe;
    const ItemRecord *record = item_mods_record(type, &mod, &unsafe);
    ModGun gun;

    if (record == NULL)
        return;
    gun = record->gun;
    for (op = 0; ops[op] != 0; op++)
        for (i = 0; i < MOUNTS_MAX; i++)
            if (pieces[i] != NULL)
                mod_changes_apply(&pieces[i]->record.attachment.gun, ops[op], &gun, pieces[i]->mod, pieces[i]->unsafe);
    for (i = 0; i < MOUNTS_MAX; i++)
        unsafe |= pieces[i] != NULL && pieces[i]->unsafe;
    item_mods_gun_values(out, &gun, mod, unsafe);
    for (i = 0; i < MOUNTS_MAX; i++)
        for (k = 0; pieces[i] != NULL && k < pieces[i]->record.attachment.point_count; k++) {
            const LookPoint *p = &pieces[i]->record.attachment.points[k];

            if (!mod_name_equal(p->name, "muzzle"))
                continue;
            out->muzzle.x += p->place[0];
            out->muzzle.y += p->place[1];
            out->muzzle.z += p->place[2];
        }
}

static void type_values(GunValues *out, int type)
{
    const ItemType *t = &sr_itemtypes[type];

    out->rules = *gun_rules(type);
    out->bullet_type = t->bullet_type;
    out->fire_delay = t->fire_delay;
    out->bullet_speed = t->bullet_speed;
    out->spread = t->spread;
    out->muzzle = t->muzzle;
}

void gun_now(int item, GunValues *out)
{
    const ItemCatalogEntry *pieces[MOUNTS_MAX];
    int types[MOUNTS_MAX + 1], i;

    type_values(out, sr_items[item].type);
    if (sr_itemtypes[sr_items[item].type].is_gun == 0 || !read_pieces(item, pieces))
        return;
    types[0] = sr_items[item].type;
    for (i = 0; i < MOUNTS_MAX; i++)
        types[i + 1] = pieces[i] != NULL ? mod_type_number(&mod_type_item, (int)(pieces[i] - item_mods_catalog()->entries)) : -1;
    for (i = 0; i < KEPT; i++)
        if (kept[i].used && memcmp(kept[i].types, types, sizeof types) == 0) {
            *out = kept[i].values;
            return;
        }
    add_pieces(out, types[0], pieces);
    kept[next_kept].used = 1;
    memcpy(kept[next_kept].types, types, sizeof types);
    kept[next_kept].values = *out;
    next_kept = (next_kept + 1) % KEPT;
}

int attachment_effect(int item, const char *event)
{
    const ItemCatalogEntry *pieces[MOUNTS_MAX];
    int i, effect = EFFECT_NOT_SET;

    if (!read_pieces(item, pieces))
        return EFFECT_NOT_SET;
    for (i = 0; i < MOUNTS_MAX; i++) {
        const char *ref = pieces[i] != NULL ? mod_attachment_effect(&pieces[i]->record.attachment, event) : NULL;

        if (ref != NULL)
            effect = effect_mods_find(pieces[i]->mod, ref);
    }
    return effect;
}

const float *item_look_point(int item, const char *name, float room[3])
{
    const ItemCatalogEntry *pieces[MOUNTS_MAX];
    const char *mod;
    int i, k, axis, unsafe;
    const ItemRecord *record = item_mods_record(sr_items[item].type, &mod, &unsafe);
    const float *place = record != NULL ? entity_look_point(&record->look, name) : NULL;
    const ModMount *mount = record != NULL && place == NULL ? mod_mount_find(&record->mounts, name) : NULL;

    if (mount != NULL)
        return mount->place;
    if (place == NULL)
        return NULL;
    memcpy(room, place, 3 * sizeof room[0]);
    if (!read_pieces(item, pieces))
        return room;
    for (i = 0; i < MOUNTS_MAX; i++)
        for (k = 0; pieces[i] != NULL && k < pieces[i]->record.attachment.point_count; k++)
            for (axis = 0; axis < 3 && mod_name_equal(pieces[i]->record.attachment.points[k].name, name); axis++)
                room[axis] += pieces[i]->record.attachment.points[k].place[axis];
    return room;
}
