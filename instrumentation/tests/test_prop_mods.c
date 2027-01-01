/* The props of the mods: a crate, a static thing and a door (src/game/props.h). The physics here is the one of the game. */
#include <direct.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "actions.h"
#include "assets.h"
#include "bonds.h"
#include "bullets.h"
#include "effect_mods.h"
#include "events.h"
#include "humans.h"
#include "item_containers.h"
#include "item_mods.h"
#include "item_parts.h"
#include "items.h"
#include "object_types.h"
#include "objects.h"
#include "particles.h"
#include "prop_mods.h"
#include "props.h"
#include "sr_os.h"
#include "vehicle_mods.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

#define USE_KEY 0x800
#define LOAD_KEY 0x1000
#define OTHER_HAND 0x10
#define DEGREES 57.29578f

static int failures, checks;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

#define DOOR "type=prop\nmass=40\nsize=1, 2, 0.1\ndoor.hinge=-0.5, 0, 0\n"

static const char content[] =
    "[crate]\ntype=prop\nmass=30\nsize=1, 1, 1\nhealth=100\nlifetime=5s\ndamage_action=pay\ndestroy_action=pay_ten\n"
    "[mine]\ntype=prop\nmass=30\nsize=1, 1, 1\nhealth=10\ndestroy_action=fuse\n[fuse]\ntype=action\naction=wait\ntime=3\nnext=pay_ten\n"
    "[statue]\ntype=prop\nsize=1, 2, 1\nstatic=true\nprompt=An old statue\nuse_action=pay\nuse_distance=3\n"
    "[wall]\ntype=prop\nsize=2, 2, 0.2\nstatic=true\n"
    "[door]\n" DOOR "open_action=pay\nclose_action=pay\n"
    "[front]\n" DOOR "door.direction=front\n"
    "[back]\n" DOOR "door.direction=back\n"
    "[hatch]\ntype=prop\nmass=20\nsize=1, 0.1, 1\ndoor.hinge=0, 0, 0.5\ndoor.hinge_axis=1, 0, 0\ndoor.direction=front\ndoor.max_angle=60\n"
    "[fridge]\n" DOOR "door.spring=3\n"
    "[auto]\n" DOOR "door.close_delay=2s\ndoor.speed=90\n"
    "[vault]\n" DOOR "door.locked=true\nlocked_action=pay\n"
    "[vault_key]\ntype=item\nmass=1\nsize=0.1,0.1,0.1\nkey.unlocks=vault\n"
    "[chest]\ntype=prop\nmass=30\nsize=1, 1, 1\ncontainer.slots=2\ncontainer.requires_open=true\ncontainer.locked=true\nopen_action=pay\n"
    "store_action=pay\nretrieve_action=pay\nlocked_action=pay\n"
    "[shelf]\ntype=prop\nsize=1, 2, 1\nstatic=true\ncontainer.slots=8\ncontainer.accepts=apple\n"
    "[apple]\ntype=item\nmass=1\nsize=0.1,0.1,0.1\n"
    "[chest_key]\ntype=item\nmass=1\nsize=0.1,0.1,0.1\nkey.unlocks=chest\n"
    "[unlock]\ntype=action\naction=lock\nvalue=off\ntarget=self\n"
    "[pay]\ntype=action\naction=money\namount=1\n"
    "[pay_ten]\ntype=action\naction=money\namount=10\n";

static const vec3 frame[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};

static int find(const char *name)
{
    return object_mods_find("props", name);
}

static void clear(void)
{
    memset(sr_items, 0, sizeof sr_items[0] * 16);
    memset(sr_objects, 0, sizeof sr_objects[0] * 8);
    memset(sr_particles, 0, sizeof sr_particles[0] * 256);
    memset(&sr_humans[0], 0, sizeof sr_humans[0]);
    memset(&sr_players[0], 0, sizeof sr_players[0]);
    sr_numofbonds = 0;
    sr_players[0].active = 1;
    sr_players[0].human_id = 0;
    sr_humans[0].active = 1;
    sr_humans[0].health = 100;
    sr_humans[0].player_id = 0;
    sr_humans[0].vehicle_id = -1;
    sr_game.state = 2;
}

/* The human stands at a distance in front (z below 0) of the thing, or behind it, and looks at its center. */
static void look(float z)
{
    int k;

    sr_humans[0].pos.x = 40.0f;
    sr_humans[0].pos.y = 60.0f;
    sr_humans[0].pos.z = 40.0f + z;
    for (k = 0; k < 15; k++) {
        sr_humans[0].bones[k].pos = sr_humans[0].pos;
        memcpy(sr_humans[0].bones[k].rot, frame, sizeof frame);
        if (z < 0.0f) {
            sr_humans[0].bones[k].rot[0].x = -1.0f;
            sr_humans[0].bones[k].rot[2].z = -1.0f;
        }
    }
}

static int make(const char *name)
{
    const vec3 pos = {40.0f, 60.0f, 40.0f};

    return createobject(find(name), &pos, NULL, frame, 0);
}

static void ticks(int count)
{
    while (count-- > 0) {
        sr_numofbonds = 0;
        particlesimulation();
        objectsimulation();
        bondsimulation2();
        props_tick();
        objecttimetolive();
        actions_tick();
    }
}

/* How far a door is open: the turn of its front around the vertical line, in degrees. */
static float angle_of(int object)
{
    return (float)atan2(sr_objects[object].rot[0].z, sr_objects[object].rot[0].x) * DEGREES;
}

static float stretch(int object)
{
    const Object *o = &sr_objects[object];
    const ObjectType *t = &sr_objecttypes[o->type];
    float worst = 0.0f;
    int i, k;

    for (i = 0; i < o->num_particles; i++)
        for (k = i + 1; k < o->num_particles; k++) {
            const vec3 *a = &sr_particles[o->particles[i]].pos, *b = &sr_particles[o->particles[k]].pos;
            const vec3 *c = &t->particles[i].pos, *d = &t->particles[k].pos;
            const float now = sqrtf((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y) + (a->z - b->z) * (a->z - b->z));
            const float then = sqrtf((c->x - d->x) * (c->x - d->x) + (c->y - d->y) * (c->y - d->y) + (c->z - d->z) * (c->z - d->z));

            worst = fmaxf(worst, fabsf(now - then));
        }
    return worst;
}

static int near_to(float a, float b, float room)
{
    return fabsf(a - b) <= room;
}

static void test_types(void)
{
    int o;

    check("the numbers start at the base", find("crate") == CONTENT_PROP_TYPES_BASE && prop_is(find("crate")) && !prop_is(0));
    check("a crate moves", !prop_is_static(find("crate")) && prop_is_static(find("statue")) && prop_is_static(find("door")) && prop_is_door(find("door")));
    clear();
    o = make("crate");
    check("the mass of a crate", o == 0 && near_to(sr_particles[sr_objects[o].particles[0]].mass * 8.0f, 30.0f, 0.1f));
    ticks(30);
    check("a crate falls", sr_objects[o].pos.y < 59.8f);
    check("a crate keeps its form", stretch(o) < 0.02f);
    check("a crate has its health", sr_objects[o].health == 100);
    ticks(280);
    check("a crate goes away after its lifetime", sr_objects[o].active == 0);
    clear();
    o = make("statue");
    ticks(200);
    check("a statue stays", sr_objects[o].pos.x == 40.0f && near_to(sr_objects[o].pos.y, 60.0f, 0.0001f) && stretch(o) < 0.0001f);
    sr_particles[sr_objects[o].particles[3]].vel.x += 1.0f;
    ticks(2);
    check("a push does not move it", stretch(o) < 0.0001f && near_to(sr_objects[o].pos.x, 40.0f, 0.0001f));
}

static void test_damage(void)
{
    int o;

    clear();
    o = make("crate");
    sr_players[0].money = 0;
    prop_set_user(o, 0);
    applydamageobject(o, 40);
    ticks(1);
    check("the damage event", sr_players[0].money == 1 && sr_objects[o].health == 60 && !prop_is_whole(o));
    prop_set_user(o, 0);
    applydamageobject(o, 60);
    ticks(1);
    check("the destroy event", sr_players[0].money == 12 && sr_objects[o].active == 0);
    o = make("mine");
    sr_players[0].money = 0;
    prop_set_user(o, 0);
    applydamageobject(o, 20);
    ticks(2);
    check("a wait of a destroyed thing runs", sr_players[0].money == 0 && sr_objects[o].active == 0);
    ticks(3);
    check("a wait goes on when its thing is destroyed", sr_players[0].money == 10);
    clear();
    o = make("statue");
    applydamageobject(o, 100000);
    ticks(2);
    check("a prop with no health does not break", sr_objects[o].active == 1 && prop_is_whole(o));
}

static void test_look(void)
{
    int o, near_one;

    clear();
    o = make("statue");
    look(2.0f);
    ticks(1);
    check("the human sees it", prop_looked_at(&sr_humans[0]) == o);
    look(5.0f);
    check("not from far away", prop_looked_at(&sr_humans[0]) == -1);
    look(2.0f);
    sr_humans[0].bones[2].rot[2].z = -1.0f;
    check("not behind the back", prop_looked_at(&sr_humans[0]) == -1);
    look(2.0f);
    sr_humans[0].vehicle_id = 3;
    check("not from a car", prop_looked_at(&sr_humans[0]) == -1);
    clear();
    o = make("wall");
    look(1.0f);
    ticks(1);
    check("a thing with no use", prop_looked_at(&sr_humans[0]) == -1);
    near_one = make("door");
    ticks(1);
    check("only the one with a use", prop_looked_at(&sr_humans[0]) == near_one);
    clear();
    o = make("statue");
    look(2.0f);
    prop_use(o, 0);
    ticks(1);
    check("the use event has the user", sr_players[0].money == 1);
}

static void test_door(void)
{
    int o, i;
    float most = 0.0f, bend = 0.0f;

    clear();
    o = make("door");
    look(1.5f);
    ticks(100);
    check("a closed door stays closed", angle_of(o) == 0.0f && !prop_is_open(o));
    prop_use(o, 0);
    for (i = 0; i < 60; i++) {
        ticks(1);
        most = fmaxf(most, fabsf(angle_of(o)));
        bend = fmaxf(bend, stretch(o));
    }
    check("the door opens 90 degrees", near_to(fabsf(angle_of(o)), 90.0f, 0.5f) && most < 91.0f);
    check("the door keeps its form", bend < 0.001f);
    check("the open event has the user", sr_players[0].money == 1 && prop_is_open(o) && (sr_objects[o].rpm_net & 1) != 0);
    /* The user is at z above 0, so the door goes to the other side. */
    check("the door opens away from the user", sr_objects[o].pos.z < 39.9f);
    check("the hinge stays", near_to(sr_objects[o].pos.x - 0.5f * sr_objects[o].rot[0].x, 39.5f, 0.001f));
    ticks(300);
    check("the door stays open", near_to(fabsf(angle_of(o)), 90.0f, 0.5f));
    prop_use(o, 0);
    ticks(60);
    check("the door closes", near_to(angle_of(o), 0.0f, 0.01f) && !prop_is_open(o) && sr_players[0].money == 2);
    look(-1.5f);
    prop_use(o, 0);
    ticks(60);
    check("from the other side it opens the other way", sr_objects[o].pos.z > 40.1f);

    clear();
    o = make("front");
    look(-1.5f);
    prop_use(o, 0);
    ticks(60);
    check("a front door goes to the front", sr_objects[o].pos.z < 39.9f);
    clear();
    o = make("back");
    look(1.5f);
    prop_use(o, 0);
    ticks(60);
    check("a back door goes to the back", sr_objects[o].pos.z > 40.1f);
    clear();
    o = make("hatch");
    prop_open(o, 1, -1);
    ticks(60);
    check("a hatch goes up", sr_objects[o].pos.y > 60.3f && stretch(o) < 0.001f);
    check("the largest angle", near_to((float)asin((sr_objects[o].pos.y - 60.0f) / 0.5f) * DEGREES, 60.0f, 1.0f));
    ticks(200);
    check("a hatch stays up", sr_objects[o].pos.y > 60.3f);
}

/* A push of the solver on the free side of the door. */
static void push(int object, float speed)
{
    const Object *o = &sr_objects[object];
    int k;

    for (k = 0; k < o->num_particles; k++)
        if (sr_objecttypes[o->type].particles[k].pos.x > 0.0f)
            sr_particles[o->particles[k]].vel.z += speed;
}

static void pushed_ticks(int object, float speed, int count)
{
    while (count-- > 0) {
        sr_numofbonds = 0;
        particlesimulation();
        objectsimulation();
        push(object, speed);
        props_tick();
    }
}

static void test_push(void)
{
    float angle;
    int o;

    clear();
    o = make("door");
    ticks(1);
    pushed_ticks(o, 0.004f, 10);
    angle = angle_of(o);
    check("a push opens the door", fabsf(angle) > 3.0f && fabsf(angle) < 90.5f);
    ticks(200);
    angle = angle_of(o);
    ticks(100);
    check("and it stays there", angle_of(o) == angle && fabsf(angle) > 5.0f && prop_is_open(o));
    pushed_ticks(o, 0.05f, 100);
    check("a push stops at the largest angle", fabsf(angle_of(o)) < 90.5f && stretch(o) < 0.001f);

    clear();
    o = make("fridge");
    ticks(1);
    pushed_ticks(o, 0.004f, 10);
    check("a push opens a door with a spring", prop_is_open(o));
    ticks(400);
    check("the spring closes it", near_to(angle_of(o), 0.0f, 0.01f) && !prop_is_open(o));
    prop_open(o, 1, -1);
    ticks(400);
    check("the spring does not close a door that a player opened", prop_is_open(o));

    clear();
    o = make("auto");
    prop_open(o, 1, -1);
    ticks(100);
    check("the door is open", prop_is_open(o) && near_to(fabsf(angle_of(o)), 90.0f, 0.5f));
    ticks(150);
    check("it closes by itself", !prop_is_open(o) && near_to(angle_of(o), 0.0f, 0.01f));
}

static void test_lock(void)
{
    int o, key;

    clear();
    o = make("vault");
    look(1.5f);
    ticks(1);
    check("it starts locked", prop_is_locked(o) && (sr_objects[o].rpm_net & 2) != 0);
    prop_use(o, 0);
    ticks(30);
    check("a locked door does not open", !prop_is_open(o) && sr_players[0].money == 1);
    pushed_ticks(o, 0.05f, 20);
    check("a push does not open it", angle_of(o) == 0.0f);
    key = (int)createitem(item_mods_find("props", "vault_key"), &sr_humans[0].pos, NULL, frame);
    linkitem((uint32_t)key, UINT32_MAX, 0, 0);
    check("the key fits", item_key_opens(sr_items[key].type, o));
    check("the key opens the lock", item_key_use(key) && !prop_is_locked(o));
    prop_use(o, 0);
    ticks(60);
    check("now it opens", prop_is_open(o));
    look(1.5f);
    check("the lock closes an open door", prop_lock(o, 1));
    ticks(100);
    check("and holds it", !prop_is_open(o) && angle_of(o) == 0.0f && prop_is_locked(o));
}

static int give(const char *name, int hand)
{
    const int item = (int)createitem(item_mods_find("props", name), &sr_humans[0].pos, NULL, frame);

    linkitem((uint32_t)item, UINT32_MAX, 0, hand);
    return item;
}

static void press(unsigned buttons)
{
    sr_humans[0].reload_timer = 0;
    sr_humans[0].input_buttons_prev = 0;
    sr_humans[0].input_buttons = buttons;
    human_itemsimulation(0);
    sr_humans[0].reload_timer = 0;
    ticks(1);
    itemtimetolive();
    look(1.5f);
}

static void test_chest(void)
{
    int o, box, key, a, b, c;

    clear();
    o = make("chest");
    look(1.5f);
    box = prop_storage(o);
    check("a chest has a storage", box != -1 && sr_items[box].type == CONTENT_ITEM_TYPE_STORAGE && item_storage_find(o) == box);
    check("it starts locked and closed", prop_is_locked(o) && !prop_is_open(o) && !prop_storage_is_reachable(o));
    prop_use(o, 0);
    ticks(1);
    check("a locked chest does not open", !prop_is_open(o) && sr_players[0].money == 1 && (sr_objects[o].rpm_net & 2) != 0);
    look(1.5f);
    sr_humans[0].pos = sr_objects[o].pos;
    sr_humans[0].bones[2].pos.y = sr_objects[o].pos.y;
    key = give("chest_key", 0);
    check("the key opens the lock of the chest", item_key_use(key) && !prop_is_locked(o));
    deleteitem(key);
    prop_use(o, 0);
    check("the chest opens", prop_is_open(o) && prop_storage_is_reachable(o));
    sr_players[0].money = 0;
    ticks(1);
    check("the open event of the chest has the user", sr_players[0].money == 1 && (sr_objects[o].rpm_net & 1) != 0);

    clear();
    sr_players[0].money = 0;
    o = make("shelf");
    look(1.5f);
    ticks(1);
    box = prop_storage(o);
    check("a shelf has no lid", prop_storage_is_reachable(o) && !prop_is_open(o));
    a = give("apple", 0);
    press(LOAD_KEY);
    check("the load key puts the item of the hand in", sr_items[a].parent_item == box && item_is_stored(&sr_items[a]) && sr_humans[0].inventory[0].count == 0);
    b = give("apple", 1);
    press(LOAD_KEY | OTHER_HAND);
    check("the same for the left hand", sr_items[b].parent_item == box && sr_humans[0].inventory[1].count == 0);
    c = give("chest_key", 0);
    press(LOAD_KEY);
    check("the shelf takes only apples", sr_items[c].parent_human == 0);
    human_take_stored(0, box, a);
    check("an item comes out to the free hand", sr_items[a].parent_human == 0 && sr_items[a].parent_slot == 1);
    sr_humans[0].reload_timer = 0;
    look(5.0f);
    human_take_stored(0, box, b);
    check("not from far away", sr_items[b].parent_item == box);
    sr_objects[o].time_to_live = 0;
    ticks(1);
    check("the things of a chest that goes away fall", sr_objects[o].active == 0 && sr_items[box].active == 0 && sr_items[b].active != 0 && item_is_loose(&sr_items[b]));
}

static void test_key_press(void)
{
    int o;

    clear();
    o = make("door");
    look(1.5f);
    ticks(1);
    sr_humans[0].input_buttons = USE_KEY;
    humansimulation();
    ticks(20);
    check("the use key opens the door", prop_is_open(o));
}

static int prompt_is(const PropRecord *r, int is_open, int is_locked, const char *expected)
{
    char text[PROP_PROMPT_SIZE * 2];

    prop_prompt_text(text, sizeof text, r, is_open, is_locked, "Mouse 4");
    return strcmp(text, expected) == 0;
}

static void test_prompts(void)
{
    const PropRecord *door = prop_mods_record(object_mods_find("props", "door"));
    PropRecord own = *door;
    char small[8];

    check("a closed door", prompt_is(door, 0, 0, "Press Mouse 4 to open door"));
    check("an open door", prompt_is(door, 1, 0, "Press Mouse 4 to close door"));
    check("a locked door", prompt_is(door, 0, 1, "Locked"));
    strcpy(own.prompt, "{use_key}, {use_key} %s {other}");
    check("the prompt is the text of both states", prompt_is(&own, 0, 0, "Mouse 4, Mouse 4 %s {other}") && prompt_is(&own, 1, 0, "Mouse 4, Mouse 4 %s {other}"));
    strcpy(own.open_prompt, "Pull");
    strcpy(own.close_prompt, "Push");
    strcpy(own.locked_prompt, "Needs a key");
    check("each state has its own text", prompt_is(&own, 0, 0, "Pull") && prompt_is(&own, 1, 0, "Push") && prompt_is(&own, 1, 1, "Needs a key"));
    check("a crate has no text", prompt_is(prop_mods_record(object_mods_find("props", "crate")), 0, 0, ""));
    prop_prompt_text(small, sizeof small, door, 0, 0, "Mouse 4");
    check("a long text is cut", strcmp(small, "Press M") == 0);
}

int main(void)
{
    static const char *const ids[] = {"props"};

    if (!sv_record_memory_init())
        return 1;
    x87_init();
    sr_server = 1;
    os_srand(1);
    setupbody();
    setupobjecttypes();
    setupbullettypes();
    setupitemtypes();
    _mkdir("build");
    _mkdir("build/prop_mods_test");
    if (_chdir("build/prop_mods_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    _mkdir("overrosa/mods/props");
    _mkdir("overrosa/mods/props/content");
    write_file("overrosa/mods/props/mod.ini", "id=props\nname=Props\nversion=1\nformat=2\nrequired=true\n");
    write_file("overrosa/mods/props/content/all.ini", content);
    check("the mod loads", asset_mods_set(ids, 1) == 1);
    item_mods_reload();
    vehicle_mods_reload();
    effect_mods_reload();
    actions_reload();
    check("the props are there", prop_mods_catalog()->count == 13);
    if (failures > 0)
        return 1;
    test_types();
    test_prompts();
    test_damage();
    test_look();
    test_door();
    test_push();
    test_lock();
    test_chest();
    test_key_press();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
