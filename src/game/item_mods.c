/* The item types that the mods add: the records with type=item go into the item type table, after the 27 types of the base.
 *
 * The server and the client read the same records file, so the same number names the same type on both sides (item_catalog.h). The bullets of the mods
 * go into the table of the bullets in the same way. The table holds CONTENT_ITEM_TYPES records, and the new types use the places from
 * CONTENT_ITEM_TYPES_BASE to CONTENT_ITEM_TYPES_WIRE.
 *
 * A base type or a base bullet changes only when a mod has a patch for it. Its record has all its values (game_records.h). The values of the game are
 * kept here, and they come back when the mods stop.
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
static Visual visual[ITEM_CATALOG_PLACES];
static int applied, applied_bullets;
/* The values of the game of each base type and bullet that changed. */
static ItemType game_types[CONTENT_ITEM_TYPES_BASE];
static BulletType game_bullets[CONTENT_BULLET_TYPES_BASE];
static unsigned char type_changed[CONTENT_ITEM_TYPES_BASE], bullet_changed[CONTENT_BULLET_TYPES_BASE];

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
    memset(t->fits_in, 0, sizeof t->fits_in);
    /* The product stays in a double register. Only the last store rounds. */
    t->recoil = t->is_gun ? (float)((double)bullettype_get(t->bullet_type)->mass * r->gun.bullet_speed * (r->gun.recoil * RECOIL_SCALE)) : 0.0f;
    t->inv_inertia.x = box_inverse(t->size.y, t->size.z);
    t->inv_inertia.y = box_inverse(t->size.x, t->size.z);
    t->inv_inertia.z = box_inverse(t->size.x, t->size.y);
}

/* Fill the fits_in row of a type from the list of its record. A name that gives no type is left out. */
static void resolve_fits_in(int place)
{
    const ItemCatalogEntry *entry = &catalog.entries[place];
    ItemType *t = &sr_itemtypes[mod_type_number(&mod_type_item, place)];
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
    for (i = 0; i < CONTENT_BULLET_TYPES_BASE; i++)
        if (bullet_changed[i])
            g_bullettypes[i] = game_bullets[i];
    memset(bullet_changed, 0, sizeof bullet_changed);
    bullet_catalog_build(&bullets, text, length);
    for (i = 0; i < BULLET_CATALOG_PLACES; i++) {
        const BulletRecord *r = &bullets.entries[i].record;
        const int number = mod_type_number(&mod_type_bullet, i);
        BulletType bullet = {0};

        if (bullets.entries[i].mod[0] == 0)
            continue;
        bullet.mass = r->mass;
        bullet.drag = r->drag;
        bullet.caliber = r->caliber;
        bullet.length = r->length;
        bullet.unk_14 = 1.5f; /* the value of the base types */
        if (number < CONTENT_BULLET_TYPES_BASE) {
            game_bullets[number] = g_bullettypes[number];
            bullet_changed[number] = 1;
            g_bullettypes[number] = bullet;
        } else {
            bullettype_set_mod(i, &bullet);
        }
    }
    applied_bullets = bullets.count;
}

/* Keep the values that the game gives a base type before the first change. */
static ItemType *change_game_type(int type)
{
    if (!type_changed[type]) {
        game_types[type] = sr_itemtypes[type];
        type_changed[type] = 1;
    }
    return &sr_itemtypes[type];
}

/* The recoil of a gun has the mass of its bullet in it. A base gun with no patch follows a bullet that changed. */
static void follow_bullets(void)
{
    int i;

    for (i = 0; i < CONTENT_ITEM_TYPES_BASE; i++) {
        const int bullet = sr_itemtypes[i].bullet_type;

        if (type_changed[i] || !sr_itemtypes[i].is_gun || (unsigned)bullet >= CONTENT_BULLET_TYPES_BASE || !bullet_changed[bullet] ||
            game_bullets[bullet].mass <= 0.0f)
            continue;
        change_game_type(i)->recoil = (float)((double)game_types[i].recoil * g_bullettypes[bullet].mass / game_bullets[bullet].mass);
    }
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
    for (i = 0; i < CONTENT_ITEM_TYPES_BASE; i++)
        if (type_changed[i])
            sr_itemtypes[i] = game_types[i];
    memset(type_changed, 0, sizeof type_changed);
    memset(visual, 0, sizeof visual);
    applied = 0;
    text = mod_files_records(&length);
    load_bullets(text, length);
    item_catalog_build(&catalog, text, length);
    for (i = 0; i < ITEM_CATALOG_PLACES; i++) {
        const ItemCatalogEntry *entry = &catalog.entries[i];
        const int number = mod_type_number(&mod_type_item, i);

        visual[i].model = visual[i].texture = -1;
        if (entry->mod[0] == 0)
            continue;
        fill(number < CONTENT_ITEM_TYPES_BASE ? change_game_type(number) : &sr_itemtypes[number], &entry->record, entry->mod);
        visual[i].model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.model);
        visual[i].texture = mod_file_number(ASSET_KIND_TEXTURE, entry->mod, entry->record.texture);
        visual[i].magazine = take_point(&visual[i].magazine_place, &entry->record.look, "magazine") ? &visual[i].magazine_place : NULL;
    }
    for (i = 0; i < ITEM_CATALOG_PLACES; i++)
        if (catalog.entries[i].mod[0] != 0)
            resolve_fits_in(i);
    follow_bullets();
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
    return item_catalog_entry(&catalog, type) != NULL ? &visual[mod_type_place(&mod_type_item, type)] : NULL;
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
    return item_catalog_entry(&catalog, type);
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
