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
#include <stdlib.h>
#include <string.h>

#include "attachments.h"
#include "bullets.h"
#include "combat.h"
#include "sky_mods.h"
#include "game_records.h"
#include "gun_rules.h"
#include "item_containers.h"
#include "item_mounts.h"
#include "item_parts.h"
#include "mission_mods.h"
#include "mod_files.h"
#include "sr_runtime.h"
#include "statuses.h"

#define RECOIL_SCALE 0.25
#define RELOAD_REACH 4.0
#define TICKS_PER_SECOND 60.0f

typedef struct Visual {
    int model, texture, open_model;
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
static void take_point(vec3 *out, const float *place)
{
    out->x = place != NULL ? place[0] : 0.0f;
    out->y = place != NULL ? place[1] : 0.0f;
    out->z = place != NULL ? place[2] : 0.0f;
}

void item_mods_gun_values(GunValues *out, const ModGun *gun, const char *mod, int unsafe)
{
    const int bullet = bullet_catalog_resolve(&bullets, mod, gun->bullet);
    GunRules *rules = &out->rules;

    memset(rules, 0, sizeof *rules);
    /* A gun with a bullet that is not there shoots the first bullet of the game. */
    out->bullet_type = bullet >= 0 ? bullet : 0;
    out->fire_delay = gun->fire_delay;
    out->bullet_speed = gun->bullet_speed;
    /* The game adds a random speed to the bullet. */
    out->spread = (float)((double)gun->spread * gun->bullet_speed);
    rules->fire_mode = gun->fire_mode;
    rules->trigger_delay = gun->trigger_delay;
    rules->burst_count = gun->burst_count;
    rules->burst_delay = gun->burst_delay;
    rules->pellets = gun->pellets;
    rules->bullet_origin = gun->bullet_origin;
    rules->spread_growth = gun->spread_growth * gun->bullet_speed;
    rules->spread_max = gun->spread_max * gun->bullet_speed;
    rules->spread_recovery = gun->spread_recovery * gun->bullet_speed / TICKS_PER_SECOND;
    rules->moving_spread_scale = gun->moving_spread_scale;
    rules->recoil = gun->recoil;
    rules->recoil_up = gun->recoil_up;
    rules->recoil_side = gun->recoil_side;
    rules->speed_limit = unsafe ? UNSAFE_SPEED_LIMIT : PART_SPEED_LIMIT;
    rules->turn_limit = unsafe ? UNSAFE_TURN_LIMIT : GUN_TURN_LIMIT;
    rules->ammo_source = gun->ammo_source;
    rules->capacity = gun->capacity;
    /* An ammo that is not there fills nothing. */
    rules->ammo_item = gun->ammo_item[0] != 0 ? item_catalog_resolve(&catalog, mod, gun->ammo_item) : -1;
    rules->reload_time = gun->reload_time;
    rules->reload_count = gun->reload_count;
    rules->shot_stops_reload = gun->reload_cancel[0] != 0;
    rules->show_ammo = gun->show_ammo;
    memcpy(rules->loaded_text, gun->loaded_text, sizeof rules->loaded_text);
    memcpy(rules->empty_text, gun->empty_text, sizeof rules->empty_text);
    rules->view_recoil = gun->view_recoil;
    rules->zoom = gun->zoom;
    rules->zoom_spread_scale = gun->zoom_spread_scale;
    rules->zoom_overlay = mod_file_number(ASSET_KIND_TEXTURE, mod, gun->zoom_overlay);
}

static void fill(int type, const ItemRecord *r, const char *mod, int unsafe)
{
    ItemType *t = &sr_itemtypes[type];

    strcpy(t->name, r->title);
    t->price = r->sale.price;
    t->mass = r->mass;
    t->is_gun = r->gun.bullet[0] != 0;
    t->one_handed = r->hold_type == ITEM_HOLD_PISTOL;
    t->bullet_type = t->fire_delay = 0;
    t->bullet_speed = t->spread = 0.0f;
    if (t->is_gun) {
        GunValues gun;

        item_mods_gun_values(&gun, &r->gun, mod, unsafe);
        t->bullet_type = gun.bullet_type;
        t->fire_delay = gun.fire_delay;
        t->bullet_speed = gun.bullet_speed;
        t->spread = gun.spread;
        gun_rules_set(type, &gun.rules);
    } else {
        gun_rules_set(type, NULL);
    }
    /* The display shows the number of an item with ammo here. A stack of money shows its pieces. */
    t->ammo = r->money.used ? r->money.max_stack_size > 1 : r->ammo;
    take_point(&t->muzzle, entity_look_point(&r->look, "muzzle"));
    take_point(&t->grip, entity_look_point(&r->look, "grip"));
    t->size.x = r->size[0];
    t->size.y = r->size[1];
    t->size.z = r->size[2];
    memset(t->fits_in, 0, sizeof t->fits_in);
    /* No code reads what this field gives (Human.recoil), so a type of the game keeps its value. gun.recoil is in the rules. */
    if (type >= CONTENT_ITEM_TYPES_BASE)
        t->recoil = t->is_gun ? (float)((double)bullettype_get(t->bullet_type)->mass * r->gun.bullet_speed * RECOIL_SCALE) : 0.0f;
    t->inv_inertia.x = box_inverse(t->size.y, t->size.z);
    t->inv_inertia.y = box_inverse(t->size.x, t->size.z);
    t->inv_inertia.z = box_inverse(t->size.x, t->size.y);
}

static void set_bullet_rules(int type, const BulletRecord *r, int unsafe)
{
    BulletRules rules = {{r->damage_head, r->damage_torso, r->damage_arm, r->damage_leg, r->damage_vehicle},
                         r->stun, r->bleed_chance, r->push, r->gravity, r->lifetime, unsafe ? UNSAFE_SPEED_LIMIT : PART_SPEED_LIMIT};
    int i;

    for (i = 0; i < PART_COUNT; i++)
        rules.damage[i] *= r->damage_scale;
    bullet_rules_set(type, &rules);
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
    for (i = 0; i < CONTENT_BULLET_TYPES_BASE + applied_bullets; i++)
        bullet_rules_set(i, NULL);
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
        set_bullet_rules(number, r, bullets.entries[i].unsafe);
    }
    applied_bullets = bullets.count;
}

/* Keep the values that the game gives a base type before the first change. */
static void keep_game_type(int type)
{
    if (!type_changed[type]) {
        game_types[type] = sr_itemtypes[type];
        type_changed[type] = 1;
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
    for (i = 0; i < CONTENT_ITEM_TYPES_BASE + previous; i++)
        gun_rules_set(i, NULL);
    applied = 0;
    /* The condition of a container can name a status or a mission. */
    statuses_reload();
    mission_mods_reload();
    combat_reload();
    sky_reload();
    text = mod_files_records(&length);
    load_bullets(text, length);
    item_catalog_build(&catalog, text, length);
    for (i = 0; i < ITEM_CATALOG_PLACES; i++) {
        const ItemCatalogEntry *entry = &catalog.entries[i];
        const int number = mod_type_number(&mod_type_item, i);

        visual[i].model = visual[i].texture = visual[i].open_model = -1;
        if (entry->mod[0] == 0)
            continue;
        if (number < CONTENT_ITEM_TYPES_BASE)
            keep_game_type(number);
        fill(number, &entry->record, entry->mod, entry->unsafe);
        visual[i].model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.model);
        visual[i].texture = mod_file_number(ASSET_KIND_TEXTURE, entry->mod, entry->record.texture);
        visual[i].open_model = mod_file_number(ASSET_KIND_MODEL, entry->mod, entry->record.container.open_model);
    }
    for (i = 0; i < ITEM_CATALOG_PLACES; i++)
        if (catalog.entries[i].mod[0] != 0)
            resolve_fits_in(i);
    item_mounts_reload();
    item_containers_reload();
    item_parts_reload();
    attachments_reload();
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

int item_mods_open_model(int type)
{
    const Visual *v = visual_of(type);

    return v != NULL ? v->open_model : -1;
}

const ItemCatalogEntry *item_mods_entry(int type)
{
    return item_catalog_entry(&catalog, type);
}

/* The records of the game, read on the first use. */
static const ItemRecord *game_record(int type)
{
    static ItemRecord *records;
    static int count;
    const char *name = mod_game_name(MOD_TARGET_ITEM, type);
    int i;

    if (records == NULL) {
        static ModIssue issue;
        ModParse parse = {0};
        size_t length;
        const char *text = game_records(&length);

        records = calloc(CONTENT_ITEM_TYPES_BASE, sizeof records[0]);
        if (records == NULL)
            return NULL;
        parse.records = records;
        parse.max = CONTENT_ITEM_TYPES_BASE;
        parse.issues = &issue;
        parse.max_issues = 1;
        mod_records_parse(&mod_type_item, &parse, text, length);
        count = parse.count;
    }
    for (i = 0; i < count && name != NULL; i++)
        if (mod_name_equal(records[i].name, name))
            return &records[i];
    return NULL;
}

const ItemRecord *item_mods_record(int type, const char **mod, int *unsafe)
{
    const ItemCatalogEntry *entry = item_mods_entry(type);

    *mod = entry != NULL ? entry->mod : MOD_GAME;
    *unsafe = entry != NULL && entry->unsafe;
    return entry != NULL ? &entry->record : game_record(type);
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
