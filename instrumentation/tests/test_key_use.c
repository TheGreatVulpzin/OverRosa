/* Every key of a mod changes something in the game. A key that a reader takes and no code uses is a defect that no other test finds: the author
 * writes it, and nothing happens.
 *
 * The test goes through the table of the keys (mod_keys.h). Each key has a row here with a value, and the section with the value must not give the
 * same thing as the section with no value. An item, a bullet and a vehicle are compared in the tables of the game. A prop also runs
 * for some ticks. A body and an effect are
 * drawn by the client only, so they are compared in their record. A new key with no row here is an error. */
#include <direct.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "action_records.h"
#include "shops.h"
#include "map_records.h"
#include "statuses.h"
#include "assets.h"
#include "attachments.h"
#include "body_mods.h"
#include "bullets.h"
#include "combat.h"
#include "sky_mods.h"
#include "effect_mods.h"
#include "ui_records.h"
#include "gun_rules.h"
#include "input_records.h"
#include "item_mods.h"
#include "item_containers.h"
#include "item_parts.h"
#include "item_mounts.h"
#include "items.h"
#include "mod_files.h"
#include "object_types.h"
#include "objects.h"
#include "particles.h"
#include "bonds.h"
#include "prop_mods.h"
#include "props.h"
#include "mission_records.h"
#include "team_records.h"
#include "vehicle_mods.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

static int failures;

static void fail(const char *type, const char *key, const char *why)
{
    printf("FAIL: type=%s %s: %s\n", type, key, why);
    failures++;
}

/* "common" is in both sections. "before" is in the first one only, and "after" has the key with its value. */
typedef struct Row {
    const char *type, *key, *common, *before, *after;
} Row;

#define THING "mass=1\nsize=1,1,1\n"
#define GUN THING "gun.bullet=overrosa:ak47_bullet\ngun.bullet_speed=2\n"
#define BAG THING "container.slots=4\n"
#define ROUND "mass=0.01\ndrag=0.004\ncaliber=0.008\nlength=0.03\n"
#define CAR "parent=overrosa:town\n"
#define BODY "parent=overrosa:custom\nmass=50\np0=0,0,0,1\np1=1,0,0,1\np2=0,1,0,1\np3=0,0,1,1\nb0=0,1\nb1=0,2\nb2=0,3\nt0=0,1,2,1,0\n"
#define BOX "mass=20\nsize=1,1,1\n"
#define GATE BOX "door.hinge=-0.5,0,0\n"
#define CHEST BOX "container.slots=4\n"
#define PICTURE "texture=one\n"
#define SOUND "file=one\n"
#define SONG "file=one\ncategory=music\n"
#define PIECE "model=one\n"
#define BLANK "title=A\ndescription=B\n"
#define DELIVER "objective=deliver\nitems=overrosa:ak47\nlocation=bar\n"
#define TEAM "base=bar\n"
#define HEAL "action=heal\namount=5\n"
#define HURT "action=damage\ndamage=5\n"
#define LOCATION "location=bar\n"
#define SOAP "location=bar\nentity=soap\n"
#define LAMP "position=1, 2, 3\ncolor=1,1,1\n"
#define SHOP "location=bar\nbuy_list=overrosa:ak47\n"
#define WAIT "action=wait\ntime=1s\n"
#define LAUNCH "action=launch\nentity=overrosa:cash\n"

static const Row rows[] = {
    {"item", "title", THING, "", "title=Other\n"},
    {"item", "mass", "size=1,1,1\n", "mass=1\n", "mass=2\n"},
    {"item", "size", "mass=1\n", "size=1,1,1\n", "size=1,1,2\n"},
    {"item", "model", THING, "", "model=one\n"},
    {"item", "texture", THING, "", "texture=one\n"},
    {"item", "hold_type", GUN, "", "hold_type=pistol\n"},
    {"item", "ammo", THING, "", "ammo=7\n"},
    {"item", "keep_when_empty", THING "ammo=7\n", "", "keep_when_empty=true\n"},
    {"item", "fits_in", THING, "", "fits_in=overrosa:ak47\n"},
    {"item", "gun.bullet", THING, "", "gun.bullet=overrosa:ak47_bullet\n"},
    {"item", "gun.bullet_speed", THING "gun.bullet=overrosa:ak47_bullet\n", "", "gun.bullet_speed=600m/s\n"},
    {"item", "gun.fire_delay", GUN, "", "gun.fire_delay=6\n"},
    {"item", "gun.spread", GUN, "", "gun.spread=0.1\n"},
    {"item", "gun.recoil", GUN, "", "gun.recoil=3\n"},
    {"item", "gun.bullet_origin", GUN, "", "gun.bullet_origin=muzzle\n"},
    {"item", "gun.fire_mode", GUN, "", "gun.fire_mode=burst\n"},
    {"item", "gun.trigger_delay", GUN, "", "gun.trigger_delay=9\n"},
    {"item", "gun.burst_count", GUN, "", "gun.burst_count=5\n"},
    {"item", "gun.burst_delay", GUN, "", "gun.burst_delay=9\n"},
    {"item", "gun.pellets", GUN, "", "gun.pellets=8\n"},
    {"item", "gun.spread_growth", GUN, "", "gun.spread_growth=0.1\n"},
    {"item", "gun.spread_max", GUN, "", "gun.spread_max=0.2\n"},
    {"item", "gun.spread_recovery", GUN, "", "gun.spread_recovery=0.5\n"},
    {"item", "gun.moving_spread_scale", GUN, "", "gun.moving_spread_scale=3\n"},
    {"item", "gun.recoil_up", GUN, "", "gun.recoil_up=1\n"},
    {"item", "gun.recoil_side", GUN, "", "gun.recoil_side=1\n"},
    {"item", "gun.ammo_source", GUN, "", "gun.ammo_source=none\n"},
    {"item", "gun.capacity", GUN, "", "gun.capacity=6\n"},
    {"item", "gun.ammo_item", GUN, "", "gun.ammo_item=overrosa:cash\n"},
    {"item", "gun.reload_time", GUN, "", "gun.reload_time=1s\n"},
    {"item", "gun.reload_count", GUN, "", "gun.reload_count=1\n"},
    {"item", "gun.reload_cancel", GUN, "", "gun.reload_cancel=fire\n"},
    {"item", "gun.show_ammo", GUN, "", "gun.show_ammo=true\n"},
    {"item", "gun.loaded_text", GUN, "", "gun.loaded_text=ready\n"},
    {"item", "gun.empty_text", GUN, "", "gun.empty_text=none\n"},
    {"item", "gun.view_recoil", GUN, "", "gun.view_recoil=2\n"},
    {"item", "gun.zoom", GUN, "", "gun.zoom=4\n"},
    {"item", "gun.zoom_spread_scale", GUN, "", "gun.zoom_spread_scale=0.5\n"},
    {"item", "gun.zoom_overlay", GUN, "", "gun.zoom_overlay=one\n"},
    {"item", "mount.<name>", GUN, "", "mount.magazine=0,0.1,0\n"},
    {"item", "mount.<name>.accepts", GUN "mount.top=0,1,0\n", "", "mount.top.accepts=overrosa:cash\n"},
    {"item", "mount.<name>.item", GUN "mount.top=0,1,0\n", "", "mount.top.item=overrosa:cash\n"},
    {"item", "mount.<name>.locked", GUN "mount.top=0,1,0\n", "", "mount.top.locked=true\n"},
    {"item", "mount.<name>.rotation", GUN "mount.top=0,1,0\n", "", "mount.top.rotation=0,90,0\n"},
    {"item", "mount.<name>.title", GUN "mount.top=0,1,0\n", "", "mount.top.title=Top\n"},
    {"item", "fits_mount", THING "fits_in=thing\nmount.top=0,1,0\n", "", "fits_mount=top\n"},
    {"item", "slot_size", THING, "", "slot_size=2\n"},
    {"item", "container.slots", THING, "", "container.slots=2\n"},
    {"item", "container.accepts", BAG, "", "container.accepts=overrosa:ak47\n"},
    {"item", "container.rejects", BAG, "", "container.rejects=overrosa:cash\n"},
    {"item", "container.condition", BAG, "", "container.condition=other.mass>50kg\n"},
    {"item", "container.max_mass", BAG, "", "container.max_mass=1g\n"},
    {"item", "container.max_item_length", BAG, "", "container.max_item_length=1cm\n"},
    {"item", "container.nesting", BAG, "", "container.nesting=none\n"},
    {"item", "container.requires_open", BAG, "", "container.requires_open=true\n"},
    {"item", "container.open_model", BAG "container.requires_open=true\n", "", "container.open_model=one\n"},
    {"item", "container.locked", BAG, "", "container.locked=true\n"},
    {"item", "phone.number", THING, "", "phone.number=4821\n"},
    {"item", "key.unlocks", THING, "", "key.unlocks=owned\n"},
    {"item", "money.value", THING, "", "money.value=5\n"},
    {"item", "money.max_stack_size", THING "money.value=5\n", "", "money.max_stack_size=9\n"},
    {"item", "attachment.gun.<key>", THING, "", "attachment.gun.zoom=8\n"},
    {"item", "attachment.point.<name>", THING, "", "attachment.point.muzzle=0,0,-1\n"},
    {"item", "attachment.<event>_effect", THING, "", "attachment.fire_effect=overrosa:smoke\n"},
    {"item", "<event>_effect", GUN, "", "fire_effect=overrosa:casing\n"},
    {"item", "<event>_action", THING, "", "use_action=heal\n"},
    {"item", "loop.<state>", THING, "", "loop.held=one\n"},
    {"item", "point.<name>", THING, "", "point.grip=0,0.1,0\n"},
    {"item", "state.<name>", THING, "", "state.on=on\n"},
    {"item", "light.<name>.attach_point", THING "light.a.color=1,1,1\n", "", "light.a.attach_point=1,2,3\n"},
    {"item", "light.<name>.color", THING "light.a.range=5\n", "", "light.a.color=1,0,0\n"},
    {"item", "light.<name>.condition", THING "state.on=on\nlight.a.color=1,1,1\n", "", "light.a.condition=state.on\n"},
    {"item", "light.<name>.range", THING "light.a.color=1,1,1\n", "", "light.a.range=20\n"},
    {"item", "light.<name>.brightness", THING "light.a.color=1,1,1\n", "", "light.a.brightness=2\n"},
    {"item", "light.<name>.cone_angle", THING "light.a.color=1,1,1\n", "", "light.a.cone_angle=40\n"},
    {"item", "light.<name>.direction", THING "light.a.color=1,1,1\n", "", "light.a.direction=1,0,0\n"},
    {"item", "light.<name>.pattern", THING "light.a.color=1,1,1\n", "", "light.a.pattern=1,0\n"},
    {"item", "light.<name>.flare_size", THING "light.a.color=1,1,1\n", "", "light.a.flare_size=1\n"},
    {"item", "light.<name>.pattern_step", THING "light.a.pattern=1,0\n", "", "light.a.pattern_step=1s\n"},
    {"item", "part.<name>.model", THING, "", "part.a.model=one\n"},
    {"item", "part.<name>.texture", THING "part.a.model=one\n", "", "part.a.texture=one\n"},
    {"item", "part.<name>.attach_point", THING "part.a.model=one\n", "", "part.a.attach_point=1,2,3\n"},
    {"item", "part.<name>.condition", THING "state.on=on\npart.a.model=one\n", "", "part.a.condition=state.on\n"},
    {"item", "part.<name>.rotation", THING "part.a.model=one\n", "", "part.a.rotation=90,0,0\n"},
    {"item", "part.<name>.spin", THING "part.a.model=one\n", "", "part.a.spin=2\n"},
    {"item", "part.<name>.spin_axis", THING "part.a.model=one\npart.a.spin=1\n", "", "part.a.spin_axis=1,0,0\n"},
    {"item", "price", THING, "", "price=9\n"},
    {"item", "shop", THING, "", "shop=toy_store\n"},
    {"bullet", "mass", "drag=0.004\ncaliber=0.008\nlength=0.03\n", "mass=0.01\n", "mass=9g\n"},
    {"bullet", "drag", "mass=0.01\ncaliber=0.008\nlength=0.03\n", "drag=0.004\n", "drag=0.005\n"},
    {"bullet", "caliber", "mass=0.01\ndrag=0.004\nlength=0.03\n", "caliber=0.008\n", "caliber=0.009\n"},
    {"bullet", "length", "mass=0.01\ndrag=0.004\ncaliber=0.008\n", "length=0.03\n", "length=4cm\n"},
    {"bullet", "damage_scale", ROUND, "", "damage_scale=2\n"},
    {"bullet", "damage_scale.head", ROUND, "", "damage_scale.head=2\n"},
    {"bullet", "damage_scale.torso", ROUND, "", "damage_scale.torso=2\n"},
    {"bullet", "damage_scale.arm", ROUND, "", "damage_scale.arm=2\n"},
    {"bullet", "damage_scale.leg", ROUND, "", "damage_scale.leg=2\n"},
    {"bullet", "damage_scale.vehicle", ROUND, "", "damage_scale.vehicle=2\n"},
    {"bullet", "stun", ROUND, "", "stun=9\n"},
    {"bullet", "bleed_chance", ROUND, "", "bleed_chance=0\n"},
    {"bullet", "push", ROUND, "", "push=2\n"},
    {"bullet", "gravity", ROUND, "", "gravity=0\n"},
    {"bullet", "lifetime", ROUND, "", "lifetime=1s\n"},
    {"bullet", "<event>_effect", ROUND, "", "hit_effect=overrosa:smoke\n"},
    {"bullet", "<event>_action", ROUND, "", "hit_action=boom\n"},
    {"bullet", "point.<name>", ROUND, "", "point.tip=0,0.1,0\n"},
    {"vehicle", "parent", "", "parent=overrosa:town\n", "parent=overrosa:van\n"},
    {"vehicle", "title", CAR, "", "title=Other\n"},
    {"vehicle", "mass", CAR, "", "mass=2000\n"},
    {"vehicle", "scale", CAR, "", "scale=1,1,1.5\n"},
    {"vehicle", "size", CAR, "", "size=2,1.2,6\n"},
    {"vehicle", "cabin", CAR, "", "cabin=5\n"},
    {"vehicle", "body", CAR, "", "body=2\n"},
    {"vehicle", "model", CAR, "", "model=one\n"},
    {"vehicle", "texture", CAR, "", "texture=one\n"},
    {"vehicle", "axle_front", CAR, "", "axle_front=0.4\n"},
    {"vehicle", "axle_rear", CAR, "", "axle_rear=0.4\n"},
    {"vehicle", "axle_width", BODY, "", "axle_width=2\n"},
    {"vehicle", "wheelbase", BODY, "", "wheelbase=5\n"},
    {"vehicle", "frame", BODY "p4=1,1,1,1\n", "", "frame=4\n"},
    {"vehicle", "state", BODY, "", "state=1\n"},
    {"vehicle", "p<n>", BODY, "", "p4=1,1,1,1\n"},
    {"vehicle", "b<n>", BODY, "", "b3=1,2\n"},
    {"vehicle", "f<n>", BODY, "", "f1=0,1,2,3,1,0\n"},
    {"vehicle", "t<n>", BODY, "", "t1=1,2,3,1,0\n"},
    {"vehicle", "w<n>", BODY, "", "w0=0,1,0.5,0.4,20,0\n"},
    {"vehicle", "s<n>", BODY, "", "s0=0,1,0\n"},
    {"vehicle", "traffic", CAR, "", "traffic=5\n"},
    {"vehicle", "drive.power", CAR, "", "drive.power=2.5\n"},
    {"vehicle", "wheel.model", CAR, "", "wheel.model=one\n"},
    {"vehicle", "wheel.texture", CAR, "", "wheel.texture=one\n"},
    {"vehicle", "wheel.mass", CAR, "", "wheel.mass=33\n"},
    {"vehicle", "wheel.radius", CAR, "", "wheel.radius=0.6\n"},
    {"vehicle", "wheel.ride_height", CAR, "", "wheel.ride_height=0.3\n"},
    {"vehicle", "price", CAR, "", "price=9\n"},
    {"vehicle", "shop", CAR, "", "shop=toy_store\n"},
    {"vehicle", "<event>_effect", CAR, "", "engine_start_effect=overrosa:smoke\n"},
    {"vehicle", "<event>_action", CAR, "", "engine_stop_action=boom\n"},
    {"vehicle", "loop.<state>", CAR, "", "loop.engine=none\n"},
    {"vehicle", "point.<name>", CAR, "", "point.grip=0,0.1,0\n"},
    {"vehicle", "state.<name>", CAR, "", "state.on=on\n"},
    {"vehicle", "light.<name>.attach_point", CAR "light.a.color=1,1,1\n", "", "light.a.attach_point=1,2,3\n"},
    {"vehicle", "light.<name>.color", CAR "light.a.range=5\n", "", "light.a.color=1,0,0\n"},
    {"vehicle", "light.<name>.condition", CAR "state.on=on\nlight.a.color=1,1,1\n", "", "light.a.condition=state.on\n"},
    {"vehicle", "light.<name>.range", CAR "light.a.color=1,1,1\n", "", "light.a.range=20\n"},
    {"vehicle", "light.<name>.brightness", CAR "light.a.color=1,1,1\n", "", "light.a.brightness=2\n"},
    {"vehicle", "light.<name>.cone_angle", CAR "light.a.color=1,1,1\n", "", "light.a.cone_angle=40\n"},
    {"vehicle", "light.<name>.direction", CAR "light.a.color=1,1,1\n", "", "light.a.direction=1,0,0\n"},
    {"vehicle", "light.<name>.pattern", CAR "light.a.color=1,1,1\n", "", "light.a.pattern=1,0\n"},
    {"vehicle", "light.<name>.flare_size", CAR "light.a.color=1,1,1\n", "", "light.a.flare_size=1\n"},
    {"vehicle", "light.<name>.pattern_step", CAR "light.a.pattern=1,0\n", "", "light.a.pattern_step=1s\n"},
    {"vehicle", "part.<name>.model", CAR, "", "part.a.model=one\n"},
    {"vehicle", "part.<name>.texture", CAR "part.a.model=one\n", "", "part.a.texture=one\n"},
    {"vehicle", "part.<name>.attach_point", CAR "part.a.model=one\n", "", "part.a.attach_point=1,2,3\n"},
    {"vehicle", "part.<name>.condition", CAR "state.on=on\npart.a.model=one\n", "", "part.a.condition=state.on\n"},
    {"vehicle", "part.<name>.rotation", CAR "part.a.model=one\n", "", "part.a.rotation=90,0,0\n"},
    {"vehicle", "part.<name>.spin", CAR "part.a.model=one\n", "", "part.a.spin=2\n"},
    {"vehicle", "part.<name>.spin_axis", CAR "part.a.model=one\npart.a.spin=1\n", "", "part.a.spin_axis=1,0,0\n"},
    {"prop", "title", BOX, "", "title=Box\n"},
    {"prop", "mass", "size=1,1,1\n", "mass=20\n", "mass=50\n"},
    {"prop", "size", "mass=20\n", "size=1,1,1\n", "size=1,2,1\n"},
    {"prop", "model", BOX, "", "model=one\n"},
    {"prop", "texture", BOX, "", "texture=one\n"},
    {"prop", "static", BOX, "", "static=true\n"},
    {"prop", "health", BOX, "", "health=5\n"},
    {"prop", "lifetime", BOX, "", "lifetime=1s\n"},
    {"prop", "prompt", BOX, "", "prompt=Look\n"},
    {"prop", "open_prompt", GATE, "", "open_prompt=Look\n"},
    {"prop", "close_prompt", GATE, "", "close_prompt=Look\n"},
    {"prop", "locked_prompt", GATE, "", "locked_prompt=Look\n"},
    {"prop", "use_distance", GATE, "", "use_distance=4\n"},
    {"prop", "door.hinge", BOX, "", "door.hinge=-0.5,0,0\n"},
    {"prop", "door.hinge_axis", GATE, "", "door.hinge_axis=1,0,0\n"},
    {"prop", "door.max_angle", GATE, "", "door.max_angle=45\n"},
    {"prop", "door.direction", GATE, "", "door.direction=back\n"},
    {"prop", "door.speed", GATE, "", "door.speed=60\n"},
    {"prop", "door.spring", GATE, "", "door.spring=5\n"},
    {"prop", "door.close_delay", GATE, "", "door.close_delay=1s\n"},
    {"prop", "door.locked", GATE, "", "door.locked=true\n"},
    {"prop", "<event>_effect", BOX, "", "damage_effect=overrosa:smoke\n"},
    {"prop", "<event>_action", BOX, "", "damage_action=boom\n"},
    {"prop", "loop.<state>", BOX, "", "loop.always=one\n"},
    {"prop", "point.<name>", BOX, "", "point.grip=0,0.1,0\n"},
    {"prop", "state.<name>", BOX, "", "state.on=on\n"},
    {"prop", "light.<name>.attach_point", BOX "light.a.color=1,1,1\n", "", "light.a.attach_point=1,2,3\n"},
    {"prop", "light.<name>.color", BOX "light.a.range=5\n", "", "light.a.color=1,0,0\n"},
    {"prop", "light.<name>.condition", BOX "state.on=on\nlight.a.color=1,1,1\n", "", "light.a.condition=state.on\n"},
    {"prop", "light.<name>.range", BOX "light.a.color=1,1,1\n", "", "light.a.range=20\n"},
    {"prop", "light.<name>.brightness", BOX "light.a.color=1,1,1\n", "", "light.a.brightness=2\n"},
    {"prop", "light.<name>.cone_angle", BOX "light.a.color=1,1,1\n", "", "light.a.cone_angle=40\n"},
    {"prop", "light.<name>.direction", BOX "light.a.color=1,1,1\n", "", "light.a.direction=1,0,0\n"},
    {"prop", "light.<name>.pattern", BOX "light.a.color=1,1,1\n", "", "light.a.pattern=1,0\n"},
    {"prop", "light.<name>.flare_size", BOX "light.a.color=1,1,1\n", "", "light.a.flare_size=1\n"},
    {"prop", "light.<name>.pattern_step", BOX "light.a.pattern=1,0\n", "", "light.a.pattern_step=1s\n"},
    {"prop", "part.<name>.model", BOX, "", "part.a.model=one\n"},
    {"prop", "part.<name>.texture", BOX "part.a.model=one\n", "", "part.a.texture=one\n"},
    {"prop", "part.<name>.attach_point", BOX "part.a.model=one\n", "", "part.a.attach_point=1,2,3\n"},
    {"prop", "part.<name>.condition", BOX "state.on=on\npart.a.model=one\n", "", "part.a.condition=state.on\n"},
    {"prop", "part.<name>.rotation", BOX "part.a.model=one\n", "", "part.a.rotation=90,0,0\n"},
    {"prop", "part.<name>.spin", BOX "part.a.model=one\n", "", "part.a.spin=2\n"},
    {"prop", "part.<name>.spin_axis", BOX "part.a.model=one\npart.a.spin=1\n", "", "part.a.spin_axis=1,0,0\n"},
    {"prop", "container.slots", BOX, "", "container.slots=2\n"},
    {"prop", "container.accepts", CHEST, "", "container.accepts=overrosa:ak47\n"},
    {"prop", "container.rejects", CHEST, "", "container.rejects=overrosa:cash\n"},
    {"prop", "container.condition", CHEST, "", "container.condition=other.mass>50kg\n"},
    {"prop", "container.max_mass", CHEST, "", "container.max_mass=1g\n"},
    {"prop", "container.max_item_length", CHEST, "", "container.max_item_length=1cm\n"},
    {"prop", "container.nesting", CHEST, "", "container.nesting=none\n"},
    {"prop", "container.requires_open", CHEST, "", "container.requires_open=true\n"},
    {"prop", "container.open_model", CHEST "container.requires_open=true\n", "", "container.open_model=one\n"},
    {"prop", "container.locked", CHEST, "", "container.locked=true\n"},
    {"prop", "price", BOX, "", "price=9\n"},
    {"prop", "shop", BOX, "", "shop=toy_store\n"},
    {"body", "model", "", "model=one\n", "model=two\n"},
    {"body", "applies_to", PIECE, "", "applies_to=prop\n"},
    {"body", "default", PIECE, "", "default=true\n"},
    {"body", "group.<name>", PIECE, "", "group.hair=long:1,none\n"},
    {"body", "hit_mode", PIECE, "", "hit_mode=model\n"},
    {"body", "hit<n>", PIECE "hit_mode=manual\nhit1=0.1\n", "", "hit0=20cm\n"},
    {"body", "first_person", PIECE, "", "first_person=arms\n"},
    {"body", "hands", PIECE, "", "hands=fit\n"},
    {"body", "shoulder", PIECE, "", "shoulder=0.5\n"},
    {"body", "scale", PIECE, "", "scale=1.2\n"},
    {"body", "skinning", PIECE, "", "skinning=dual\n"},
    {"effect", "sound", PICTURE, "", "sound=one\n"},
    {"effect", "sound_volume", PICTURE, "", "sound_volume=2\n"},
    {"effect", "sound_pitch", PICTURE, "", "sound_pitch=2\n"},
    {"effect", "texture", "sound=one\n", "", "texture=one\n"},
    {"effect", "model", "sound=one\n", "", "model=overrosa:casing\n"},
    {"effect", "count", PICTURE, "", "count=3\n"},
    {"effect", "lifetime", PICTURE, "", "lifetime=2s\n"},
    {"effect", "size", PICTURE, "", "size=1m\n"},
    {"effect", "alpha", PICTURE, "", "alpha=1 > 0\n"},
    {"effect", "delay", PICTURE, "", "delay=1s..2s\n"},
    {"effect", "rate", PICTURE "duration=2s\n", "rate=1\n", "rate=20\n"},
    {"effect", "duration", PICTURE "rate=20\n", "duration=1s\n", "duration=2s\n"},
    {"effect", "scale", PICTURE, "", "scale=2\n"},
    {"effect", "time_scale", PICTURE, "", "time_scale=0.5\n"},
    {"effect", "condition", PICTURE, "", "condition=height<3m\n"},
    {"effect", "vortex", PICTURE "shape=disc\nshape_size=2m\n", "", "vortex=4m/s\n"},
    {"effect", "shape", PICTURE, "", "shape=disc\n"},
    {"effect", "shape_size", PICTURE "shape=disc\n", "", "shape_size=2m\n"},
    {"effect", "speed", PICTURE, "", "speed=2m/s..5m/s\n"},
    {"effect", "drag", PICTURE, "", "drag=0.5\n"},
    {"effect", "turbulence", PICTURE, "", "turbulence=1m/s\n"},
    {"effect", "angle", PICTURE, "", "angle=0..360\n"},
    {"effect", "spin", PICTURE, "", "spin=2\n"},
    {"effect", "collision", PICTURE, "", "collision=expire\n"},
    {"effect", "bounce", PIECE, "", "bounce=1\n"},
    {"effect", "friction", PIECE, "", "friction=0\n"},
    {"effect", "facing", PICTURE, "", "facing=surface\n"},
    {"effect", "stretch", PICTURE, "", "stretch=0.1\n"},
    {"effect", "frames", PICTURE, "", "frames=4, 4\n"},
    {"effect", "frame_rate", PICTURE "frames=4, 4\n", "", "frame_rate=20\n"},
    {"effect", "frame_blend", PICTURE "frames=4, 4\n", "", "frame_blend=true\n"},
    {"effect", "shading", PICTURE, "", "shading=cartoon\n"},
    {"effect", "outline", PICTURE, "", "outline=2cm\n"},
    {"effect", "outline_color", PICTURE "outline=2cm\n", "", "outline_color=#FF0000\n"},
    {"effect", "soft_edge", PICTURE, "", "soft_edge=1m\n"},
    {"effect", "cast_shadow", PICTURE, "", "cast_shadow=true\n"},
    {"effect", "light", PICTURE, "", "light=1 > 0\n"},
    {"effect", "light_color", PICTURE "light=1\n", "", "light_color=#FF8000\n"},
    {"effect", "light_range", PICTURE "light=1\n", "", "light_range=12m\n"},
    {"effect", "shake", PICTURE, "", "shake=1\n"},
    {"effect", "shake_range", PICTURE "shake=1\n", "", "shake_range=5\n"},
    {"effect", "shake_duration", PICTURE "shake=1\n", "", "shake_duration=3s\n"},
    {"effect", "shake_frequency", PICTURE "shake=1\n", "", "shake_frequency=8\n"},
    {"effect", "shake_wave_speed", PICTURE "shake=1\n", "", "shake_wave_speed=0\n"},
    {"effect", "random_effects", PICTURE, "", "random_effects=overrosa:casing*3, overrosa:dust\n"},
    {"effect", "trail_effect", PICTURE, "", "trail_effect=overrosa:dust\n"},
    {"effect", "glow", PICTURE, "", "glow=false\n"},
    {"effect", "follow", PICTURE, "", "follow=false\n"},
    {"effect", "color", PICTURE, "", "color=1,0,0\n"},
    {"effect", "velocity", PICTURE, "", "velocity=0,6m/s,0\n"},
    {"effect", "spread", PICTURE, "", "spread=1m/s\n"},
    {"effect", "gravity", PICTURE, "", "gravity=1\n"},
    {"effect", "attach_point", PICTURE, "", "attach_point=muzzle\n"},
    {"effect", "sub_effects", PICTURE, "", "sub_effects=overrosa:casing\n"},
    {"effect", "land_effect", PIECE, "", "land_effect=overrosa:casing_land\n"},
    {"effect", "end_effect", PICTURE, "", "end_effect=overrosa:casing_land\n"},
    {"effect", "stop_effect", PICTURE, "", "stop_effect=overrosa:casing\n"},
    {"effect", "rate_by_<input>", PICTURE "rate=5\n", "", "rate_by_speed=0m/s:1, 10m/s:2\n"},
    {"effect", "size_by_<input>", PICTURE, "", "size_by_rpm=0:1, 1000:2\n"},
    {"effect", "alpha_by_<input>", PICTURE, "", "alpha_by_distance=0m:1, 50m:0\n"},
    {"action", "title", HEAL, "", "title=Heal\n"},
    {"action", "action", "amount=5\n", "action=heal\n", "action=money\n"},
    {"action", "target", HEAL, "", "target=other\n"},
    {"action", "condition", HEAL, "", "condition=bleeding\n"},
    {"action", "price", HEAL, "", "price=5\n"},
    {"action", "consume", HEAL, "", "consume=true\n"},
    {"action", "cooldown", HEAL, "", "cooldown=2s\n"},
    {"action", "chance", HEAL, "", "chance=0.5\n"},
    {"action", "repeat_count", HEAL, "", "repeat_count=3\n"},
    {"action", "repeat_delay", HEAL "repeat_count=3\n", "", "repeat_delay=5s\n"},
    {"action", "effect", HEAL, "", "effect=overrosa:smoke\n"},
    {"action", "message", HEAL, "", "message=Hello\n"},
    {"action", "next", HEAL, "", "next=thing\n"},
    {"action", "fail_action", HEAL, "", "fail_action=thing\n"},
    {"action", "fail_effect", HEAL, "", "fail_effect=overrosa:smoke\n"},
    {"action", "range", HEAL "target=aim\n", "", "range=9m\n"},
    {"action", "radius", HEAL "target=nearby\n", "", "radius=9m\n"},
    {"action", "amount", "action=heal\nstop_bleeding=true\n", "", "amount=5\n"},
    {"action", "stop_bleeding", HEAL, "", "stop_bleeding=true\n"},
    {"action", "revive", HEAL, "", "revive=true\n"},
    {"action", "damage", "action=damage\ndamage.head=1\n", "", "damage=5\n"},
    {"action", "damage.head", HURT, "", "damage.head=7\n"},
    {"action", "damage.torso", HURT, "", "damage.torso=7\n"},
    {"action", "damage.arm", HURT, "", "damage.arm=7\n"},
    {"action", "damage.leg", HURT, "", "damage.leg=7\n"},
    {"action", "damage.vehicle", HURT, "", "damage.vehicle=7\n"},
    {"action", "bleed_chance", HURT, "", "bleed_chance=1\n"},
    {"action", "stun", HURT, "", "stun=3\n"},
    {"action", "push", HURT, "", "push=3m/s\n"},
    {"action", "push_up", "action=blast\nradius=4\ndamage=1\n", "", "push_up=3m/s\n"},
    {"action", "push.vehicle", HURT, "", "push.vehicle=3m/s\n"},
    {"action", "push_up.vehicle", "action=blast\nradius=4\ndamage=1\n", "", "push_up.vehicle=3m/s\n"},
    {"action", "ragdoll_time", HURT, "", "ragdoll_time=2s\n"},
    {"action", "falloff", "action=blast\nradius=4\ndamage=1\n", "", "falloff=2\n"},
    {"action", "wave_speed", "action=blast\nradius=4\ndamage=1\n", "", "wave_speed=0\n"},
    {"action", "glass_range", "action=blast\nradius=4\ndamage=1\n", "", "glass_range=9m\n"},
    {"action", "entity", "action=remove\n", "", "entity=overrosa:cash\n"},
    {"action", "mount", "action=detach\n", "mount=top\n", "mount=side\n"},
    {"action", "value", "action=lock\n", "", "value=toggle\n"},
    {"action", "status", "action=remove_status\n", "status=wet\n", "status=dry\n"},
    {"action", "mission", "action=start_mission\n", "mission=a\n", "mission=b\n"},
    {"action", "objective", "action=complete_objective\nmission=a\n", "", "objective=fuel\n"},
    {"action", "duration", "action=add_status\nstatus=wet\n", "", "duration=5s\n"},
    {"action", "location", "action=spawn\nentity=overrosa:cash\n", "", "location=yard\n"},
    {"action", "destination", "action=teleport\n", "destination=yard\n", "destination=bar\n"},
    {"action", "count", LAUNCH, "", "count=3\n"},
    {"action", "speed", LAUNCH, "", "speed=9m/s\n"},
    {"action", "spread", LAUNCH, "", "spread=0.2\n"},
    {"action", "time", "action=wait\nend_condition=on_foot\n", "", "time=2s\n"},
    {"action", "progress_text", WAIT, "", "progress_text=Wait\n"},
    {"action", "end_condition", WAIT, "", "end_condition=on_foot\n"},
    {"action", "cancel_events", WAIT, "", "cancel_events=hurt, move\n"},
    {"action", "cancel_action", WAIT, "", "cancel_action=thing\n"},
    {"action", "cancel_effect", WAIT, "", "cancel_effect=overrosa:smoke\n"},
    {"action", "state", "action=set_state\nvalue=on\n", "state=one\n", "state=two\n"},
    {"shop", "title", SHOP, "", "title=Corner\n"},
    {"shop", "location", "", "location=bar\n", "location=pub\n"},
    {"shop", "buy_list", "location=bar\n", "", "buy_list=overrosa:ak47\n"},
    {"shop", "tab.<name>", "location=bar\n", "", "tab.guns=overrosa:ak47\n"},
    {"shop", "sell_list", SHOP, "", "sell_list=overrosa:ak47\n"},
    {"shop", "price.<name>", SHOP, "", "price.ak47=7\n"},
    {"shop", "sell_price.<name>", "location=bar\nsell_list=overrosa:ak47\n", "", "sell_price.ak47=7\n"},
    {"shop", "stock.<name>", SHOP, "", "stock.ak47=7\n"},
    {"shop", "price_scale", SHOP, "", "price_scale=3\n"},
    {"shop", "restock_time", SHOP "stock.ak47=7\n", "", "restock_time=1h\n"},
    {"shop", "buy_limit", SHOP, "", "buy_limit=3\n"},
    {"shop", "buy_limit_time", SHOP "buy_limit=3\n", "", "buy_limit_time=1h\n"},
    {"shop", "open_hours", SHOP, "", "open_hours=8..12\n"},
    {"shop", "condition", SHOP, "", "condition=on_foot\n"},
    {"shop", "buy_action", SHOP, "", "buy_action=boom\n"},
    {"shop", "buy_effect", SHOP, "", "buy_effect=overrosa:smoke\n"},
    {"shop", "sell_action", SHOP, "", "sell_action=boom\n"},
    {"shop", "sell_effect", SHOP, "", "sell_effect=overrosa:smoke\n"},
    {"shop", "delivery_spawn", SHOP, "", "delivery_spawn=yard\n"},
    {"location", "location", "", "location=bar\n", "location=pub\n"},
    {"location", "position", "radius=5\n", "position=8, 9\n", "position=8, 1, 9\n"},
    {"location", "heading", LOCATION, "", "heading=45\n"},
    {"location", "loop.<state>", "location=bar\n", "loop.inside=one\n", "loop.inside=two\n"},
    {"location", "building", "position=8, 9\n", "building=hut\n", "building=overrosa:office1\n"},
    {"location", "size", "location=bar\n", "", "size=1, 0, 1\n"},
    {"location", "radius", "location=bar\n", "", "radius=9\n"},
    {"location", "triggered_by", LOCATION, "", "triggered_by=driver\n"},
    {"location", "condition", LOCATION, "", "condition=on_foot\n"},
    {"location", "status", LOCATION, "", "status=wet\n"},
    {"location", "allow_weapons", LOCATION, "", "allow_weapons=false\n"},
    {"location", "enter_action", LOCATION, "", "enter_action=boom\n"},
    {"location", "leave_action", LOCATION, "", "leave_action=boom\n"},
    {"location", "enter_effect", LOCATION, "", "enter_effect=overrosa:smoke\n"},
    {"location", "leave_effect", LOCATION, "", "leave_effect=overrosa:smoke\n"},
    {"spawn_point", "location", "", "location=bar\n", "location=pub\n"},
    {"spawn_point", "position", "", "position=8, 9\n", "position=8, 1, 9\n"},
    {"spawn_point", "heading", "location=bar\n", "", "heading=45\n"},
    {"spawn_point", "radius", "location=bar\n", "", "radius=9\n"},
    {"spawn_point", "weight", "location=bar\n", "", "weight=9\n"},
    {"spawn_point", "player_start", "location=bar\n", "", "player_start=true\n"},
    {"team", "title", TEAM, "", "title=The Police\n"},
    {"team", "short_title", TEAM, "", "short_title=Police\n"},
    {"team", "icon", TEAM, "", "icon=badge\n"},
    {"team", "manager_message", TEAM, "", "manager_message={player} runs {team}\n"},
    {"team", "join_message", TEAM, "", "join_message=Welcome\n"},
    {"team", "closed_message", TEAM, "", "closed_message=none\n"},
    {"team", "full_message", TEAM, "", "full_message=Full\n"},
    {"team", "manager_away_message", TEAM, "", "manager_away_message=Come back later\n"},
    {"team", "color", TEAM, "", "color=0, 0, 1\n"},
    {"team", "base", "", "base=bar\n", "base=pub\n"},
    {"team", "join_location", TEAM, "", "join_location=pub\n"},
    {"team", "vehicle_spawn", TEAM, "", "vehicle_spawn=pub\n"},
    {"team", "player_spawn", TEAM, "", "player_spawn=pub\n"},
    {"team", "phone_number", TEAM, "", "phone_number=1912\n"},
    {"team", "shares", TEAM, "", "shares=false\n"},
    {"team", "join_rule", TEAM, "", "join_rule=open\n"},
    {"team", "max_players", TEAM, "", "max_players=9\n"},
    {"mission", "title", "description=Go\n", "title=One\n", "title=Two\n"},
    {"mission", "objective", "title=A\ndescription=B\nlocation=bar\n", "objective=none\n", "objective=enter\n"},
    {"mission", "scope", BLANK, "", "scope=player\n"},
    {"mission", "description", "title=A\n", "description=One\n", "description=Two\n"},
    {"mission", "goal", BLANK, "", "goal=3\n"},
    {"mission", "complete_condition", BLANK, "", "complete_condition=on_foot\n"},
    {"mission", "items", "objective=deliver\nlocation=bar\n", "items=overrosa:ak47\n", "items=overrosa:uzi\n"},
    {"mission", "location", "objective=deliver\nitems=overrosa:ak47\n", "location=bar\n", "location=pub\n"},
    {"mission", "destination", DELIVER, "", "destination=pub\n"},
    {"mission", "vehicle", "objective=deliver\nitems=overrosa:ak47\n", "vehicle=overrosa:limo\n", "vehicle=overrosa:van\n"},
    {"mission", "guard_count", DELIVER, "guard_count=2\n", "guard_count=2..5\n"},
    {"mission", "teams", BLANK, "", "teams=overrosa:oxs\n"},
    {"mission", "min_teams", BLANK, "", "min_teams=2\n"},
    {"mission", "max_teams", BLANK, "", "max_teams=2\n"},
    {"mission", "reward", BLANK, "reward=5\n", "reward=5..9\n"},
    {"mission", "reward_split", BLANK, "", "reward_split=split\n"},
    {"mission", "share_price_change", BLANK, "", "share_price_change=0.1\n"},
    {"mission", "rival_share_price_change", BLANK, "", "rival_share_price_change=-0.1\n"},
    {"mission", "weight", BLANK, "", "weight=9\n"},
    {"mission", "time_limit", BLANK, "", "time_limit=5min\n"},
    {"mission", "condition", BLANK, "", "condition=on_foot\n"},
    {"mission", "fail_condition", BLANK, "", "fail_condition=on_foot\n"},
    {"mission", "repeat", BLANK, "", "repeat=2\n"},
    {"mission", "cooldown", BLANK, "", "cooldown=5s\n"},
    {"mission", "start_message", BLANK, "", "start_message=Hi\n"},
    {"mission", "complete_message", BLANK, "", "complete_message=Hi\n"},
    {"mission", "fail_message", BLANK, "", "fail_message=Hi\n"},
    {"mission", "start_action", BLANK, "", "start_action=boom\n"},
    {"mission", "start_effect", BLANK, "", "start_effect=overrosa:smoke\n"},
    {"mission", "complete_action", BLANK, "", "complete_action=boom\n"},
    {"mission", "complete_effect", BLANK, "", "complete_effect=overrosa:smoke\n"},
    {"mission", "fail_action", BLANK, "", "fail_action=boom\n"},
    {"mission", "fail_effect", BLANK, "", "fail_effect=overrosa:smoke\n"},
    {"mission", "cancel_action", BLANK, "", "cancel_action=boom\n"},
    {"mission", "cancel_effect", BLANK, "", "cancel_effect=overrosa:smoke\n"},
    {"mission", "role.<name>.team_count", "title=A\ndescription=B\nrole.one.reward=1\n", "", "role.one.team_count=2\n"},
    {"mission", "role.<name>.description", "title=A\ndescription=B\nrole.one.reward=1\n", "", "role.one.description=Go\n"},
    {"mission", "role.<name>.reward", BLANK, "role.one.reward=1\n", "role.one.reward=2\n"},
    {"mission", "role.<name>.money", "title=A\ndescription=B\nrole.one.reward=1\n", "", "role.one.money=5\n"},
    {"mission", "role.<name>.has_item", "objective=trade\nitems=overrosa:ak47\nrole.a.has_item=true\nrole.b.reward=5\n", "", "role.b.has_item=true\n"},
    {"mission", "objective.<name>.description", BLANK, "objective.one.description=X\n", "objective.one.description=Y\n"},
    {"mission", "objective.<name>.goal", "title=A\ndescription=B\nobjective.one.description=X\n", "", "objective.one.goal=3\n"},
    {"mission", "objective.<name>.condition", "title=A\ndescription=B\nobjective.one.description=X\n", "", "objective.one.condition=on_foot\n"},
    {"mission", "objective.<name>.optional", "title=A\ndescription=B\nobjective.one.description=X\n", "", "objective.one.optional=true\n"},
    {"mission", "objective.<name>.requires", "title=A\nobjective.one.description=X\nobjective.two.description=Y\n", "", "objective.one.requires=two\n"},
    {"sound", "file", "", "file=one\n", "file=one, one\n"},
    {"sound", "volume", SOUND, "", "volume=2\n"},
    {"sound", "pitch", SOUND, "", "pitch=0.9..1.1\n"},
    {"sound", "min_distance", SOUND, "", "min_distance=2m\n"},
    {"sound", "max_distance", SOUND, "", "max_distance=2000m\n"},
    {"sound", "max_instances", SOUND, "", "max_instances=2\n"},
    {"sound", "priority", SOUND, "", "priority=high\n"},
    {"sound", "category", SOUND, "", "category=ambient\n"},
    {"sound", "shuffle", SOUND, "", "shuffle=false\n"},
    {"sound", "positional", SOUND, "", "positional=false\n"},
    {"sound", "speed_of_sound", SOUND, "", "speed_of_sound=343m/s\n"},
    {"sound", "condition", SOUND, "", "condition=health<20\n"},
    {"sound", "volume_by_<input>", SOUND, "", "volume_by_distance=0m:1, 150m:0\n"},
    {"sound", "pitch_by_<input>", SOUND, "", "pitch_by_distance=0m:1, 150m:0.5\n"},
    {"sound", "fade_in", SOUND, "", "fade_in=1s\n"},
    {"sound", "fade_out", SOUND, "", "fade_out=1s\n"},
    {"sound", "interval", SOUND, "", "interval=10s..30s\n"},
    {"sound", "sync", SOUND, "", "sync=true\n"},
    {"sound", "bpm", SONG, "", "bpm=140\n"},
    {"sound", "bar_beats", SONG, "", "bar_beats=3\n"},
    {"sound", "transition", SONG, "", "transition=end\n"},
    {"sound", "outro", SONG, "", "outro=one\n"},
    {"combat", "sources", "", "", "sources=bullet, melee\n"},
    {"combat", "range", "", "", "range=50m\n"},
    {"combat", "duration", "", "", "duration=20s\n"},
    {"combat", "threshold", "", "", "threshold=25\n"},
    {"sky", "night_brightness", "", "", "night_brightness=2\n"},
    {"sky", "moon_brightness", "", "", "moon_brightness=2\n"},
    {"sky", "star_brightness", "", "", "star_brightness=2\n"},
    {"sky", "light_pollution", "", "", "light_pollution=0.5\n"},
    {"sky", "moon_phase", "", "", "moon_phase=0.5\n"},
    {"sky", "date", "", "", "date=1985-07-04\n"},
    {"sky", "latitude", "", "", "latitude=37\n"},
    {"sky", "longitude", "", "", "longitude=-116\n"},
    {"sky", "north_offset", "", "", "north_offset=90\n"},
    {"input", "title", "", "", "title=Other\n"},
    {"input", "key", "", "", "key=H\n"},
    {"input", "condition", "", "", "condition=driver\n"},
    {"input", "press_action", "", "", "press_action=go\n"},
    {"input", "release_action", "", "", "release_action=go\n"},
    {"input", "press_effect", "", "", "press_effect=overrosa:magazine\n"},
    {"input", "release_effect", "", "", "release_effect=overrosa:magazine\n"},
    {"ui", "click_effect", "", "", "click_effect=overrosa:magazine\n"},
    {"ui", "hover_effect", "", "", "hover_effect=overrosa:magazine\n"},
    {"ui", "open_effect", "", "", "open_effect=overrosa:magazine\n"},
    {"ui", "close_effect", "", "", "close_effect=overrosa:magazine\n"},
    {"ui", "page_effect", "", "", "page_effect=overrosa:magazine\n"},
    {"ui", "message_effect", "", "", "message_effect=overrosa:magazine\n"},
    {"ui", "round_start_effect", "", "", "round_start_effect=overrosa:magazine\n"},
    {"ui", "round_end_effect", "", "", "round_end_effect=overrosa:magazine\n"},
    {"ui", "loop.<state>", "click_effect=overrosa:magazine\n", "loop.lobby=one\n", "loop.lobby=two\n"},
    {"mission", "loop.<state>", BLANK "objective.one.description=X\n", "", "loop.active=one\n"},
    {"mission", "objective.<name>.hidden", "title=A\ndescription=B\nobjective.one.description=X\n", "", "objective.one.hidden=true\n"},
    {"mission", "objective.<name>.hidden_text", "title=A\ndescription=B\nobjective.one.description=X\nobjective.one.hidden=true\n", "", "objective.one.hidden_text=???\n"},
    {"placement", "location", "entity=soap\n", "location=bar\n", "location=pub\n"},
    {"placement", "position", "entity=soap\n", "position=8, 9\n", "position=8, 1, 9\n"},
    {"placement", "heading", SOAP, "", "heading=45\n"},
    {"placement", "entity", "location=bar\n", "entity=soap\n", "entity=gel\n"},
    {"placement", "color", SOAP, "", "color=gold\n"},
    {"placement", "locked", SOAP, "", "locked=true\n"},
    {"placement", "respawn_time", SOAP, "", "respawn_time=5min\n"},
    {"placement", "max_count", SOAP "respawn_time=5min\n", "", "max_count=3\n"},
    {"light", "location", "color=1,1,1\n", "location=bar\n", "location=pub\n"},
    {"light", "position", "color=1,1,1\nlocation=bar\n", "", "position=8, 1, 9\n"},
    {"light", "heading", LAMP, "", "heading=45\n"},
    {"light", "inside_only", LAMP "location=bar\n", "", "inside_only=true\n"},
    {"light", "color", "position=1, 2, 3\nrange=5\n", "", "color=1,0,0\n"},
    {"light", "range", LAMP, "", "range=20\n"},
    {"light", "brightness", LAMP, "", "brightness=2\n"},
    {"light", "cone_angle", LAMP, "", "cone_angle=40\n"},
    {"light", "direction", LAMP, "", "direction=1,0,0\n"},
    {"light", "pattern", LAMP, "", "pattern=1,0\n"},
    {"light", "pattern_step", LAMP "pattern=1,0\n", "", "pattern_step=1s\n"},
    {"light", "flare_size", LAMP, "", "flare_size=1\n"},
    {"light", "condition", LAMP, "", "condition=hour>5\n"},
    {"light", "delay", LAMP "condition=night\n", "", "delay=1s..20s\n"},
    {"status", "title", "", "", "title=Sick\n"},
    {"status", "icon", "", "", "icon=one\n"},
    {"status", "duration", "", "", "duration=9s\n"},
    {"status", "stacking", "", "", "stacking=ignore\n"},
    {"status", "max_duration", "stacking=extend\n", "", "max_duration=9s\n"},
    {"status", "tick_delay", "", "", "tick_delay=5s\n"},
    {"status", "walk_scale", "", "", "walk_scale=0.5\n"},
    {"status", "run_scale", "", "", "run_scale=0.5\n"},
    {"status", "jump_scale", "", "", "jump_scale=0.5\n"},
    {"status", "damage_scale", "", "", "damage_scale=0.5\n"},
    {"status", "damage_scale.head", "", "", "damage_scale.head=0.5\n"},
    {"status", "damage_scale.torso", "", "", "damage_scale.torso=0.5\n"},
    {"status", "damage_scale.arm", "", "", "damage_scale.arm=0.5\n"},
    {"status", "damage_scale.leg", "", "", "damage_scale.leg=0.5\n"},
    {"status", "screen_color", "", "", "screen_color=1, 0, 0, 0.2\n"},
    {"status", "keep_on_death", "", "", "keep_on_death=true\n"},
    {"status", "keep_on_round_end", "", "", "keep_on_round_end=true\n"},
    {"status", "keep_on_disconnect", "", "", "keep_on_disconnect=true\n"},
    {"status", "<event>_effect", "", "", "start_effect=overrosa:smoke\n"},
    {"status", "<event>_action", "", "", "tick_action=boom\n"},
    {"status", "loop.<state>", "", "", "loop.always=one\n"},
};

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

/* What one section makes of the game. */
typedef struct Picture {
    size_t used;
    unsigned char bytes[sizeof(ObjectType) + sizeof(BodyRecord) + sizeof(EffectRecord) + sizeof(ModStates) + 4096];
} Picture;

static void add(Picture *p, const void *bytes, size_t size)
{
    if (p->used + size <= sizeof p->bytes) {
        memcpy(p->bytes + p->used, bytes, size);
        p->used += size;
    }
}

static void add_number(Picture *p, int number)
{
    add(p, &number, sizeof number);
}

/* A type on its own mount, and what the item gives to a gun that holds it. */
static void add_mounts(Picture *p, int type)
{
    const ItemRecord *record = &item_mods_entry(type)->record;
    const int top = item_mount_find(type, "top");
    static Item held, holder;
    static GunValues gun;
    int i;

    memset(&held, 0, sizeof held);
    memset(&holder, 0, sizeof holder);
    for (i = 0; i < 3; i++)
        (&holder.rot[i].x)[i] = 1.0f;
    holder.type = type;
    held.parent_slot = top > 0 ? top : 0;
    add_number(p, item_mount_place(&held, &holder));
    add(p, &held.pos, sizeof held.pos);
    add(p, held.rot, sizeof held.rot);
    add_number(p, item_mount_locked(type, top));
    add_number(p, item_mount_takes(type, ITEM_CASH, top));
    add_number(p, item_mount_takes(type, type, top));
    /* A new thing has its first items. */
    memset(sr_items, 0, sizeof sr_items[0] * 4);
    createitem(type, &holder.pos, NULL, holder.rot);
    add_number(p, sr_items[0].num_children);
    /* The item is a piece of an AK-47 here. The rules of a gun do not say where the item is. */
    memset(sr_items, 0, sizeof sr_items[0] * 4);
    createitem(ITEM_AK47, &holder.pos, NULL, holder.rot);
    createitem(type, &holder.pos, NULL, holder.rot);
    item_mount_link(0, 1, 1);
    memset(&gun, 0, sizeof gun);
    gun_now(0, &gun);
    add(p, &gun, sizeof gun);
    add_number(p, attachment_effect(0, "fire"));
    /* The screen that shows the name of a mount comes later, so only the record has it. */
    if (top > 0)
        add(p, mod_mount_find(&record->mounts, "top")->title, sizeof record->mounts.list[0].title);
}

/* The type as a container with a bill in it, and the type in a bag of the same type. */
static void add_container(Picture *p, int type)
{
    static const vec3 pos = {0.0f, 0.0f, 0.0f}, rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    int i;

    memset(sr_items, 0, sizeof sr_items[0] * 8);
    for (i = 0; i < 2; i++)
        createitem(type, &pos, NULL, rot);
    for (i = 0; i < 5; i++)
        createitem(ITEM_CASH, &pos, NULL, rot);
    add_number(p, item_container_is_locked(0));
    add_number(p, item_container_use(0));
    for (i = 1; i < 7; i++)
        add_number(p, item_store(0, i));
    add_number(p, item_is_full(0));
    add_number(p, item_mods_open_model(type));
    /* A bag of the test needs no container of its own to count the size of a slot. */
    add_number(p, item_mods_entry(type)->record.slot_size);
}

/* The type as a phone, a key and a piece of money. */
static void add_parts(Picture *p, int type)
{
    static const vec3 pos = {0.0f, 0.0f, 0.0f}, rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};

    memset(sr_items, 0, sizeof sr_items[0] * 2);
    createitem(type, &pos, NULL, rot);
    add_number(p, item_is_phone(type));
    add_number(p, sr_items[0].phone_id);
    add_number(p, item_key_owns(type));
    add_number(p, item_money_value(0));
    add_number(p, item_money_most(type));
}

static void add_place(Picture *p, int ticks)
{
    while (ticks-- > 0) {
        sr_numofbonds = 0;
        particlesimulation();
        objectsimulation();
        bondsimulation2();
        props_tick();
        objecttimetolive();
    }
    add(p, &sr_objects[0].pos, sizeof sr_objects[0].pos);
    add_number(p, sr_objects[0].active);
    add_number(p, sr_objects[0].rpm_net);
}

/* A player at 3 meters looks at the prop. The prop is opened, closed, pushed and hurt. Then a bag and some bills go in. */
static void add_prop(Picture *p, int type)
{
    static const vec3 pos = {40.0f, 60.0f, 40.0f}, rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    Human *human = &sr_humans[0];
    int i, storage;

    memset(sr_objects, 0, sizeof sr_objects[0] * 2);
    memset(sr_particles, 0, sizeof sr_particles[0] * 16);
    memset(sr_items, 0, sizeof sr_items[0] * 8);
    memset(human, 0, sizeof *human);
    human->active = 1;
    human->health = 100;
    human->vehicle_id = -1;
    human->pos = human->bones[2].pos = pos;
    human->pos.z = human->bones[2].pos.z = 43.5f;
    memcpy(human->bones[2].rot, rot, sizeof rot);
    createobject(type, &pos, NULL, rot, 0);
    add_number(p, prop_looked_at(human));
    prop_open(0, 1, 0);
    add_place(p, 20);
    add_place(p, 100);
    prop_open(0, 0, 0);
    add_place(p, 100);
    for (i = 0; i < 4; i++)
        sr_particles[sr_objects[0].particles[i]].vel.z += 0.02f;
    props_tick();
    add_place(p, 100);
    applydamageobject(0, 10);
    add_place(p, 1);
    storage = prop_storage(0);
    add_number(p, storage);
    if (storage == -1)
        return;
    add_number(p, prop_is_locked(0));
    add_number(p, prop_is_open(0));
    prop_open(0, 0, -1);
    createitem(ITEM_BRIEFCASE, &pos, NULL, rot);
    for (i = 0; i < 4; i++)
        createitem(ITEM_CASH, &pos, NULL, rot);
    for (i = 0; i < 6; i++)
        if (i != storage)
            add_number(p, item_store(storage, i));
    add_number(p, prop_mods_open_model(type));
    /* No item of the game is a container with a record, so the rule is compared in the record. */
    add_number(p, prop_mods_record(type)->container.nesting);
}

/* The action of an event. A number of an action is only in actions.c, so the name counts. test_actions.c runs them. */
static void add_action(Picture *p, const EntityLook *look, const char *event)
{
    const char *name = entity_look_action(look, event);

    if (name != NULL)
        add(p, name, strlen(name));
}

/* The sounds of the states. test_sounds.c plays them. */
static void add_loops(Picture *p, const LookLoops *loops)
{
    int s;

    for (s = 0; s < ENTITY_STATE_COUNT; s++) {
        const char *sounds = entity_look_loop(loops, (EntityState)s);

        add_number(p, sounds != NULL);
        if (sounds != NULL)
            add(p, sounds, strlen(sounds));
    }
}

static int take_action(Picture *p)
{
    static struct {
        char mod[MOD_NAME_SIZE];
        ActionRecord record;
    } entries[ACTION_MAX];
    static char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    ModTable table = {0};
    size_t length;
    const char *text = mod_files_records(&length);

    memset(entries, 0, sizeof entries);
    table.type = &mod_type_action;
    table.entries = entries;
    table.entry_size = sizeof entries[0];
    table.record_at = (size_t)((char *)&entries[0].record - (char *)&entries[0]);
    table.issues = issues;
    mod_table_read(&table, text, length);
    add(p, &entries[0].record, sizeof entries[0].record);
    return table.count;
}

/* The record itself. test_map_places.c runs the things of a map. */
static int take_record(Picture *p, const ModType *type)
{
    static char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    ModTable table = {0};
    size_t length;
    const char *text = mod_files_records(&length);
    const int places = mod_type_places(type);
    char *entries = calloc((size_t)places, MOD_NAME_SIZE + type->record_size);
    int i, count = 0;

    if (entries == NULL)
        return 0;
    table.type = type;
    table.entries = entries;
    table.entry_size = MOD_NAME_SIZE + type->record_size;
    table.record_at = MOD_NAME_SIZE;
    table.issues = issues;
    mod_table_read(&table, text, length);
    for (i = 0; i < places; i++)
        if (entries[(size_t)i * table.entry_size] != 0) {
            add(p, entries + (size_t)i * table.entry_size, table.entry_size);
            count++;
        }
    free(entries);
    return count;
}

/* Read a section into the game and take what it made. Return 0 when the reader refuses it. */
static int take(Picture *p, const char *type, const char *common, const char *more)
{
    static char text[4096];
    const char *ids[1] = {"keys"};
    int count = 0;

    memset(p, 0, sizeof *p);
    snprintf(text, sizeof text, "[thing]\ntype=%s\n%s%s", type, common, more);
    write_file("overrosa/mods/keys/content/all.ini", text);
    /* The game reads the files again only when the mods are set. */
    asset_mods_set(ids, 1);
    if (strcmp(type, "item") == 0 || strcmp(type, "bullet") == 0) {
        count = item_mods_reload();
        effect_mods_reload();
        if (strcmp(type, "bullet") == 0) {
            count = item_mods_bullets()->count;
            add(p, bullettype_get(CONTENT_BULLET_TYPES_BASE), sizeof(BulletType));
            add(p, bullet_rules(CONTENT_BULLET_TYPES_BASE), sizeof(BulletRules));
            if (count == 1) {
                const EntityLook *look = &item_mods_bullets()->entries[0].record.look;

                add_number(p, effect_mods_bullet_event(CONTENT_BULLET_TYPES_BASE, "hit"));
                add_action(p, look, "hit");
                add_number(p, entity_look_point(look, "tip") != NULL);
            }
        } else if (count == 1) {
            const int number = CONTENT_ITEM_TYPES_BASE;

            add(p, &sr_itemtypes[number], sizeof sr_itemtypes[number]);
            add(p, gun_rules(number), sizeof(GunRules));
            add_mounts(p, number);
            add_container(p, number);
            add_parts(p, number);
            add_number(p, item_mods_model(number));
            add_number(p, item_mods_texture(number));
            add_number(p, effect_mods_item_event(number, "fire"));
            add_number(p, item_mods_entry(number)->record.keep_when_empty);
            add_action(p, &item_mods_entry(number)->record.look, "use");
            add_loops(p, &item_mods_entry(number)->record.loops);
            add(p, &item_mods_entry(number)->record.states, sizeof(ModStates));
            add_number(p, mod_sale_in(&item_mods_entry(number)->record.sale, "toy_store"));
        }
    } else if (strcmp(type, "vehicle") == 0) {
        const int number = CONTENT_OBJECT_TYPES_BASE;

        count = vehicle_mods_reload();
        if (count == 1) {
            add(p, &sr_objecttypes[number], sizeof sr_objecttypes[number]);
            add_number(p, vehicle_mods_model(number));
            add_number(p, vehicle_mods_texture(number));
            add_number(p, vehicle_mods_wheel_model(number));
            add_number(p, vehicle_mods_wheel_texture(number));
            add_number(p, vehicle_mods_traffic_count());
            add_number(p, entity_look_event(&vehicle_mods_entry(number)->record.look, "engine_start") != NULL);
            add_action(p, &vehicle_mods_entry(number)->record.look, "engine_stop");
            add_number(p, entity_look_point(&vehicle_mods_entry(number)->record.look, "grip") != NULL);
            add_loops(p, &vehicle_mods_entry(number)->record.loops);
            add(p, &vehicle_mods_entry(number)->record.states, sizeof(ModStates));
            add_number(p, mod_sale_in(&vehicle_mods_catalog()->entries[0].record.sale, "toy_store"));
        }
    } else if (strcmp(type, "prop") == 0) {
        const int number = CONTENT_PROP_TYPES_BASE;

        vehicle_mods_reload();
        effect_mods_reload();
        count = prop_mods_catalog()->count;
        if (count == 1) {
            const PropRecord *record = prop_mods_record(number);
            int i;

            add(p, &sr_objecttypes[number], sizeof sr_objecttypes[number]);
            add_number(p, prop_mods_model(number));
            add_number(p, prop_mods_texture(number));
            add_prop(p, number);
            for (i = 0; i < 3; i++) {
                char line[PROP_PROMPT_SIZE * 2] = "";

                prop_prompt_text(line, sizeof line, record, i == 1, i == 2, "E");
                add(p, line, sizeof line);
            }
            add_action(p, &record->look, "damage");
            add_loops(p, &record->loops);
            add(p, &record->states, sizeof record->states);
            add_number(p, entity_look_event(&record->look, "damage") != NULL);
            add_number(p, entity_look_point(&record->look, "grip") != NULL);
            add_number(p, mod_sale_in(&record->sale, "toy_store"));
        }
    } else if (strcmp(type, "body") == 0) {
        count = body_mods_reload(1);
        add(p, &body_mods_catalog()->entries[0].record, sizeof(BodyRecord));
    } else if (strcmp(type, "effect") == 0) {
        count = effect_mods_reload();
        add(p, &effect_mods_catalog()->entries[0].record, sizeof(EffectRecord));
    } else if (strcmp(type, "sound") == 0) {
        effect_mods_reload();
        count = effect_mods_catalog()->sounds.count;
        add(p, &effect_mods_catalog()->sounds.entries[0].record, sizeof(SoundRecord));
    } else if (strcmp(type, "combat") == 0) {
        combat_reload();
        count = 1;
        add(p, combat_rules(), sizeof(CombatRecord));
    } else if (strcmp(type, "sky") == 0) {
        sky_reload();
        count = 1;
        add(p, sky_rules(), sizeof(SkyRecord));
    } else if (strcmp(type, "ui") == 0) {
        static UiCatalog ui;
        size_t length;
        const char *all = mod_files_records(&length);

        count = ui_catalog_build(&ui, all, length);
        add(p, &ui.entries[0].record, sizeof(UiRecord));
    } else if (strcmp(type, "status") == 0) {
        const StatusCatalogEntry *entry;

        count = statuses_reload();
        entry = status_entry(1);
        if (count == 1 && entry != NULL) {
            add(p, entry, offsetof(StatusCatalogEntry, record.loops));
            add_loops(p, &entry->record.loops);
            add_number(p, status_icon(1));
            add_number(p, entity_look_event(&entry->record.look, "start") != NULL);
            add_action(p, &entry->record.look, "tick");
        }
    } else if (strcmp(type, "shop") == 0) {
        const Shop *shop;

        item_mods_reload();
        count = shops_reload();
        shop = shop_catalog_entry(shops_catalog(), 1);
        if (count == 1 && shop != NULL) {
            add(p, shop, offsetof(Shop, rows));
            add(p, shop->rows, (size_t)shop->row_count * sizeof *shop->rows);
            add(p, shop->location, strlen(shop->location));
            add(p, shop->delivery_spawn, strlen(shop->delivery_spawn));
            add(p, shop->condition, sizeof *shop - offsetof(Shop, condition));
        }
    } else if (strcmp(type, "action") == 0) {
        count = take_action(p);
    } else if (strcmp(type, "location") == 0) {
        count = take_record(p, &mod_type_location);
    } else if (strcmp(type, "spawn_point") == 0) {
        count = take_record(p, &mod_type_spawn_point);
    } else if (strcmp(type, "placement") == 0) {
        count = take_record(p, &mod_type_placement);
    } else if (strcmp(type, "light") == 0) {
        count = take_record(p, &mod_type_light);
    } else if (strcmp(type, "team") == 0) {
        count = take_record(p, &mod_type_team);
    } else if (strcmp(type, "input") == 0) {
        count = take_record(p, &mod_type_input);
    } else if (strcmp(type, "mission") == 0) {
        count = take_record(p, &mod_type_mission);
    }
    return count == 1;
}

static const Row *row_of(const char *type, const char *key)
{
    size_t i;

    for (i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (strcmp(rows[i].type, type) == 0 && strcmp(rows[i].key, key) == 0)
            return &rows[i];
    return NULL;
}

static void check_key(const char *type, const char *key)
{
    static Picture before, again, after;
    const Row *row = row_of(type, key);

    if (row == NULL) {
        fail(type, key, "no row in this test, add one with a value");
        return;
    }
    if (!take(&before, type, row->common, row->before) || !take(&again, type, row->common, row->before))
        fail(type, key, "the section with no value is refused");
    else if (memcmp(&before, &again, sizeof before) != 0)
        fail(type, key, "the same section gives two results");
    else if (!take(&after, type, row->common, row->after))
        fail(type, key, "the section with the value is refused");
    else if (memcmp(&before, &after, sizeof before) == 0)
        fail(type, key, "the value changes nothing");
}

int main(void)
{
    const char *ids[1] = {"keys"};
    int t, k, count = 0;

    if (!sv_record_memory_init())
        return 1;
    x87_init();
    sr_server = 1;
    _mkdir("build");
    _mkdir("build/key_use_test");
    if (_chdir("build/key_use_test") != 0)
        return 1;
    _mkdir("overrosa");
    _mkdir("overrosa/mods");
    _mkdir("overrosa/mods/keys");
    _mkdir("overrosa/mods/keys/content");
    _mkdir("overrosa/mods/keys/model");
    _mkdir("overrosa/mods/keys/texture");
    write_file("overrosa/mods/keys/mod.ini", "id=keys\nname=Keys\nversion=1\nformat=2\nrequired=true\n");
    write_file("overrosa/mods/keys/content/all.ini", "[thing]\ntype=item\n" THING);
    write_file("overrosa/mods/keys/model/one.csm", "x");
    write_file("overrosa/mods/keys/texture/one.png", "x");
    setupobjecttypes();
    setupbullettypes();
    setupitemtypes();
    if (asset_mods_set(ids, 1) != 1)
        fail("", "mod", "the mod of the test does not load");
    for (t = 0; t < mod_type_count(); t++)
        for (k = 0; k < mod_key_count(mod_type_at(t)); k++, count++)
            check_key(mod_type_at(t)->name, mod_key_at(mod_type_at(t), k, NULL)->name);
    if (count != (int)(sizeof rows / sizeof rows[0]))
        fail("", "rows", "a row names a key that is gone");
    printf("%d keys, %d failures\n", count, failures);
    return failures != 0;
}
