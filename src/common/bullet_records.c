/* The keys of a bullet type. See bullet_records.h. */
#include "bullet_records.h"

#include "content_limits.h"
#include "mod_parts.h"

#define FIELD(f) offsetof(BulletRecord, f), sizeof(((BulletRecord *)0)->f)

/* The damage of a hit comes from the mass and the speed, and the client draws the caliber and the length. */
static const ModKey own[] = {
    {"mass", MOD_KEY_NUMBER, MOD_UNIT_MASS, FIELD(mass), .min = 0.0005, .max = 100000, .flags = MOD_KEY_PLAY | MOD_KEY_NEEDED, .help = "The weight. With the speed it gives the damage"},
    {"drag", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(drag), .min = 0, .max = 0.1, .flags = MOD_KEY_NEEDED, .help = "How the air slows it"},
    {"caliber", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(caliber), .min = 0.001, .max = 0.05, .flags = MOD_KEY_NEEDED, .help = "The width"},
    {"length", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(length), .min = 0.005, .max = 0.2, .flags = MOD_KEY_NEEDED, .help = "The length"},
    {"damage_scale", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(damage_scale), .min = 0, .max = 100, .flags = MOD_KEY_PLAY, .standard = "1", .help = "The damage. 1 is the damage of the game"},
    {"damage_scale.head", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(damage_head), .min = 0, .max = 100, .flags = MOD_KEY_PLAY, .standard = "1",
     .help = "The damage to a head, on top of damage_scale. The game already does more there"},
    {"damage_scale.torso", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(damage_torso), .min = 0, .max = 100, .flags = MOD_KEY_PLAY, .standard = "1", .help = "The damage to a torso"},
    {"damage_scale.arm", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(damage_arm), .min = 0, .max = 100, .flags = MOD_KEY_PLAY, .standard = "1", .help = "The damage to an arm"},
    {"damage_scale.leg", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(damage_leg), .min = 0, .max = 100, .flags = MOD_KEY_PLAY, .standard = "1", .help = "The damage to a leg"},
    {"damage_scale.vehicle", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(damage_vehicle), .min = 0, .max = 100, .flags = MOD_KEY_PLAY, .standard = "1", .help = "The damage to a vehicle"},
    {"stun", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(stun), .min = 0, .max = 100, .flags = MOD_KEY_PLAY, .standard = "3",
     .help = "How long the target loses its balance: ticks for each point of damage. The Magnum has 6"},
    {"bleed_chance", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(bleed_chance), .min = 0, .max = 1,
     .help = "The chance that the target bleeds. With no key a harder hit bleeds more often"},
    {"push", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(push), .min = 0, .max = 1000, .flags = MOD_KEY_PLAY, .standard = "1", .help = "The push on the target. 1 is normal"},
    {"gravity", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(gravity), .min = -2, .max = 4, .flags = MOD_KEY_PLAY, .standard = "1", .help = "How the bullet falls. 1 is the gravity of the game"},
    {"lifetime", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(lifetime), .min = 6, .max = 1800, .standard = "10s", .help = "The end of the flight"},
};

static const ModKeyGroup groups[] = {
    MOD_OWN(own),
    MOD_PART(mod_part_look, BulletRecord, look),
    MOD_PART(mod_part_event, BulletRecord, look),
};

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    BulletRecord *r = data;

    if (!mod_seen(seen, "bleed_chance"))
        r->bleed_chance = BULLET_BLEED_BY_DAMAGE;
    return entity_look_check(&r->look, BULLET_EVENTS, why, why_size);
}

const ModType mod_type_bullet = {
    .name = "bullet", .record_size = sizeof(BulletRecord), .max_sections = 256, .max_records = CONTENT_NEW_BULLET_TYPES, .first_number = CONTENT_BULLET_TYPES_BASE,
    .game = MOD_TARGET_BULLET, .game_count = CONTENT_BULLET_TYPES_BASE, .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish, .stand_in = "mass=0.008\ndrag=0.001\ncaliber=0.008\nlength=0.03\n",
    .help = "A bullet that a gun can name",
};
