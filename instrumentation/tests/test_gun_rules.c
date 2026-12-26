/* The guns (src/game/gun_rules.h): the guns of the game shoot as before, and each rule of a mod does what its key says. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "bullets.h"
#include "events.h"
#include "gun_rules.h"
#include "humans.h"
#include "items.h"
#include "random.h"
#include "sr_os.h"
#include "vectors.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

#define GUN 0
#define AMMO 1
#define NEW_GUN CONTENT_ITEM_TYPES_BASE
#define NEW_AMMO (CONTENT_ITEM_TYPES_BASE + 1)
#define NEW_BULLET CONTENT_BULLET_TYPES_BASE
#define LOAD_KEY 0x1000
#define OTHER_HAND 0x10

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

/* The weapon code of the original game, with its tests of a fixed type. The rules of the game must give the same result. */
static void old_chamber(Item *it)
{
    if (it->ammo == 0 && it->num_children > 0) {
        int mag = it->children[0];

        if (sr_items[mag].ammo > 0) {
            it->ammo = 1;
            sr_items[mag].ammo--;
        }
    }
}

/* The shot: the bullet leaves the muzzle at the speed of the type plus a random spread, the gun
 * moves back and the human gets a random kick. */
static void old_shot(Item *it, int item, const ItemType *type, Human *hu)
{
    vec3 v, rnd, muzzle;
    float rnd2[2];
    float speed = -type->bullet_speed;
    float bm = bullettype_get(type->bullet_type)->mass;
    float k;
    int owner = hu->player_id;

    v.x = (float)(speed * it->rot[2].x + it->vel.x);
    v.y = (float)(it->rot[2].y * speed + it->vel.y);
    v.z = (float)(speed * it->rot[2].z + it->vel.z);
    getrandomvector3d(&rnd.x, type->spread, 0.0f);
    v.x = (float)(v.x + rnd.x);
    v.y = (float)(v.y + rnd.y);
    v.z = (float)(rnd.z + v.z);

    /* The gun gets the opposite momentum of the bullet. */
    k = (float)((bm * type->bullet_speed) / (it->mass + bm));
    it->vel.x = (float)(k * it->rot[2].x + it->vel.x);
    it->vel.y = (float)(it->rot[2].y * k + it->vel.y);
    it->vel.z = (float)(k * it->rot[2].z + it->vel.z);
    /* The muzzle offset is 0. The sums stay, as they decide the sign of a zero. */
    muzzle.x = (float)(it->pos.x + it->rot[2].x * 0.0);
    muzzle.y = (float)(it->rot[2].y * 0.0 + it->pos.y);
    muzzle.z = (float)(it->rot[2].z * 0.0 + it->pos.z);
    createbullet(type->bullet_type, &muzzle, &v, owner);
    createevent_bullet(type->bullet_type, &it->pos, &v, item);

    getrandomvector2d(rnd2, type->recoil, 0.0f);
    rnd2[0] = (float)(type->recoil + rnd2[0]);
    hu->recoil[0] = (float)(hu->recoil[0] + rnd2[0] * 0.25);
    hu->recoil[1] = (float)(rnd2[1] * 0.25 + hu->recoil[1]);
}

/* A gun held by a human. The trigger needs 2 ticks (the Magnum 6), and the Magnum and the 9mm
 * fire once for each press. Outside game state 2 only the top player of a team can shoot. */
static void old_weapon(int item)
{
    Item *it = &sr_items[item];
    int type = it->type;
    int human = it->parent_human;
    int need = 2;
    int use, player;

    if (it->cooldown > 0)
        it->cooldown--;
    if (human == -1)
        return;
    player = sr_humans[human].player_id;
    if (!(sr_game.state == 2 || (player != -1 && sr_players[player].team != -1 && sr_players[player].top_of_team != 0)))
        return;

    use = it->flags & 1;
    if (use == 0)
        it->trigger_ticks = 0;
    if (type == ITEM_9MM || type == ITEM_MAGNUM) {
        if (use != 1)
            it->cooldown = 0;
        if (type == ITEM_MAGNUM)
            need = 6;
    }
    if (use == 1 && (it->trigger_ticks < need || type == ITEM_9MM || type == ITEM_MAGNUM))
        it->trigger_ticks++;
    old_chamber(it);
    if (it->cooldown < 1 && it->trigger_ticks == need && it->ammo > 0) {
        old_shot(it, item, &sr_itemtypes[type], &sr_humans[human]);
        it->ammo--;
        it->cooldown = sr_itemtypes[type].fire_delay;
        if (it->ammo == 0)
            old_chamber(it);
    }
}

/* A human with a gun in the right hand. A magazine of the game is in the gun, and any other ammo is in the left hand. */
static void set_scene(int gun, int ammo)
{
    static const vec3 rot[3] = {{0.6f, 0.0f, -0.8f}, {0.0f, 1.0f, 0.0f}, {0.8f, 0.0f, 0.6f}};
    vec3 pos = {10.0f, 5.0f, 10.0f};

    memset(sr_items, 0, sizeof sr_items[0] * 4);
    memset(&sr_humans[0], 0, sizeof sr_humans[0]);
    sr_numofbullets = 0;
    sr_data_random_counter = 77;
    sr_game.state = 2;
    sr_humans[0].active = 1;
    sr_humans[0].player_id = 0;
    sr_humans[0].vehicle_id = -1;
    createitem(gun, &pos, NULL, rot);
    linkitem(GUN, 0xffffffff, 0, 0);
    if (ammo >= 0) {
        createitem(ammo, &pos, NULL, rot);
        if (sr_itemtypes[ammo].fits_in[gun])
            linkitem(GUN, AMMO, -1, 0);
        else
            linkitem(AMMO, 0xffffffff, 0, 1);
    }
}

/* Run the gun for some ticks with the trigger down or up. Return the bullets that it made. */
static int run(int ticks, int trigger)
{
    int before = sr_numofbullets, i;

    for (i = 0; i < ticks; i++) {
        sr_items[GUN].flags = (uint32_t)trigger;
        itemlogic();
    }
    return sr_numofbullets - before;
}

/* The six guns with random presses, one time with the original code and one time with the rules. */
static void test_game_guns(void)
{
    static const int guns[] = {ITEM_AK47, ITEM_M16, ITEM_MAGNUM, ITEM_MP5, ITEM_UZI, ITEM_9MM};
    static Bullet shots[64];
    Item items[2];
    Human human;
    int g, pass, t, shot = 0;

    for (g = 0; g < 6; g++) {
        int same = 1, bullets = 0;
        uint32_t counter = 0;

        for (pass = 0; pass < 2; pass++) {
            uint32_t press = 12345;

            set_scene(guns[g], guns[g] + 1);
            for (t = 0; t < 4000; t++) {
                press = press * 1103515245u + 12345u;
                /* The trigger stays down or up for about 6 ticks. */
                if (((press >> 16) & 7) == 0)
                    shot = !shot;
                sr_items[GUN].flags = t < 5 ? 0u : (uint32_t)shot;
                if (t % 500 == 499)
                    sr_items[AMMO].ammo = 7;
                if (pass == 0)
                    old_weapon(GUN);
                else
                    itemweaponsimulation(GUN);
                if (sr_numofbullets > 60)
                    sr_numofbullets = 0;
            }
            shot = 0;
            if (pass == 0) {
                memcpy(items, sr_items, sizeof items);
                human = sr_humans[0];
                bullets = sr_numofbullets;
                memcpy(shots, sr_bullets, sizeof shots[0] * (size_t)bullets);
                counter = sr_data_random_counter;
            } else {
                same = memcmp(items, sr_items, sizeof items) == 0 && memcmp(&human, &sr_humans[0], sizeof human) == 0 && bullets == sr_numofbullets &&
                       memcmp(shots, sr_bullets, sizeof shots[0] * (size_t)bullets) == 0 && counter == sr_data_random_counter;
            }
        }
        if (!same || counter < 200) {
            printf("FAIL: %s does not shoot as in the original game\n", sr_itemtypes[guns[g]].name);
            failures++;
        }
    }
}

/* A patch gives the two pistols a record with no fire delay in place of the rule of the release. They must shoot in the same ticks. */
static void test_patched_pistols(void)
{
    static const int guns[] = {ITEM_MAGNUM, ITEM_9MM};
    static unsigned char shots[2][4000];
    int g, pass, t;

    for (g = 0; g < 2; g++) {
        const int delay = sr_itemtypes[guns[g]].fire_delay;

        for (pass = 0; pass < 2; pass++) {
            GunRules rules = *gun_rules(guns[g]);
            uint32_t press = 999;
            int trigger = 0;

            set_scene(guns[g], guns[g] + 1);
            if (pass == 1) {
                rules.release_resets = 0;
                gun_rules_set(guns[g], &rules);
                sr_itemtypes[guns[g]].fire_delay = 0;
            }
            for (t = 0; t < 4000; t++) {
                press = press * 1103515245u + 12345u;
                if (((press >> 16) & 7) == 0)
                    trigger = !trigger;
                if (t % 500 == 499)
                    sr_items[AMMO].ammo = 7;
                shots[pass][t] = (unsigned char)run(1, trigger);
                sr_numofbullets = 0;
            }
        }
        gun_rules_set(guns[g], NULL);
        sr_itemtypes[guns[g]].fire_delay = delay;
        check("a pistol with a record shoots in the same ticks", memcmp(shots[0], shots[1], sizeof shots[0]) == 0);
    }
}

/* A gun of a mod that starts from the M-16, with its usual rules. */
static GunRules new_gun(void)
{
    GunRules rules = *gun_rules(ITEM_M16);

    sr_itemtypes[NEW_GUN] = sr_itemtypes[ITEM_M16];
    sr_itemtypes[NEW_AMMO] = sr_itemtypes[ITEM_M16_MAGAZINE];
    memset(sr_itemtypes[NEW_AMMO].fits_in, 0, sizeof sr_itemtypes[0].fits_in);
    sr_itemtypes[NEW_AMMO].fits_in[NEW_GUN] = 1;
    sr_itemtypes[NEW_GUN].fire_delay = 10;
    return rules;
}

static void test_fire_modes(void)
{
    GunRules rules = new_gun();

    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    check("auto fires until the release", run(42, 1) == 5);

    rules.fire_mode = GUN_SEMI;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    check("semi fires once for each press", run(42, 1) == 1 && run(3, 0) == 0 && run(42, 1) == 1);
    run(3, 0);
    run(2, 1);
    run(1, 0);
    check("a press before the end of the delay waits", run(4, 1) == 0 && run(6, 1) == 1 && run(30, 1) == 0);

    rules.fire_mode = GUN_BURST;
    rules.burst_count = 3;
    rules.burst_delay = 4;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    check("a burst starts with the press", run(2, 1) == 1);
    check("a burst goes on after the release", run(7, 0) == 1 && run(1, 0) == 1 && run(30, 0) == 0);
    check("one press gives one burst", run(60, 1) == 3);

    rules = new_gun();
    rules.trigger_delay = 20;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    check("the trigger delay", run(19, 1) == 0 && run(1, 1) == 1);
}

/* The largest angle of a bullet from the line of the gun, as a part of its way. */
static float widest(int first)
{
    float most = 0.0f;
    int i;

    for (i = first; i < sr_numofbullets; i++) {
        const vec3 *v = &sr_bullets[i].vel, *back = &sr_items[GUN].rot[2];
        const float along = -(v->x * back->x + v->y * back->y + v->z * back->z);
        const float square = v->x * v->x + v->y * v->y + v->z * v->z - along * along;
        const float part = (float)sqrt(square > 0.0f ? square : 0.0f) / along;

        if (part > most)
            most = part;
    }
    return most;
}

static void test_shot(void)
{
    GunRules rules = new_gun();
    float push, tilt;
    const uint32_t events = sr_data_numofevents;

    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    run(2, 1);
    push = vectorlength(&sr_items[GUN].vel);
    check("a shot turns no gun with no key", vectorlength(&sr_items[GUN].ang_momentum) == 0.0f);
    check("a bullet starts at the center", sr_numofbullets == 1 && vectordistance(&sr_bullets[0].pos, &sr_items[GUN].pos) == 0.0f);

    rules.pellets = 8;
    rules.recoil = 0.5f;
    rules.recoil_up = 1.0f;
    rules.bullet_origin = GUN_FROM_MUZZLE;
    gun_rules_set(NEW_GUN, &rules);
    sr_itemtypes[NEW_GUN].spread = 0.05f * sr_itemtypes[NEW_GUN].bullet_speed;
    set_scene(NEW_GUN, NEW_AMMO);
    check("a shot has 8 bullets and uses one round", run(2, 1) == 8 && sr_items[GUN].ammo == 1 && sr_items[AMMO].ammo == 28);
    check("each bullet has its event", sr_data_numofevents - events >= 9);
    check("the spread is a part of the way", widest(0) > 0.01f && widest(0) < 0.055f);
    check("the push has the pellets and the recoil", fabsf(vectorlength(&sr_items[GUN].vel) - push * 4.0f) < push * 0.01f);
    tilt = sr_items[GUN].ang_momentum.x * sr_items[GUN].rot[0].x + sr_items[GUN].ang_momentum.z * sr_items[GUN].rot[0].z;
    check("the push turns the gun around its right axis", tilt < 0.0f && fabsf(sr_items[GUN].ang_momentum.y) < 1e-6f);
    check("a bullet starts at the muzzle", fabsf(vectordistance(&sr_bullets[0].pos, &sr_items[GUN].pos) - 0.625f) < 0.001f);
    sr_items[GUN].parent_human = -1;
    tilt = sr_items[GUN].rot[2].y;
    itemsimulation();
    check("the muzzle goes up", sr_items[GUN].rot[2].y < tilt);

    rules = new_gun();
    sr_itemtypes[NEW_GUN].spread = 0.0f;
    rules.spread_growth = 0.01f * sr_itemtypes[NEW_GUN].bullet_speed;
    rules.spread_max = 0.03f * sr_itemtypes[NEW_GUN].bullet_speed;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    run(2, 1);
    check("the first shot has no added spread", widest(0) < 0.0001f);
    run(100, 1);
    check("the spread grows to its limit", fabsf(gun_state(GUN)->added_spread - rules.spread_max) < 0.0001f && widest(1) > 0.002f && widest(1) < 0.032f);
    rules.spread_recovery = 0.001f * sr_itemtypes[NEW_GUN].bullet_speed;
    gun_rules_set(NEW_GUN, &rules);
    run(31, 0);
    check("the spread goes back", gun_state(GUN)->added_spread == 0.0f);

    rules = new_gun();
    sr_itemtypes[NEW_GUN].spread = 0.05f * sr_itemtypes[NEW_GUN].bullet_speed;
    rules.moving_spread_scale = 0.0f;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    run(20, 1);
    check("a human that stands has the usual spread", widest(0) > 0.0001f);
    set_scene(NEW_GUN, NEW_AMMO);
    sr_humans[0].vel.x = 0.05f;
    run(20, 1);
    check("a human that walks has the scale", widest(0) < 0.0001f);
}

/* Press the load key with the ammo in the left hand. */
static void press_load(void)
{
    gun_load(GUN);
}

static void test_ammo(void)
{
    GunRules rules = new_gun();

    rules.ammo_source = GUN_AMMO_NONE;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, -1);
    check("a gun with no ammo source never ends", run(402, 1) == 41);

    sr_itemtypes[NEW_AMMO].fits_in[NEW_GUN] = 0;
    sr_itemtypes[NEW_AMMO].ammo = 5;
    rules.ammo_source = GUN_AMMO_INTERNAL;
    rules.ammo_item = NEW_AMMO;
    rules.capacity = 3;
    rules.reload_time = 20;
    rules.reload_count = 1;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    check("the display of an empty internal gun", gun_hud_state(&sr_items[GUN]) == GUN_HUD_EMPTY);
    sr_items[GUN].ammo = 2;
    check("the display hides the rounds of a gun", gun_hud_state(&sr_items[GUN]) == GUN_HUD_LOADED && gun_hud_plain(NEW_GUN, GUN_HUD_LOADED) == GUN_HUD_LOADED);
    rules.show_ammo = 1;
    gun_rules_set(NEW_GUN, &rules);
    check("a gun with show_ammo gives its rounds", gun_hud_state(&sr_items[GUN]) == 3 && gun_hud_plain(NEW_GUN, 3) == GUN_HUD_LOADED &&
                                                       gun_hud_plain(NEW_GUN, 1) == GUN_HUD_EMPTY);
    sr_items[GUN].ammo = 900;
    check("the packet has 8 bits for the rounds", gun_hud_state(&sr_items[GUN]) == 255);
    sr_items[GUN].ammo = 0;
    rules.show_ammo = 0;
    gun_rules_set(NEW_GUN, &rules);
    check("an internal gun takes its ammo item only", gun_takes(NEW_GUN, NEW_AMMO) && !gun_takes(NEW_GUN, ITEM_M16_MAGAZINE) &&
                                                          gun_takes(ITEM_M16, ITEM_M16_MAGAZINE) && !gun_takes(ITEM_M16, NEW_AMMO));
    check("an empty gun does not fire", run(20, 1) == 0);
    run(1, 0);
    press_load();
    run(20, 0);
    check("a load takes its time", sr_items[GUN].ammo == 0);
    run(1, 0);
    check("a load puts one round in", sr_items[GUN].ammo == 1 && sr_items[AMMO].ammo == 4);
    check("a gun that loads does not fire", run(10, 1) == 0);
    run(80, 0);
    check("the load goes on until the gun is full", sr_items[GUN].ammo == 3 && sr_items[AMMO].ammo == 2);
    press_load();
    check("a full gun does not load", gun_state(GUN)->reload_ticks == 0);

    rules.shot_stops_reload = 1;
    gun_rules_set(NEW_GUN, &rules);
    sr_items[GUN].ammo = 1;
    press_load();
    run(5, 0);
    check("a shot stops the load", run(3, 1) == 1 && gun_state(GUN)->reload_ticks == 0);
    run(12, 0);
    press_load();
    run(63, 0);
    check("an empty ammo item goes away", sr_items[GUN].ammo == 2 && sr_items[AMMO].ammo == 0 && sr_items[AMMO].time_to_live == 0);

    rules.reload_count = 0;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    press_load();
    run(5, 0);
    linkitem(AMMO, 0xffffffff, -1, 0);
    run(40, 0);
    check("the load stops when the ammo leaves the hand", sr_items[GUN].ammo == 0);
    linkitem(AMMO, 0xffffffff, 0, 1);
    press_load();
    run(21, 0);
    check("no count fills the gun in one load", sr_items[GUN].ammo == 3 && sr_items[AMMO].ammo == 2);
    sr_itemtypes[NEW_AMMO].ammo = 0;
    set_scene(NEW_GUN, NEW_AMMO);
    press_load();
    run(21, 0);
    check("an ammo item with no number is one round", sr_items[GUN].ammo == 1 && sr_items[AMMO].time_to_live == 0);
}

/* The real keys: the hand with the ammo and the load key. */
static void test_load_key(void)
{
    GunRules rules = new_gun();

    rules.reload_time = 30;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, -1);
    {
        const vec3 rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, pos = {10.0f, 5.0f, 10.0f};

        createitem(NEW_AMMO, &pos, NULL, rot);
    }
    linkitem(AMMO, 0xffffffff, 0, 1);
    sr_humans[0].input_buttons = LOAD_KEY | OTHER_HAND;
    human_itemsimulation(0);
    check("the key puts the magazine in", sr_items[GUN].num_children == 1);
    check("a gun waits for its reload time", run(29, 1) == 0 && run(3, 1) == 1);

    sr_itemtypes[NEW_AMMO].fits_in[NEW_GUN] = 0;
    rules.ammo_source = GUN_AMMO_INTERNAL;
    rules.ammo_item = NEW_AMMO;
    rules.capacity = 4;
    rules.reload_time = 0;
    gun_rules_set(NEW_GUN, &rules);
    set_scene(NEW_GUN, NEW_AMMO);
    sr_humans[0].input_buttons = LOAD_KEY | OTHER_HAND;
    human_itemsimulation(0);
    run(1, 0);
    check("the key fills an internal gun", sr_items[GUN].ammo == 4 && sr_items[GUN].num_children == 0);
}

static int hit_human(int bullet, const vec3 *offset, int bone)
{
    float pos[3] = {100.0f, 50.0f, 100.0f}, rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    vec3 from, speed = {0.0f, 0.0f, 10.0f};
    int h;

    memset(sr_humans, 0, sizeof sr_humans[0] * 2);
    h = createhuman(pos, rot, -1);
    sr_humans[h].health = 1000;
    from = sr_humans[h].bones[bone].pos;
    addvectors(&from, &from, offset);
    from.z -= 5.0f;
    sr_numofbullets = 0;
    os_srand(5);
    createbullet(bullet, &from, &speed, -1);
    bulletsimulation();
    return h;
}

static void test_bullets(void)
{
    static const vec3 zero = {0.0f, 0.0f, 0.0f};
    BulletType type = *bullettype_get(1);
    BulletRules rules = *bullet_rules(1);
    int normal, h, head;
    float push;
    vec3 speed = {0.0f, 0.0f, 1.0f};

    check("the bullets of the game", bullet_rules(3)->stun == 6.0f && bullet_rules(0)->stun == 3.0f && bullet_rules(-1) == bullet_rules(0));
    bullettype_set_mod(0, &type);
    bullet_rules_set(NEW_BULLET, NULL);
    h = hit_human(NEW_BULLET, &zero, 1);
    normal = 1000 - sr_humans[h].health;
    push = sr_humans[h].bones[1].vel.z;
    check("a bullet hits a human", normal > 5 && sr_humans[h].stun_timer == normal * 3 && push > 0.0f);
    h = hit_human(NEW_BULLET, &zero, 2);
    head = 1000 - sr_humans[h].health;
    check("a head takes more", head > normal);

    rules.damage[PART_TORSO] = 2.0f;
    rules.damage[PART_HEAD] = 0.0f;
    rules.stun = 10.0f;
    rules.bleed_chance = 0.0f;
    rules.push = 3.0f;
    bullet_rules_set(NEW_BULLET, &rules);
    h = hit_human(NEW_BULLET, &zero, 1);
    check("the damage of a part", 1000 - sr_humans[h].health == normal * 2);
    check("the stun, the bleeding and the push", sr_humans[h].stun_timer == normal * 20 && sr_humans[h].bleeding == 0 &&
                                                     fabsf(sr_humans[h].bones[1].vel.z - push * 3.0f) < 0.001f);
    h = hit_human(NEW_BULLET, &zero, 2);
    check("a part with no damage", sr_humans[h].health == 1000);
    rules.bleed_chance = 1.0f;
    rules.gravity = 0.0f;
    rules.lifetime = 60;
    bullet_rules_set(NEW_BULLET, &rules);
    h = hit_human(NEW_BULLET, &zero, 1);
    check("a sure bleeding", sr_humans[h].bleeding == 1);
    sr_numofbullets = 0;
    createbullet(NEW_BULLET, &zero, &speed, -1);
    createbullet(1, &zero, &speed, -1);
    check("the gravity and the life of a bullet", sr_bullets[0].gravity == 0.0f && sr_bullets[0].ttl == 60 && sr_bullets[1].gravity > 0.0f && sr_bullets[1].ttl == 600);
}

static int finite(const vec3 *v)
{
    return isfinite(v->x) && isfinite(v->y) && isfinite(v->z);
}

/* The turn of the gun up, in radians for each tick. */
static float gun_turn(void)
{
    const Item *it = &sr_items[GUN];

    return (float)fabs((it->ang_momentum.x * it->rot[0].x + it->ang_momentum.y * it->rot[0].y + it->ang_momentum.z * it->rot[0].z) / it->inertia.x);
}

/* Numbers of a joke: the speed has an end, a sum of damage never turns around, and the air never turns a bullet back. */
static void test_huge_numbers(void)
{
    static const vec3 zero = {0.0f, 0.0f, 0.0f};
    BulletType type = *bullettype_get(1);
    BulletRules rules = *bullet_rules(1);
    GunRules gun = new_gun();
    vec3 vel = {3.0f, 0.0f, 0.0f}, before = {2.0f, 0.0f, 0.0f};
    float cut, free_speed, cut_turn, free_turn;
    int h, i;

    check("a slow thing keeps its speed", cut_speed(&vel, &before, 3.0f) == 1.0f && vel.x == 3.0f);
    check("a push has a limit", cut_speed(&vel, &before, 1.5f) == 2.0f / 3.0f && vel.x == 2.0f);
    vel.x = 9.0f;
    check("0 is no limit", cut_speed(&vel, &before, 0.0f) == 1.0f && vel.x == 9.0f);
    check("a corner of a vehicle has its own limit", vehicle_speed_limit(UNSAFE_SPEED_LIMIT) == VEHICLE_SPEED_LIMIT && vehicle_speed_limit(1.0f) == 1.0f &&
                                                        vehicle_speed_limit(0.0f) == 0.0f);
    check("points have a limit", whole_points(1e30) == POINTS_MAX && whole_points(-1e30) == -POINTS_MAX && whole_points(7.9) == 7);

    type.drag = 0.1f;
    bullettype_set_mod(0, &type);
    vel.x = 0.0f;
    vel.y = 1000.0f;
    before.y = 5000.0f;
    sr_numofbullets = 0;
    createbullet(NEW_BULLET, &before, &vel, -1);
    for (i = 0; i < 20; i++)
        bulletsimulation();
    check("the air stops a fast bullet", finite(&sr_bullets[0].vel) && vectorlength(&sr_bullets[0].vel) < 1.0f && sr_bullets[0].pos.y > 4990.0f);
    type.drag = bullettype_get(1)->drag;
    type.mass = 100000.0f;
    bullettype_set_mod(0, &type);
    for (i = 0; i < PART_COUNT; i++)
        rules.damage[i] = 1e9f;
    rules.push = 1000.0f;
    rules.stun = 1e9f;
    rules.speed_limit = PART_SPEED_LIMIT;
    bullet_rules_set(NEW_BULLET, &rules);
    h = hit_human(NEW_BULLET, &zero, 2);
    check("a huge damage kills", sr_humans[h].health < 0 && sr_humans[h].stun_timer == POINTS_MAX);
    check("a huge push has the speed of the limit", finite(&sr_humans[h].bones[2].vel) && vectorlength(&sr_humans[h].bones[2].vel) <= PART_SPEED_LIMIT * 1.001f &&
                                                        finite(&sr_humans[h].bones[2].ang_momentum));
    rules.speed_limit = 0.0f;
    bullet_rules_set(NEW_BULLET, &rules);
    h = hit_human(NEW_BULLET, &zero, 2);
    check("with no limit the push is whole", vectorlength(&sr_humans[h].bones[2].vel) > 1000.0f);

    gun.recoil = 1e6f;
    gun.recoil_up = 1e6f;
    gun.turn_limit = GUN_TURN_LIMIT;
    gun.speed_limit = PART_SPEED_LIMIT;
    gun_rules_set(NEW_GUN, &gun);
    set_scene(NEW_GUN, -1);
    sr_items[GUN].ammo = 1;
    run(3, 1);
    cut = vectorlength(&sr_items[GUN].vel);
    cut_turn = gun_turn();
    gun.speed_limit = 0.0f;
    gun.turn_limit = 0.0f;
    gun_rules_set(NEW_GUN, &gun);
    set_scene(NEW_GUN, -1);
    sr_items[GUN].ammo = 1;
    run(3, 1);
    free_speed = vectorlength(&sr_items[GUN].vel);
    free_turn = gun_turn();
    printf("recoil %g and %g, turn %g and %g\n", cut, free_speed, cut_turn, free_turn);
    check("the recoil has the speed of the limit", cut > PART_SPEED_LIMIT * 0.5f && cut <= PART_SPEED_LIMIT * 1.1f && free_speed > PART_SPEED_LIMIT * 100.0f);
    check("the turn has a limit", cut_turn > GUN_TURN_LIMIT * 0.5f && cut_turn <= GUN_TURN_LIMIT * 1.1f && free_turn > GUN_TURN_LIMIT * 100.0f);
}

int main(void)
{
    if (!sv_record_memory_init())
        return 1;
    x87_init();
    setupbody();
    sr_server = 1;
    os_srand(1);
    setupbullettypes();
    setupitemtypes();
    test_game_guns();
    test_patched_pistols();
    test_fire_modes();
    test_shot();
    test_ammo();
    test_load_key();
    test_bullets();
    test_huge_numbers();
    printf("%d failures\n", failures);
    return failures != 0;
}
