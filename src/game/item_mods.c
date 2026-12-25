/* The item types that the mods add: the records with type=item go into the item type table, after the 27 types of the base.
 *
 * The server and the client read the same records file, so the same number names the same type on both sides (item_catalog.h). The base types never
 * change. The bullets of the mods go into the table of the bullets in the same way. The table holds CONTENT_ITEM_TYPES records, and the new types use
 * the places from CONTENT_ITEM_TYPES_BASE to CONTENT_ITEM_TYPES_WIRE.
 */
#include "item_mods.h"

#include <stdio.h>
#include <string.h>

#include "bullets.h"
#include "mod_files.h"
#include "sr_runtime.h"

#define RECOIL_SCALE 0.25
#define RELOAD_REACH 4.0

typedef struct Visual {
    int model, texture;
    const vec3 *magazine; /* the point of a gun, or NULL */
    vec3 magazine_place;
} Visual;

static ItemCatalog catalog;
static BulletCatalog bullets;
static Visual visual[CONTENT_NEW_ITEM_TYPES];
static int applied, applied_bullets;

/* The inverse of the moment of inertia of a box of mass 3 around each axis (as setupitemtypes does). */
static float box_inverse(float a, float b)
{
    return (float)(1.0 / (((double)a * a + (double)b * b) / 3.0));
}

/* Copy a point of a record. A record with no such point gives the center. */
static int take_point(vec3 *out, const EntityLook *look, const char *name)
{
    const float *place = entity_look_point(look, name);

    out->x = place != NULL ? place[0] : 0.0f;
    out->y = place != NULL ? place[1] : 0.0f;
    out->z = place != NULL ? place[2] : 0.0f;
    return place != NULL;
}

static void fill(ItemType *t, const ItemRecord *r, const char *mod)
{
    int k;

    strcpy(t->name, r->title);
    t->price = r->sale.price;
    t->mass = r->mass;
    t->is_gun = r->gun.bullet[0] != 0;
    t->one_handed = r->hold_type == ITEM_HOLD_PISTOL;
    t->fire_delay = r->gun.fire_delay;
    t->bullet_type = 0;
    if (t->is_gun) {
        const int bullet = bullet_catalog_resolve(&bullets, mod, r->gun.bullet);

        /* A gun with a bullet that is not there shoots the first bullet of the game. */
        t->bullet_type = bullet >= 0 ? bullet : 0;
    }
    t->ammo = r->ammo;
    t->bullet_speed = r->gun.bullet_speed;
    t->spread = r->gun.spread;
    take_point(&t->muzzle, &r->look, "muzzle");
    take_point(&t->grip, &r->look, "grip");
    t->size.x = r->size[0];
    t->size.y = r->size[1];
    t->size.z = r->size[2];
    for (k = 0; k < 4; k++)
        t->shape[k] = 0.0f;
    /* The product stays in a double register. Only the last store rounds. */
    t->recoil = (float)((double)bullettype_get(t->bullet_type)->mass * r->gun.bullet_speed * RECOIL_SCALE);
    t->inv_inertia.x = box_inverse(t->size.y, t->size.z);
    t->inv_inertia.y = box_inverse(t->size.x, t->size.z);
    t->inv_inertia.z = box_inverse(t->size.x, t->size.y);
}

/* Fill the fits_in row of a new type from the list of its record. A name that gives no type is left out. */
static void resolve_fits_in(int index)
{
    const ItemCatalogEntry *entry = &catalog.entries[index];
    ItemType *t = &sr_itemtypes[CONTENT_ITEM_TYPES_BASE + index];
    const char *at = entry->record.fits_in;
    char ref[MOD_REF_SIZE];

    while (mod_list_next(&at, ref, sizeof ref)) {
        const int parent = item_catalog_resolve(&catalog, entry->mod, ref);

        if (parent >= 0 && parent < SR_ITEMTYPE_CAPACITY)
            t->fits_in[parent] = 1;
    }
}

static void load_bullets(const char *text, size_t length)
{
    int i;

    for (i = 0; i < applied_bullets; i++)
        bullettype_set_mod(i, NULL);
    bullet_catalog_build(&bullets, text, length);
    for (i = 0; i < bullets.count; i++) {
        const BulletRecord *r = &bullets.entries[i].record;
        BulletType bullet = {0};

        if (bullets.entries[i].mod[0] == 0)
            continue;
        bullet.mass = r->mass;
        bullet.drag = r->drag;
        bullet.caliber = r->caliber;
        bullet.length = r->length;
        bullet.unk_14 = 1.5f; /* the value of the base types */
        bullettype_set_mod(i, &bullet);
    }
    applied_bullets = bullets.count;
}

int item_mods_reload(void)
{
    size_t length;
    const char *text;
    int i, previous = applied;

    /* A build with the original tables has no room for new types. */
    if (SR_ITEMTYPE_CAPACITY < CONTENT_ITEM_TYPES_WIRE)
        return 0;
    /* Take the old types away first: a mod that stops must not leave its types in the table. */
    for (i = 0; i < previous; i++)
        memset(&sr_itemtypes[CONTENT_ITEM_TYPES_BASE + i], 0, sizeof sr_itemtypes[0]);
    memset(visual, 0, sizeof visual);
    applied = 0;
    text = mod_files_records(&length);
    load_bullets(text, length);
    item_catalog_build(&catalog, text, length);
    for (i = 0; i < catalog.count; i++) {
        const ItemCatalogEntry *entry = &catalog.entries[i];

        visual[i].model = visual[i].texture = -1;
        if (entry->mod[0] == 0)
            continue;
        fill(&sr_itemtypes[CONTENT_ITEM_TYPES_BASE + i], &entry->record, entry->mod);
        visual[i].model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.model);
        visual[i].texture = mod_file_number(ASSET_KIND_TEXTURE, entry->mod, entry->record.texture);
        visual[i].magazine = take_point(&visual[i].magazine_place, &entry->record.look, "magazine") ? &visual[i].magazine_place : NULL;
    }
    for (i = 0; i < catalog.count; i++)
        resolve_fits_in(i);
    applied = catalog.count;
    return applied;
}

const BulletCatalog *item_mods_bullets(void)
{
    return &bullets;
}

const ItemCatalog *item_mods_catalog(void)
{
    return &catalog;
}

int item_mods_find(const char *mod, const char *name)
{
    return item_catalog_find(&catalog, mod, name);
}

static const Visual *visual_of(int type)
{
    const int index = type - CONTENT_ITEM_TYPES_BASE;

    return index >= 0 && index < applied && catalog.entries[index].mod[0] != 0 ? &visual[index] : NULL;
}

int item_mods_model(int type)
{
    const Visual *v = visual_of(type);

    return v != NULL ? v->model : -1;
}

int item_mods_texture(int type)
{
    const Visual *v = visual_of(type);

    return v != NULL ? v->texture : -1;
}

const vec3 *item_mods_magazine(int type)
{
    const Visual *v = visual_of(type);

    return v != NULL ? v->magazine : NULL;
}

const ItemCatalogEntry *item_mods_entry(int type)
{
    return visual_of(type) != NULL ? &catalog.entries[type - CONTENT_ITEM_TYPES_BASE] : NULL;
}

/* The sound event of the base has a place and no item. The place is the magazine, and the gun is in the other hand of the same
 * human. The items of a client are a little behind the server, so the reach is longer than an arm. */
int item_mods_reload_gun(const vec3 *place)
{
    double best = RELOAD_REACH * RELOAD_REACH;
    int i, gun = -1;

    for (i = 0; i < SR_ITEM_CAPACITY; i++) {
        const Item *it = &sr_items[i];
        double x, y, z, square;

        if (it->active == 0 || it->parent_human < 0 || it->parent_slot < 0 || it->parent_slot > 1 ||
            (unsigned)it->type >= SR_ITEMTYPE_CAPACITY || sr_itemtypes[it->type].is_gun == 0)
            continue;
        x = (double)it->pos.x - place->x;
        y = (double)it->pos.y - place->y;
        z = (double)it->pos.z - place->z;
        square = x * x + y * y + z * z;
        if (square < best) {
            best = square;
            gun = i;
        }
    }
    return gun;
}
