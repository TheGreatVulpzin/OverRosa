/* The keys of a bullet type. See bullet_records.h. */
#include "bullet_records.h"

#include "content_limits.h"
#include "mod_parts.h"

#define FIELD(f) offsetof(BulletRecord, f), sizeof(((BulletRecord *)0)->f)

/* The damage of a hit comes from the mass and the speed, and the client draws the caliber and the length. */
static const ModKey own[] = {
    {"mass", MOD_KEY_NUMBER, MOD_UNIT_MASS, FIELD(mass), .min = 0.0005, .max = 0.1, .flags = MOD_KEY_NEEDED, .help = "The weight. With the speed it gives the damage"},
    {"drag", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(drag), .min = 0, .max = 0.1, .flags = MOD_KEY_NEEDED, .help = "How the air slows it"},
    {"caliber", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(caliber), .min = 0.001, .max = 0.05, .flags = MOD_KEY_NEEDED, .help = "The width"},
    {"length", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(length), .min = 0.005, .max = 0.2, .flags = MOD_KEY_NEEDED, .help = "The length"},
};

static const ModKeyGroup groups[] = {MOD_OWN(own)};

const ModType mod_type_bullet = {
    .name = "bullet", .record_size = sizeof(BulletRecord), .max_sections = 256, .max_records = CONTENT_NEW_BULLET_TYPES, .first_number = CONTENT_BULLET_TYPES_BASE,
    .game = MOD_TARGET_BULLET, .game_count = CONTENT_BULLET_TYPES_BASE, .groups = groups, .group_count = MOD_COUNT(groups), .stand_in = "mass=0.008\ndrag=0.001\ncaliber=0.008\nlength=0.03\n",
    .help = "A bullet that a gun can name",
};
