/* The actions of the mods (src/game/actions.h): each action changes what its record says, it counts only when it works, and the effects and the
 * texts go to the output. The world has no map, so no wall is in the way. */
#include <direct.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "actions.h"
#include "area.h"
#include "assets.h"
#include "blast_glass.h"
#include "bullets.h"
#include "combat.h"
#include "action_records.h"
#include "effect_mods.h"
#include "entity_states.h"
#include "gun_rules.h"
#include "humans.h"
#include "input_mods.h"
#include "item_mods.h"
#include "items.h"
#include "object_types.h"
#include "sr_os.h"
#include "statuses.h"
#include "vectors.h"
#include "vehicle_mods.h"
#include "wire.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

#define HELD 0
#define USE_KEY 1u
#define THING "mass=1\nsize=0.2,0.2,0.2\n"

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

/* ---- the output ---- */

static int effects, messages, bars, bars_gone, last_player, last_ticks;
static ActionEffect last_effect;
static char last_text[256];

static void show_effect(const ActionEffect *effect)
{
    effects++;
    last_effect = *effect;
}

static void show_message(int player, const char *text)
{
    messages++;
    last_player = player;
    snprintf(last_text, sizeof last_text, "%s", text);
}

static void show_progress(int player, const char *text, int ticks)
{
    last_player = player;
    last_ticks = ticks;
    if (text != NULL)
        bars++;
    else
        bars_gone++;
}

static int status_calls, status_now[STATUS_SLOTS], status_time[STATUS_SLOTS], status_fails;

static int warnings;
static char last_warning[MESSAGE_SIZE];

static void take_warning(const char *text)
{
    warnings++;
    snprintf(last_warning, sizeof last_warning, "%s", text);
}

static int show_status(int player, int slot, int status, int time)
{
    status_calls++;
    if (status_fails)
        return 0;
    if (player == 0) {
        status_now[slot] = status;
        status_time[slot] = time;
    }
    return 1;
}

static WireEntityState last_state;
static int state_calls;

static int show_entity_state(int player, const WireEntityState *state)
{
    if (player == 0) {
        last_state = *state;
        state_calls++;
    }
    return 1;
}

static int has_records(int player)
{
    return player == 0;
}

/* ---- the mod and the scene ---- */

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

/* Read a mod with these sections. */
static void load(const char *text)
{
    const char *ids[1] = {"act"};
    int i;

    write_file("overrosa/mods/act/content/all.ini", text);
    asset_mods_set(ids, 1);
    item_mods_reload();
    vehicle_mods_reload();
    effect_mods_reload();
    entity_states_reload();
    actions_reload();
    input_mods_reload();
    for (i = 0; i < item_mods_bullets()->issue_count; i++) {
        printf("FAIL: %s\n", item_mods_bullets()->issues[i]);
        failures++;
    }
}

static int type_of(const char *name)
{
    const int type = item_mods_find("act", name);

    if (type < 0) {
        printf("FAIL: no item %s\n", name);
        failures++;
    }
    return type;
}

static void place_human(int human, float x)
{
    static const vec3 level[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    Human *hu = &sr_humans[human];
    int k;

    memset(hu, 0, sizeof *hu);
    hu->active = 1;
    hu->player_id = human;
    hu->vehicle_id = -1;
    hu->health = 100;
    hu->pos = (vec3){x, 5.0f, 10.0f};
    for (k = 0; k < (int)(sizeof hu->bones / sizeof hu->bones[0]); k++) {
        hu->bones[k].pos = hu->pos;
        memcpy(hu->bones[k].rot, level, sizeof level);
    }
    memset(&sr_players[human], 0, sizeof sr_players[human]);
    sr_players[human].active = 1;
    sr_players[human].human_id = human;
    sr_players[human].money = 1000;
}

/* Two players, and the first one holds an item of a type. */
static void scene(int type)
{
    static const vec3 rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    int i;

    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active)
            deleteitem(i);
    memset(sr_items, 0, sizeof sr_items[0] * 64);
    sr_numofbullets = 0;
    sr_game.state = 2;
    sr_game.gametype = 1;
    place_human(0, 10.0f);
    place_human(1, 12.0f);
    actions_reload();
    effects = messages = bars = bars_gone = 0;
    last_text[0] = 0;
    if (type >= 0) {
        createitem(type, &sr_humans[0].pos, NULL, rot);
        linkitem(HELD, 0xffffffff, 0, 0);
        itemlogic();
    }
}

/* Some ticks with the use key down or up. */
static void ticks(int count, unsigned key)
{
    int i;

    for (i = 0; i < count; i++) {
        if (sr_items[HELD].active)
            sr_items[HELD].flags = key;
        itemlogic();
    }
}

static void press(void)
{
    ticks(1, USE_KEY);
    ticks(1, 0);
}

static int items_of(int type)
{
    int i, count = 0;

    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        count += sr_items[i].active != 0 && sr_items[i].type == type;
    return count;
}

/* ---- the tests ---- */

static void test_medkit(void)
{
    int kit;

    load("[kit]\ntype=item\n" THING "ammo=2\nuse_action=bandage\n"
         "[bandage]\ntype=action\naction=wait\ntime=30\nprogress_text=Healing\ncondition=health<100\ncancel_events=hurt, move, use\nnext=cure\neffect=overrosa:smoke\n"
         "[cure]\ntype=action\naction=heal\namount=40\nstop_bleeding=true\nconsume=true\nmessage=Healed\neffect=overrosa:sparks\n");
    kit = type_of("kit");
    scene(kit);
    check("a new item has its uses", sr_items[HELD].ammo == 2);
    press();
    check("a condition that is false stops the action", bars == 0 && effects == 0 && sr_items[HELD].ammo == 2);
    sr_humans[0].health = 50;
    sr_humans[0].bleeding = 1;
    press();
    check("a wait shows its bar and its effect", bars == 1 && last_player == 0 && last_ticks == 30 && effects == 1 && last_effect.follow == ACTION_AT_ITEM &&
                                                     last_effect.index == HELD && last_effect.effect == EFFECT_BASE_FIRST + BASE_SMOKE);
    ticks(20, 0);
    check("nothing changes before the end of the wait", sr_humans[0].health == 50 && sr_items[HELD].ammo == 2 && bars_gone == 0);
    ticks(12, 0);
    check("the wait ends in the heal", sr_humans[0].health == 90 && sr_humans[0].bleeding == 0);
    check("a use goes when it works", sr_items[HELD].ammo == 1 && bars_gone == 1);
    check("the message and the effect of the user", messages == 1 && strcmp(last_text, "Healed") == 0 && last_effect.follow == ACTION_AT_HUMAN &&
                                                          last_effect.index == 0 && last_effect.effect == EFFECT_BASE_FIRST + BASE_SPARKS);

    press();
    ticks(5, 0);
    sr_humans[0].health -= 1;
    ticks(5, 0);
    check("a small loss of bleeding does not stop a wait", bars_gone == 1);
    sr_humans[0].health -= 30;
    ticks(30, 0);
    check("a hurt user stops the wait and keeps the use", bars_gone == 2 && sr_humans[0].health == 59 && sr_items[HELD].ammo == 1);
    press();
    ticks(5, 0);
    sr_humans[0].pos.x += 2.0f;
    ticks(30, 0);
    check("a user that moves stops the wait", bars_gone == 3 && sr_humans[0].health == 59);
    press();
    ticks(5, 0);
    press();
    ticks(40, 0);
    check("the key that stops a wait does not start it again", bars == 4 && bars_gone == 4 && sr_humans[0].health == 59);
    press();
    ticks(32, 0);
    check("a heal stops at full health", sr_humans[0].health == 99);
    check("the last use takes the item away", !sr_items[HELD].active && sr_humans[0].inventory[0].count == 0);
}

static void test_empty(void)
{
    int flask;

    load("[flask]\ntype=item\n" THING "ammo=1\nkeep_when_empty=true\nuse_action=drink\nuse2_action=fill\n"
         "[drink]\ntype=action\naction=heal\namount=10\nconsume=true\nfail_action=dry\n"
         "[dry]\ntype=action\naction=message\nmessage=Empty\n"
         "[fill]\ntype=action\naction=refill\n"
         "[plain]\ntype=item\n" THING);
    flask = type_of("flask");
    scene(flask);
    sr_humans[0].health = 10;
    press();
    check("an item with keep_when_empty stays", sr_items[HELD].active && sr_items[HELD].ammo == 0 && sr_humans[0].health == 20);
    press();
    check("an empty item fails, and fail_action runs", sr_humans[0].health == 20 && messages == 1 && strcmp(last_text, "Empty") == 0);
    ticks(1, 2);
    ticks(1, 0);
    check("a refill fills self", sr_items[HELD].ammo == 1);
    scene(type_of("plain"));
    press();
    check("an item with no action does nothing", sr_items[HELD].active && effects == 0 && messages == 0);
}

static void test_goods(void)
{
    int coin, gift, i, before;

    load("[coin]\ntype=item\n" THING "use_action=buy\nuse2_action=sell\n[gift]\ntype=item\n" THING
         "[buy]\ntype=action\naction=give\nentity=gift\ncount=2\nprice=600\ncooldown=20\n"
         "[sell]\ntype=action\naction=take\nentity=gift\ncount=2\nnext=pay\n"
         "[pay]\ntype=action\naction=money\namount=50\n");
    coin = type_of("coin");
    gift = type_of("gift");
    scene(coin);
    press();
    check("a gift for a price", items_of(gift) == 2 && sr_players[0].money == 400 && sr_humans[0].inventory[1].count == 1);
    sr_players[0].money = 2000;
    press();
    check("a cooldown stops the next one", items_of(gift) == 2 && sr_players[0].money == 2000);
    ticks(20, 0);
    sr_players[0].money = 599;
    press();
    check("no price, no gift", items_of(gift) == 2 && sr_players[0].money == 599);
    ticks(1, 2);
    ticks(1, 0);
    check("a take and its pay", items_of(gift) == 0 && sr_players[0].money == 649);
    ticks(1, 2);
    ticks(1, 0);
    check("a take with too few items fails", sr_players[0].money == 649);
    /* With full hands and pockets a gift fails, and the money stays. */
    for (i = 0; i < 40; i++) {
        ticks(20, 0);
        sr_players[0].money = 1000;
        press();
    }
    before = items_of(gift);
    ticks(20, 0);
    press();
    check("a full inventory costs nothing", items_of(gift) == before && sr_players[0].money == 1000);
}

static void test_mounts(void)
{
    int gun, sight, worn;

    load("[rifle]\ntype=item\n" THING "mount.sight=0,0.1,0\nmount.sight.accepts=sight\nuse_action=make\nuse2_action=drop\nattach_action=told\n"
         "[sight]\ntype=item\n" THING "use_action=put\ndetach_action=told\n"
         "[put]\ntype=action\naction=attach\nmount=sight\n"
         "[make]\ntype=action\naction=attach\nmount=sight\nentity=sight\ntarget=self\n"
         "[drop]\ntype=action\naction=detach\nmount=sight\n"
         "[told]\ntype=action\naction=message\nmessage=Click\n");
    gun = type_of("rifle");
    sight = type_of("sight");
    scene(gun);
    press();
    check("a new item goes on a mount", items_of(sight) == 1 && sr_items[HELD].num_children == 1);
    ticks(1, 0);
    check("the item with the mount has the event attach", messages == 1 && strcmp(last_text, "Click") == 0);
    press();
    check("a mount holds one item", items_of(sight) == 1);
    ticks(1, 2);
    ticks(2, 0);
    check("the piece goes to the empty hand", sr_items[HELD].num_children == 0 && sr_humans[0].inventory[1].count == 1 &&
                                                  sr_items[sr_humans[0].inventory[1].items[0]].type == sight);
    check("the piece has the event detach", messages == 2);

    /* The sight is in the right hand now, and the gun in the left one. */
    scene(sight);
    worn = (int)createitem(gun, &sr_humans[0].pos, NULL, sr_items[HELD].rot);
    linkitem((uint32_t)worn, UINT32_MAX, 0, 1);
    press();
    check("self goes on the thing in the other hand", sr_items[HELD].parent_item == worn && sr_items[HELD].parent_human == -1 && sr_humans[0].inventory[0].count == 0);
}

static void test_repeat(void)
{
    load("[pill]\ntype=item\n" THING "use_action=slow\n"
         "[slow]\ntype=action\naction=heal\namount=5\nrepeat_count=4\nrepeat_delay=10\nconsume=true\nnext=done\n"
         "[done]\ntype=action\naction=message\nmessage=Done\n");
    scene(type_of("pill"));
    sr_humans[0].health = 10;
    press();
    check("the first run is at once and takes the item", sr_humans[0].health == 15 && !sr_items[HELD].active);
    ticks(18, 0);
    check("a run after each delay", sr_humans[0].health == 25 && messages == 0);
    ticks(20, 0);
    check("the runs end, and then next", sr_humans[0].health == 30 && messages == 1);
}

/* Run the action of a bullet at x = 12, between the two players. */
static void blast_at_12(void)
{
    const vec3 start = {10.0f, 5.0f, 10.0f}, speed = {0.1f, 0.0f, 0.0f}, normal = {-1.0f, 0.0f, 0.0f}, place = {12.0f, 5.0f, 10.0f};

    createbullet(CONTENT_BULLET_TYPES_BASE, &start, &speed, 0);
    actions_bullet_hit(0, EVENT_HIT_WALL, -1, PART_COUNT, &place, &normal);
}

/* A car with one corner of 1000 kg. */
static void place_car(float x)
{
    Object *o = &sr_objects[0];

    memset(o, 0, sizeof *o);
    memset(&sr_particles[0], 0, sizeof sr_particles[0]);
    o->active = 1;
    o->type = 1;
    o->health = 100;
    o->num_particles = 1;
    o->pos = sr_particles[0].pos = (vec3){x, 5.0f, 10.0f};
    sr_particles[0].mass = 1000.0f;
}

#define BOMB "[bomb]\ntype=bullet\nmass=0.01\ndrag=0.004\ncaliber=0.008\nlength=0.03\nlifetime=8\nhit_action=boom\n[boom]\ntype=action\naction=blast\nradius=8\n"

/* Give the landscape around the start of the axes a height. */
static void hill(float height)
{
    float *heights = (float *)&sr_data_landscape.heights;
    int x, z;

    for (z = 0; z < 8; z++)
        for (x = 0; x < 8; x++)
            heights[z * 0x801 + x] = height;
}

static void test_blast(void)
{
    load(BOMB "damage=40\nfalloff=0\n");
    scene(-1);
    place_human(1, 19.0f);
    blast_at_12();
    check("a blast has the speed of sound with no key", sr_humans[0].health == 60 && sr_humans[1].health == 100);
    ticks(1, 0);
    check("falloff=0 has the full damage up to the radius", sr_humans[0].health == 60 && sr_humans[1].health == 60);

    load(BOMB "damage=100\nfalloff=2\n");
    scene(-1);
    place_human(0, 8.0f);
    place_human(1, 21.0f);
    blast_at_12();
    check("falloff=2 has a quarter of the damage in the middle", abs(sr_humans[0].health - 75) <= 1 && sr_humans[1].health == 100);

    load(BOMB "push=6m/s\npush.vehicle=3m/s\nfalloff=0\n");
    scene(-1);
    place_car(14.0f);
    blast_at_12();
    check("push.vehicle is the speed of a vehicle", fabsf(vectorlength(&sr_particles[0].vel) - 0.05f) < 0.001f);
    check("push stays the speed of a person", fabsf(vectorlength(&sr_humans[0].bones[1].vel) - 0.1f) < 0.001f);

    load(BOMB "push=6m/s\npush_up=6m/s\npush.vehicle=0\npush_up.vehicle=3m/s\nfalloff=0\n");
    scene(-1);
    place_car(14.0f);
    blast_at_12();
    check("push_up.vehicle is the speed up of a vehicle", fabsf(sr_particles[0].vel.y - 0.05f) < 0.001f && fabsf(sr_particles[0].vel.x) < 0.001f);
    sr_objects[0].active = 0;

    load(BOMB "ragdoll_time=2s\nfalloff=0\n");
    scene(-1);
    human_ragdoll_ticks[0] = human_ragdoll_ticks[1] = 0;
    sr_players[1].godmode = 1;
    blast_at_12();
    check("ragdoll_time makes a person limp with no damage", sr_humans[0].health == 100 && human_ragdoll_ticks[0] == 120 && human_is_limp(&sr_humans[0]));
    check("ragdoll_time does nothing to a person with godmode", human_ragdoll_ticks[1] == 0);
    sr_humans[0].vehicle_id = 0;
    check("a seat holds a limp person", !human_is_limp(&sr_humans[0]));
    sr_players[1].godmode = 0;
    human_ragdoll_ticks[0] = 0;

    load(BOMB "damage=40\nfalloff=0\nwave_speed=60m/s\n");
    scene(-1);
    place_human(0, 11.5f);
    place_human(1, 16.5f);
    blast_at_12();
    check("a wave starts at the center", sr_humans[0].health == 60 && sr_humans[1].health == 100);
    ticks(3, 0);
    check("a wave takes time to a thing far away", sr_humans[1].health == 100);
    ticks(2, 0);
    check("a wave comes to a thing one time", sr_humans[0].health == 60 && sr_humans[1].health == 60);
    ticks(10, 0);
    check("a wave ends at the radius", sr_humans[0].health == 60 && sr_humans[1].health == 60);

    load(BOMB "damage=40\nfalloff=0\nwave_speed=0\n");
    scene(-1);
    place_human(1, 19.0f);
    blast_at_12();
    check("wave_speed=0 is everywhere at once", sr_humans[0].health == 60 && sr_humans[1].health == 60);

    load(BOMB "damage=40\ncondition=height>3m\n");
    scene(-1);
    blast_at_12();
    check("the height of a place with no ground under it", sr_humans[0].health < 100);
    load(BOMB "damage=40\ncondition=height<3m\n");
    scene(-1);
    blast_at_12();
    check("a condition on the height", sr_humans[0].health == 100);
    /* A hill of 10 m is over the place, and there is nothing under it. */
    hill(10.0f);
    scene(-1);
    blast_at_12();
    hill(0.0f);
    check("a place inside a hill has the height 0", sr_humans[0].health < 100);
}

/* A flat pane with two sides, in the block type 1. */
static void place_window(int x, int y, int z)
{
    static const vec3 corners[4] = {{0.5f, 0.0f, 0.0f}, {0.5f, 1.0f, 0.0f}, {0.5f, 1.0f, 1.0f}, {0.5f, 0.0f, 1.0f}};
    static const int faces[2][4] = {{0, 1, 2, 3}, {3, 2, 1, 0}};
    AreaBlock *type = &sr_data_area_block[1];

    type->num_verts = 4;
    type->verts = (int)(intptr_t)corners;
    type->faces = (int)(intptr_t)faces;
    type->num_faces = type->num_hideable = 2;
    area_createsector(0, (uint32_t)area_createchunk(0, 0, 0, 0), x >> 3, y >> 3, z >> 3);
    area_interior_setblock(0, x, y, z, BLOCK_SPEC | 1u);
}

/* A car with "count" windows of one meter. */
static void place_glass_car(float x, int count)
{
    Object *o = &sr_objects[0];
    int i;

    place_car(x);
    o->verts[0].pos = (vec3){x, 5.0f, 10.0f};
    o->verts[1].pos = (vec3){x, 6.0f, 10.0f};
    o->verts[2].pos = (vec3){x, 6.0f, 11.0f};
    o->num_faces = count + 1;
    for (i = 0; i < count; i++) {
        o->faces[i].corners = 3;
        o->faces[i].verts[1] = 1;
        o->faces[i].verts[2] = 2;
        o->faces[i].is_window = 1;
        o->faces[i].health = 8;
    }
    o->faces[count] = o->faces[0];
    o->faces[count].is_window = 0;
}

static int whole_panes(int count)
{
    int i, whole = 0;

    for (i = 0; i < count; i++)
        whole += sr_objects[0].faces[i].health > 0;
    return whole;
}

static void test_glass(void)
{
    static int no_chunk = -1;
    static const vec3 origin = {0};
    Area *area = &sr_data_area[0];
    int events;

    load(BOMB "damage=1\nwave_speed=0\n");
    scene(-1);
    place_glass_car(18.0f, 2);
    blast_at_12();
    events = (int)sr_numofevents;
    ticks(1, 0);
    check("a blast breaks the windows of a vehicle", whole_panes(2) == 0 && (int)sr_numofevents == events + 2);
    check("a side with no glass stays", sr_objects[0].faces[2].health == 8);
    ticks(5, 0);
    check("a broken window does not break again", (int)sr_numofevents == events + 2);

    scene(-1);
    place_glass_car(22.0f, 1);
    blast_at_12();
    ticks(3, 0);
    check("the glass past the radius stays", whole_panes(1) == 1 && blast_glass_waiting() == 0);
    load(BOMB "glass_range=20m\n");
    scene(-1);
    place_glass_car(22.0f, 1);
    blast_at_12();
    ticks(3, 0);
    check("glass_range breaks it with no damage", whole_panes(1) == 0 && sr_humans[0].health == 100);
    load(BOMB "damage=1\nglass_range=0\n");
    scene(-1);
    place_glass_car(14.0f, 1);
    blast_at_12();
    ticks(3, 0);
    check("glass_range=0 breaks none", whole_panes(1) == 1);

    load(BOMB "damage=1\nwave_speed=60m/s\n");
    scene(-1);
    place_glass_car(18.0f, 1);
    blast_at_12();
    ticks(4, 0);
    check("the glass waits for the wave", whole_panes(1) == 1);
    ticks(5, 0);
    check("the wave breaks it when it comes", whole_panes(1) == 0);

    load(BOMB "damage=1\n");
    scene(-1);
    place_glass_car(14.0f, 100);
    blast_at_12();
    ticks(1, 0);
    check("a tick breaks only some of the glass", whole_panes(100) == 36);
    /* A client that is far behind slows the glass, but it does not stop it. */
    sr_data_numofconnections = 1;
    sr_data_connection[0].event_ack = ((int)sr_numofevents - 100) & 0xffff;
    ticks(1, 0);
    check("a slow client gets fewer events", whole_panes(100) == 34);
    sr_data_numofconnections = 0;
    ticks(10, 0);
    check("all of it breaks in the end", whole_panes(100) == 0);
    sr_objects[0].active = 0;

    area->active = 1;
    area->origin = origin;
    area->axes[0].x = area->axes[1].y = area->axes[2].z = 1.0f;
    area->size_x = area->size_y = area->size_z = 1;
    area->block_size = area->inv_block_size = 1.0f;
    area->chunk_index = (int)(intptr_t)&no_chunk;
    place_window(16, 4, 9);
    scene(-1);
    blast_at_12();
    events = (int)sr_numofevents;
    ticks(1, 0);
    check("a blast breaks the window of a building", area_interior_getblock(0, 16, 4, 9) == (BLOCK_SPEC | 3u << 16 | 1u) && (int)sr_numofevents == events + 1);
    scene(-1);
    blast_at_12();
    ticks(2, 0);
    check("a broken window of a building stays broken", (int)sr_numofevents == events + 1);
    area->active = 0;
}

static void test_bullets(void)
{
    const vec3 start = {10.0f, 5.0f, 10.0f}, speed = {0.1f, 0.0f, 0.0f}, normal = {-1.0f, 0.0f, 0.0f};
    int number;

    load("[bomb]\ntype=bullet\nmass=0.01\ndrag=0.004\ncaliber=0.008\nlength=0.03\nlifetime=8\nhit_action=boom\nhit_body_action=sting\nexpire_action=late\nexpire_effect=overrosa:smoke\n"
         "[boom]\ntype=action\naction=blast\nradius=4\ndamage=80\npush=6m/s\npush_up=9m/s\neffect=overrosa:sparks\n"
         "[sting]\ntype=action\naction=damage\ndamage=20\ndamage.head=70\nstun=2\n"
         "[late]\ntype=action\naction=message\nmessage=Late\n");
    number = CONTENT_BULLET_TYPES_BASE;
    scene(-1);
    place_human(1, 14.0f);
    createbullet(number, &start, &speed, 0);
    {
        const vec3 wall = {12.0f, 5.0f, 10.0f};

        actions_bullet_hit(0, EVENT_HIT_WALL, -1, PART_COUNT, &wall, &normal);
    }
    check("a blast hurts more in its center", sr_humans[0].health < 70 && sr_humans[0].health > 50 && abs(sr_humans[0].health - sr_humans[1].health) < 8);
    check("a blast pushes away", sr_humans[0].bones[1].vel.x < -0.01f && sr_humans[1].bones[1].vel.x > 0.01f);
    check("push_up of a blast throws people in the air", sr_humans[0].bones[1].vel.y > 0.05f && sr_humans[1].bones[1].vel.y > 0.05f);
    check("the effect of a blast is at its place", effects == 1 && last_effect.follow == ACTION_AT_PLACE && fabsf(last_effect.pos.x - 12.0f) < 0.2f);

    place_human(1, 14.0f);
    actions_bullet_hit(0, EVENT_HIT_BODY, 1, PART_HEAD, &sr_humans[1].pos, &normal);
    check("a hit of the head has its damage", sr_humans[1].health == 30 && sr_humans[1].stun_timer == 140);
    actions_bullet_hit(0, EVENT_HIT_BODY, 1, PART_LEG, &sr_humans[1].pos, &normal);
    check("a hit of another part", sr_humans[1].health == 10);
    effects = 0;
    bullettimetolive();
    ticks(1, 0);
    check("a bullet does not expire before its time", messages == 0);
    {
        int i;

        for (i = 0; i < 12; i++)
            bullettimetolive();
    }
    check("a bullet that expires", effects == 1 && messages == 1 && last_effect.effect == EFFECT_BASE_FIRST + BASE_SMOKE);
}

static void test_things(void)
{
    int rock;

    load("[box]\ntype=item\n" THING "use_action=put\nuse2_action=throw\ndrop_action=gone\npickup_effect=overrosa:dust\n[rock]\ntype=item\n" THING
         "[put]\ntype=action\naction=spawn\nentity=rock\ncount=3\n"
         "[throw]\ntype=action\naction=launch\nentity=rock\nspeed=12m/s\n"
         "[gone]\ntype=action\naction=remove\ntarget=nearby\nradius=5\nentity=rock\n");
    rock = type_of("rock");
    scene(type_of("box"));
    check("the effect of a pickup comes from the server", effects == 1 && last_effect.effect == EFFECT_BASE_FIRST + BASE_DUST);
    press();
    check("the release after an action picks nothing up", actions_use_released(sr_items[HELD].parent_human) == 1 &&
                                                              actions_use_released(sr_items[HELD].parent_human) == 0);
    check("a spawn", items_of(rock) == 3 && sr_items[1].pos.z < 9.6f && sr_items[1].parent_human == -1);
    {
        const vec3 *rot = sr_items[1].rot;
        vec3 up;

        /* crossproduct(out, a, b) is b x a, so this is z x x. A mirror gives the opposite of y. */
        crossproduct(&up, &rot[0], &rot[2]);
        check("a new thing stands up and is not a mirror", rot[1].y > 0.9f && dotproduct(&up, &rot[1]) > 0.99f);
    }
    ticks(1, 2);
    ticks(1, 0);
    check("a launch gives a speed", items_of(rock) == 4 && vectorlength(&sr_items[4].vel) > 0.15f);
    linkitem(HELD, 0xffffffff, -1, 0);
    ticks(1, 0);
    check("a drop takes the rocks near it away", items_of(rock) == 0 && sr_items[HELD].active);
}

static void test_chains(void)
{
    load("[wheel]\ntype=item\n" THING "use_action=one\nuse2_action=missing\n"
         "[one]\ntype=action\naction=money\namount=1\nnext=two\n[two]\ntype=action\naction=money\namount=1\nnext=one\n");
    scene(type_of("wheel"));
    press();
    check("a chain with no end stops at its limit", sr_players[0].money == 1000 + 16);
    ticks(1, 2);
    check("a name with no action does nothing", sr_players[0].money == 1016);
    /* A client in a network game runs no action. */
    sr_server = 0;
    actions_item_event(HELD, EVENT_USE);
    actions_item_tick(HELD);
    sr_server = 1;
    check("a client runs no action", sr_players[0].money == 1016);
}

/* ---- the statuses ---- */

#define ON_USER "[give]\ntype=action\naction=add_status\nstatus=poison\nfail_action=no\n[no]\ntype=action\naction=message\nmessage=No\n"

static void test_statuses(void)
{
    int poison;

    load("[vial]\ntype=item\n" THING "use_action=give\nuse2_action=cure\n" ON_USER
         "[cure]\ntype=action\naction=remove_status\nstatus=poison\ncondition=status.poison\nfail_action=no\n"
         "[poison]\ntype=status\nduration=100\ntick_delay=20\nstart_effect=overrosa:smoke\ntick_action=hurt\nend_action=told\n"
         "[hurt]\ntype=action\naction=damage\ndamage=5\n[told]\ntype=action\naction=message\nmessage=Over\n");
    poison = status_find("act", "poison");
    check("a status has its number", poison == 1 && status_find("act", "nothing") == STATUS_NONE && status_find("other", "act:poison") == poison);
    scene(type_of("vial"));
    ticks(1, 2);
    ticks(1, 0);
    check("a condition with a status that the player does not have", messages == 1 && strcmp(last_text, "No") == 0);
    press();
    check("a status starts with its effect", human_has_status(0, poison) && !human_has_status(1, poison) && effects == 1 && last_effect.follow == ACTION_AT_HUMAN);
    check("the player sees the status and its time", status_now[0] == poison && status_time[0] > 95 && status_time[0] <= 100);
    ticks(60, 0);
    check("a tick with no target hurts the player that has it", sr_humans[0].health == 85 && sr_humans[1].health == 100);
    ticks(60, 0);
    check("the last tick, and then the end", sr_humans[0].health == 75 && !human_has_status(0, poison) && messages == 2 && strcmp(last_text, "Over") == 0);
    check("the status leaves the screen", status_now[0] == STATUS_NONE);
    press();
    ticks(10, 0);
    ticks(1, 2);
    ticks(2, 0);
    check("an action takes the status away, and its end comes", !human_has_status(0, poison) && messages == 3 && sr_humans[0].health == 75);
    /* A second dose starts the time again. */
    press();
    ticks(60, 0);
    press();
    ticks(60, 0);
    check("a second dose with refresh", human_has_status(0, poison) && effects == 3);
    ticks(60, 0);
    check("and its end", !human_has_status(0, poison));
    status_fails = 1;
    status_calls = 0;
    press();
    ticks(50, 0);
    check("a packet that does not go out comes again, but not in each tick", status_calls == 1);
    status_fails = 0;
    ticks(20, 0);
    check("and then it goes out", status_now[0] == poison && status_time[0] < 60);
}

static void test_status_changes(void)
{
    const StatusScales *scales;
    int i;

    load("[slow]\ntype=status\nduration=100\nstacking=extend\nmax_duration=250\nwalk_scale=0.5\njump_scale=0\ndamage_scale=2\ndamage_scale.head=0\n"
         "[fast]\ntype=status\nstacking=ignore\nrun_scale=4\n[wild]\ntype=status\nrun_scale=10\n[plain]\ntype=status\n");
    scene(-1);
    check("no status, no change", human_status_scales(&sr_humans[0]) == NULL && human_status_damage(&sr_humans[0], 7, PART_HEAD) == 7);
    human_status_add(0, 4, 0);
    check("a status with no scale changes nothing", human_status_scales(&sr_humans[0]) == NULL);
    check("a status starts", human_status_add(0, 1, 0) == 1 && human_status_add(0, 2, 0) == 1 && human_status_add(0, 99, 0) == 0 && human_status_add(-1, 1, 0) == 0);
    scales = human_status_scales(&sr_humans[0]);
    check("the scales of two statuses", scales != NULL && scales->walk == 0.5f && scales->run == 2.0f && scales->jump == 0.0f);
    check("the damage of each part", human_status_damage(&sr_humans[0], 7, PART_HEAD) == 0 && human_status_damage(&sr_humans[0], 7, PART_LEG) == 14 &&
                                         human_status_damage(&sr_humans[0], 120, PART_COUNT) == 240);
    human_status_add(0, 3, 0);
    check("the scales have a limit", human_status_scales(&sr_humans[0])->run == 10.0f);
    check("a second dose with ignore changes nothing", human_status_add(0, 2, 0) == 0);
    check("a second dose adds up to the limit", human_status_add(0, 1, 0) == 1 && human_status_add(0, 1, 0) == 1 && human_status_add(0, 1, 0) == 0);
    for (i = 0; i < 249; i++)
        ticks(1, 0);
    check("the time of the limit", human_has_status(0, 1));
    ticks(1, 0);
    check("and its end", !human_has_status(0, 1) && human_has_status(0, 2) && human_status_scales(&sr_humans[0])->walk == 1.0f);
    check("a status with no end shows no time", status_now[1] == 0 && status_now[2] == 2 && status_time[2] == 0);
    human_status_add(0, 1, 6000);
    ticks(1, 0);
    status_time[1] = 0;
    ticks(306, 0);
    check("the time goes out again", status_time[1] > 0 && status_time[1] < 6000);
    status_calls = 0;
    ticks(280, 0);
    check("and not often", status_calls <= 1);
    human_status_remove(0, 1);
    ticks(1, 0);
    human_status_add(0, 1, 600);
    status_calls = 0;
    ticks(300, 0);
    check("the last seconds go out each second", status_calls >= 4 && status_calls <= 6);
}

/* More statuses than a player can have, with a time of a year. */
static void test_status_limits(void)
{
    static char text[STATUS_SLOTS * 64];
    size_t used = 0;
    int i, seen = 0;

    for (i = 0; i < STATUS_SLOTS + 1; i++)
        used += (size_t)snprintf(text + used, sizeof text - used, "[s%d]\ntype=status\nduration=365d\nstacking=extend\n", i);
    load(text);
    scene(-1);
    ticks(1, 0);
    warnings = 0;
    for (i = 1; i <= STATUS_SLOTS; i++)
        seen += human_status_add(0, i, 0);
    check("a player has 256 statuses", seen == STATUS_SLOTS && warnings == 0);
    check("one more does not fit, and the console says it", human_status_add(0, STATUS_SLOTS + 1, 0) == 0 && warnings == 1 &&
                                                               strcmp(last_warning, "act: [s256] status not added to human 0: too many statuses (max 256)") == 0);
    human_status_add(0, STATUS_SLOTS + 1, 0);
    check("the console does not say it each time", warnings == 1);
    human_status_add(0, 1, 0);
    status_calls = 0;
    ticks(1, 0);
    check("the player sees all of them at once", status_calls >= STATUS_SLOTS && status_now[STATUS_SLOTS - 1] == STATUS_SLOTS);
    check("a time does not go past a year", status_time[0] > 0 && status_time[0] <= STATUS_TIME_MAX && status_time[0] > STATUS_TIME_MAX - 10);
    status_calls = 0;
    memset(status_time, 0, sizeof status_time);
    ticks(600, 0);
    check("the times take turns", status_calls > 0 && status_calls <= 100);
    ticks(1300, 0);
    for (i = seen = 0; i < STATUS_SLOTS; i++)
        seen += status_time[i] > 0;
    check("and each one comes", seen == STATUS_SLOTS);
}

static void test_status_death(void)
{
    load("[ill]\ntype=status\nend_action=told\n[mark]\ntype=status\nkeep_on_death=true\nduration=500\n[told]\ntype=action\naction=message\nmessage=Over\n");
    scene(-1);
    human_status_add(0, 1, 0);
    human_status_add(0, 2, 0);
    ticks(1, 0);
    sr_humans[0].health = 0;
    ticks(1, 0);
    check("a death ends a status with its event", !human_has_status(0, 1) && human_has_status(0, 2) && messages == 1);
    check("a dead player gets no status", human_status_add(0, 1, 0) == 0);
    /* The player leaves the body and gets a new one. */
    sr_humans[0].player_id = -1;
    sr_players[0].human_id = -1;
    ticks(3, 0);
    check("the body has it no more", !human_has_status(0, 2));
    place_human(2, 14.0f);
    sr_humans[2].player_id = 0;
    sr_players[2].active = 0;
    sr_players[0].human_id = 2;
    ticks(1, 0);
    check("the next human of the player has it", human_has_status(2, 2) && messages == 1);
    ticks(500, 0);
    check("its time went on", !human_has_status(2, 2));
    human_status_add(2, 1, 0);
    statuses_human_created(2);
    check("a new human at the same index has none", !human_has_status(2, 1));
    human_status_add(2, 1, 0);
    sr_game.round_number++;
    ticks(1, 0);
    check("a new round ends each status", !human_has_status(2, 1) && messages == 1);
    sr_humans[2].active = 0;
}

/* Every human of the game goes, as in resetgame(). */
static void next_round(void)
{
    int i;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        sr_humans[i].active = 0;
    for (i = 0; i < 256; i++)
        sr_players[i].human_id = -1;
    sr_game.round_number++;
    ticks(1, 0);
}

static void spawn(int player, int human)
{
    const int account = sr_players[player].account;

    place_human(human, 14.0f);
    sr_players[human].active = human == player;
    sr_players[player].account = account;
    sr_humans[human].player_id = player;
    sr_humans[human].account = sr_players[player].account;
    sr_players[player].human_id = human;
    ticks(1, 0);
}

static void disconnect(int player)
{
    sr_humans[sr_players[player].human_id].player_id = -1;
    sr_players[player].active = 0;
    ticks(1, 0);
}

static void connect(int player, int account)
{
    sr_players[player].active = 1;
    sr_players[player].account = account;
    sr_players[player].human_id = -1;
    ticks(1, 0);
}

static void test_status_round(void)
{
    enum { PLAIN = 1, ROUND, LEAVE, BOTH, DEATH };

    load("[plain]\ntype=status\nend_action=told\n[round]\ntype=status\nkeep_on_round_end=true\nduration=100\n"
         "[leave]\ntype=status\nkeep_on_disconnect=true\nduration=100\n[both]\ntype=status\nkeep_on_round_end=true\nkeep_on_disconnect=true\n"
         "[death]\ntype=status\nkeep_on_death=true\nkeep_on_disconnect=true\n[told]\ntype=action\naction=message\nmessage=Over\n");
    scene(-1);
    sr_players[0].account = 7;
    sr_players[1].account = 8;
    spawn(0, 0);
    human_status_add(0, PLAIN, 0);
    human_status_add(0, ROUND, 0);
    human_status_add(0, LEAVE, 0);
    ticks(40, 0);
    next_round();
    ticks(200, 0);
    spawn(0, 3);
    check("only keep_on_round_end goes to the next round", human_has_status(3, ROUND) && !human_has_status(3, PLAIN) && !human_has_status(3, LEAVE));
    ticks(50, 0);
    check("the time stops between two rounds", human_has_status(3, ROUND));
    ticks(15, 0);
    check("and goes on after that", !human_has_status(3, ROUND));

    /* The body waits, and the player comes back to it. */
    human_status_add(3, PLAIN, 0);
    human_status_add(3, LEAVE, 0);
    human_status_add(3, BOTH, 0);
    disconnect(0);
    ticks(10, 0);
    check("the body of a player that left keeps each status", human_has_status(3, PLAIN) && human_has_status(3, LEAVE));
    connect(4, 7);
    sr_humans[3].player_id = 4;
    sr_players[4].human_id = 3;
    ticks(1, 0);
    check("the player comes back to the same body", human_has_status(3, PLAIN) && human_has_status(3, LEAVE) && human_has_status(3, BOTH));

    /* The body goes away before the player comes back. */
    disconnect(4);
    sr_humans[3].active = 0;
    ticks(300, 0);
    connect(4, 9);
    spawn(4, 5);
    check("another account gets nothing", !human_has_status(5, LEAVE) && !human_has_status(5, BOTH));
    connect(6, 7);
    spawn(6, 6);
    check("a new body has only keep_on_disconnect", human_has_status(6, LEAVE) && human_has_status(6, BOTH) && !human_has_status(6, PLAIN));
    ticks(60, 0);
    check("the time stops while the player is away", human_has_status(6, LEAVE));
    ticks(40, 0);
    check("and goes on in the new body", !human_has_status(6, LEAVE) && human_has_status(6, BOTH));

    /* A round ends while the player is away. */
    human_status_add(6, LEAVE, 0);
    human_status_add(6, ROUND, 0);
    disconnect(6);
    next_round();
    connect(6, 7);
    spawn(6, 6);
    check("a round and a disconnect need both keys", human_has_status(6, BOTH) && !human_has_status(6, LEAVE) && !human_has_status(6, ROUND));

    /* The body dies while the player is away. */
    human_status_add(6, DEATH, 0);
    disconnect(6);
    sr_humans[6].health = 0;
    sr_humans[6].account = -1;
    ticks(1, 0);
    sr_humans[6].active = 0;
    ticks(1, 0);
    connect(6, 7);
    spawn(6, 6);
    check("a death and a disconnect need both keys", human_has_status(6, DEATH) && !human_has_status(6, BOTH));

    /* The player leaves between two bodies, and another one takes its place in the same tick. */
    sr_humans[6].health = 0;
    ticks(1, 0);
    sr_humans[6].player_id = -1;
    sr_players[6].human_id = -1;
    ticks(1, 0);
    sr_players[6].account = 10;
    spawn(6, 5);
    check("another player in the same place gets nothing", !human_has_status(5, DEATH));
    connect(4, 7);
    spawn(4, 3);
    check("the player finds the status again", human_has_status(3, DEATH));
    check("a new round and a disconnect start no event", messages == 0);
    next_round();
    sr_players[0].account = sr_players[1].account = 0;
    for (int i = 2; i < 8; i++)
        sr_players[i].active = 0;
}

/* The engine of a vehicle: its events come one time for each change, also when the driver is not there any more. */
static void test_engine(void)
{
    Object *o = &sr_objects[3];

    load("[van]\ntype=vehicle\nparent=overrosa:town\nengine_start_action=hello\nengine_stop_action=bye\nengine_start_effect=overrosa:smoke\n"
         "[hello]\ntype=action\naction=message\nmessage=on\n[bye]\ntype=action\naction=message\nmessage=off\n");
    scene(0);
    memset(o, 0, sizeof *o);
    actions_object_created(3);
    o->active = 1;
    o->type = CONTENT_OBJECT_TYPES_BASE;
    messages = effects = 0;
    ticks(3, 0);
    check("an engine that is off starts no event", messages == 0 && effects == 0);
    sr_humans[HELD].vehicle_id = 3;
    sr_humans[HELD].vehicle_seat = 0;
    o->rpm_net = 900;
    ticks(1, 0);
    check("engine_start for the driver", messages == 1 && effects == 1 && !strcmp(last_text, "on"));
    o->rpm_net = 2000;
    ticks(5, 0);
    check("only one time", messages == 1 && effects == 1);
    sr_humans[HELD].vehicle_id = -1;
    o->rpm_net = 0;
    ticks(1, 0);
    check("engine_stop for the driver that left", messages == 2 && !strcmp(last_text, "off"));
    o->rpm_net = 900;
    ticks(1, 0);
    o->active = 0;
    messages = 0;
    ticks(2, 0);
    check("a vehicle that goes away has no event", messages == 0);
}

static void test_states(void)
{
    static const vec3 rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const int lamp = entity_state_number("lamp"), blink = entity_state_number("Blink");
    Object *o = &sr_objects[3];
    int gun, torch, piece, calls;

    load("[torch]\ntype=item\n" THING "state.lamp=off\nstate.blink=on\nuse_action=flip\n"
         "[rifle]\ntype=item\n" THING "mount.rail=0,0.1,0\nmount.rail.accepts=torch\nuse_action=flip\n"
         "[flip]\ntype=action\naction=set_state\nstate=lamp\nvalue=toggle\nnext=told\n"
         "[told]\ntype=action\naction=message\ncondition=self.state.lamp\nmessage=Light\nfail_action=dark\n"
         "[dark]\ntype=action\naction=message\nmessage=Dark\n"
         "[van]\ntype=vehicle\nparent=overrosa:town\nstate.siren=off\nlight.stop.condition=state.brake\nlight.stop.attach_point=0,0,2\n");
    torch = type_of("torch");
    gun = type_of("rifle");
    scene(torch);
    check("a new item has the states of the record", !entity_state_is(STATES_ITEM, HELD, lamp) && entity_state_is(STATES_ITEM, HELD, blink));
    check("an item in the hand is held", entity_state_is(STATES_ITEM, HELD, ENTITY_HELD) && !entity_state_is(STATES_ITEM, HELD, ENTITY_OPEN));
    calls = state_calls;
    ticks(8, 0);
    check("nothing goes out for a new thing", state_calls == calls);
    press();
    ticks(8, 0);
    check("set_state changes the state", entity_state_is(STATES_ITEM, HELD, lamp) && entity_state_is(STATES_ITEM, HELD, blink));
    check("a condition reads it", messages == 1 && !strcmp(last_text, "Light"));
    check("the player gets it one time", state_calls == calls + 1 && last_state.entity == WIRE_LOOK_ITEM && last_state.index == HELD && last_state.own == 3 && last_state.game == 0);
    press();
    ticks(8, 0);
    check("toggle changes it back", !entity_state_is(STATES_ITEM, HELD, lamp) && !strcmp(last_text, "Dark") && state_calls == calls + 2 && last_state.own == 2);
    press();
    deleteitem(HELD);
    createitem(torch, &sr_humans[0].pos, NULL, rot);
    calls = state_calls;
    ticks(8, 0);
    check("the next item with the number is new", !entity_state_is(STATES_ITEM, HELD, lamp) && state_calls == calls);

    scene(gun);
    piece = (int)createitem(torch, &sr_humans[0].pos, NULL, rot);
    check("the piece goes on", linkitem(HELD, (uint32_t)piece, -1, 0));
    press();
    check("a piece on a gun gets the state", entity_state_is(STATES_ITEM, piece, lamp) && !entity_state_is(STATES_ITEM, HELD, lamp));
    check("the piece is held with its gun", entity_state_is(STATES_ITEM, piece, ENTITY_HELD));

    scene(0);
    memset(o, 0, sizeof *o);
    actions_object_created(3);
    o->active = 1;
    o->type = CONTENT_OBJECT_TYPES_BASE;
    o->health = 100;
    o->brake = 1.0f;
    ticks(8, 0);
    check("a parked vehicle does not brake", entity_states_game(STATES_OBJECT, 3) == STATE_BIT(ENTITY_ALWAYS));
    sr_humans[0].vehicle_id = 3;
    sr_humans[0].vehicle_seat = 0;
    calls = state_calls;
    ticks(8, 0);
    check("the driver brakes", entity_state_is(STATES_OBJECT, 3, ENTITY_OCCUPIED) && entity_state_is(STATES_OBJECT, 3, ENTITY_BRAKE) && state_calls == calls + 1 &&
                                   last_state.entity == WIRE_LOOK_OBJECT && last_state.index == 3 && last_state.game == WIRE_ENTITY_STATE_BRAKE);
    o->brake = 0.0f;
    o->health = 0;
    check("a server changes the state of a vehicle", entity_state_set(STATES_OBJECT, 3, entity_state_number("siren"), ACTION_ON));
    ticks(8, 0);
    check("a broken vehicle", state_calls == calls + 2 && last_state.game == WIRE_ENTITY_STATE_BROKEN && last_state.own == 1);
    sr_players[0].active = 0;
    ticks(1, 0);
    sr_players[0].active = 1;
    ticks(8, 0);
    check("a new player gets what is not as in the record", state_calls >= calls + 3 && last_state.index == 3 && last_state.own == 1);
    check("a thing with no record has no own state", !entity_state_set(STATES_OBJECT, 5, lamp, ACTION_ON) && !entity_state_is(STATES_OBJECT, 5, lamp));
    o->active = 0;
    sr_humans[0].vehicle_id = -1;
}

/* The number of the condition "combat", for the user of an action. */
static int is_fight(const char *text, int human)
{
    Condition condition;

    return condition_read(text, &condition, NULL, 0) && actions_condition_true(&condition, human, -1, -1);
}

static void test_combat(void)
{
    const vec3 far_away = {200.0f, 5.0f, 10.0f}, along = {1.0f, 0.0f, 0.0f}, away = {0.0f, 0.0f, 1.0f};
    float before;
    int i;

    load("[bomb]\ntype=bullet\nmass=0.01\ndrag=0.004\ncaliber=0.008\nlength=0.03\nlifetime=8\nhit_action=boom\n"
         "[boom]\ntype=action\naction=blast\nradius=4\ndamage=30\n[rules]\ntype=combat\nduration=2s\nthreshold=0\n");
    scene(-1);
    place_human(1, 14.0f);
    check("nobody is in a fight", is_fight("!combat, !spectator", 0) && !is_fight("combat", 0));
    combat_hurt(-1, 0, 40, COMBAT_BULLET);
    combat_hurt(0, 0, 40, COMBAT_BULLET);
    check("a wound from nobody or from the own hand starts none", !is_fight("combat", 0));
    combat_hurt(0, 1, 40, COMBAT_BULLET);
    check("a hit counts for both", is_fight("combat>=40, combat<=40", 0) && is_fight("combat>=40", 1));
    for (i = 0; i < 60; i++)
        combat_tick();
    check("and falls", is_fight("combat>=19, combat<=21", 0));
    for (i = 0; i < 60; i++)
        combat_tick();
    check("until the fight ends", is_fight("!combat", 0) && is_fight("!combat", 1));
    combat_shot(0, &far_away, &along);
    check("a shot that nobody hears", combat_level(1) == 0.0f);
    combat_shot(0, &sr_humans[0].pos, &away);
    before = combat_level(1);
    check("a near shot counts for the others only", before > 0.0f && combat_level(0) == 0.0f);
    combat_reload();
    combat_shot(0, &sr_humans[0].pos, &along);
    check("and more when the bullet goes past", combat_level(1) > before);
    combat_reload();
    {
        const vec3 start = {13.0f, 5.0f, 10.0f}, speed = {0.1f, 0.0f, 0.0f}, wall = {13.5f, 5.0f, 10.0f}, normal = {-1.0f, 0.0f, 0.0f};

        createbullet(CONTENT_BULLET_TYPES_BASE, &start, &speed, 0);
        actions_bullet_hit(0, EVENT_HIT_WALL, -1, PART_COUNT, &wall, &normal);
    }
    check("a blast of a player", sr_humans[1].health < 100 && combat_level(1) >= 10.0f && combat_level(0) > 0.0f);
    sr_game.state = 2;
    sr_game.gametype = 3;
    sr_game.timer = 45 * 60;
    sr_game.start_angle_a = 0.3f;
    check("the sun of a round is up", is_fight("!night", 0));
    check("the time of the round", is_fight("round_time<1min, round_time>=45s", 0) && !is_fight("hour>0", 0));
    sr_game.gametype = 4;
    sr_data_game_world.clock = 17 * 216000 + 108000;
    check("the hour of the world", is_fight("hour>=17.5, hour<18", 0) && !is_fight("round_time<1min", 0));
    check("the night of the world", is_fight("night", 0));
    sr_data_game_world.clock = 17 * 216000;
    check("no night before 17:20", !is_fight("night", 0));
    sr_data_game_world.clock = 6 * 216000;
    check("night before 6:40", is_fight("night", 0));
    sr_data_game_world.clock = 7 * 216000;
    check("no night at 7", !is_fight("night", 0));
    sr_game.state = sr_game.gametype = 0;
    sr_humans[0].health = 0;
    check("a dead player only watches", is_fight("spectator", 0));
    sr_humans[0].health = 100;
}

static void key(int player, int number, int is_down)
{
    input_mods_event(player, INPUT_VALUE(number, is_down));
    actions_tick();
}

static void test_inputs(void)
{
    const int lamp = entity_state_number("lamp");
    Object *o = &sr_objects[3];

    load("[torch]\ntype=item\n" THING "state.lamp=off\n[van]\ntype=vehicle\nparent=overrosa:town\nstate.lamp=off\n"
         "[on]\ntype=action\naction=set_state\nstate=lamp\nvalue=on\n[off]\ntype=action\naction=set_state\nstate=lamp\nvalue=off\n"
         "[say]\ntype=action\naction=message\nmessage=Press {input.hold}\n"
         "[hold]\ntype=input\nkey=H\npress_action=on\nrelease_action=off\npress_effect=overrosa:magazine\n"
         "[drive]\ntype=input\ncondition=driver\npress_action=say\nrelease_action=say\n");
    scene(type_of("torch"));
    ticks(8, 0);
    key(0, 0, 1);
    check("a key acts on the item in the hand", entity_state_is(STATES_ITEM, HELD, lamp) && effects == 1);
    key(0, 0, 0);
    check("the release of the key", !entity_state_is(STATES_ITEM, HELD, lamp) && effects == 1);
    key(0, 0, 1);
    key(0, 0, 0);
    key(0, 0, 0);
    check("a release with no press does nothing", !entity_state_is(STATES_ITEM, HELD, lamp));
    key(0, 1, 1);
    key(0, 1, 0);
    check("a condition that is false stops the press and the release", messages == 0);

    memset(o, 0, sizeof *o);
    actions_object_created(3);
    o->active = 1;
    o->health = 100;
    o->type = vehicle_mods_find("act", "van");
    sr_humans[0].vehicle_id = 3;
    sr_humans[0].vehicle_seat = 0;
    entity_states_tick();
    key(0, 0, 1);
    check("a key acts on the vehicle of the driver", entity_state_is(STATES_OBJECT, 3, lamp) && !entity_state_is(STATES_ITEM, HELD, lamp));
    key(0, 1, 1);
    check("the text names the input with its mod", messages == 1 && !strcmp(last_text, "Press {input.act:hold}"));
    sr_humans[0].vehicle_id = -1;
    key(0, 0, 0);
    check("the release acts on the same vehicle", !entity_state_is(STATES_OBJECT, 3, lamp));

    key(0, 0, 1);
    sr_players[0].active = 0;
    input_mods_tick();
    check("a player that leaves releases the keys", !entity_state_is(STATES_ITEM, HELD, lamp));
    sr_players[0].active = 1;
    key(0, 77, 1);
    key(0, -1, 1);
    input_mods_event(0, -5);
    input_mods_event(999, 1);
    check("a wrong number does nothing", !entity_state_is(STATES_ITEM, HELD, lamp));
    o->active = 0;
}

int main(void)
{
    static const ActionOutput output = {show_effect, show_message, show_progress, show_status, NULL, NULL, NULL, show_entity_state, has_records, take_warning};

    if (!sv_record_memory_init())
        return 1;
    x87_init();
    sr_server = 1;
    _mkdir("build");
    _mkdir("build/actions_test");
    if (_chdir("build/actions_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    _mkdir("overrosa/mods/act");
    _mkdir("overrosa/mods/act/content");
    write_file("overrosa/mods/act/mod.ini", "id=act\nname=Actions\nversion=1\nformat=2\nrequired=true\n");
    setupobjecttypes();
    setupbullettypes();
    setupitemtypes();
    actions_set_output(&output);
    test_medkit();
    test_empty();
    test_goods();
    test_mounts();
    test_repeat();
    test_blast();
    test_glass();
    test_bullets();
    test_things();
    test_chains();
    test_statuses();
    test_status_changes();
    test_status_limits();
    test_status_death();
    test_status_round();
    test_engine();
    test_states();
    test_combat();
    test_inputs();
    printf("%d failures\n", failures);
    return failures != 0;
}
