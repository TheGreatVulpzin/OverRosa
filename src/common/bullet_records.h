/* The records of bullet types: the sections of content/<file>.ini with type=bullet. A gun names one with gun.bullet. The speed belongs to the
 * gun, so two guns can share a bullet. The code has no dependency on the game. */
#ifndef SR_BULLET_RECORDS_H
#define SR_BULLET_RECORDS_H

#include "entity_look.h"
#include "mod_records.h"

#define BULLET_BLEED_BY_DAMAGE (-1.0f) /* no key: the rule of the game, a harder hit bleeds more often */

typedef struct BulletRecord {
    char name[MOD_NAME_SIZE];
    float mass; /* kg */
    float drag;
    float caliber; /* meters */
    float length;  /* meters */
    float damage_scale; /* 1 is the damage of the game. The next ones multiply it for one part of the target */
    float damage_head, damage_torso, damage_arm, damage_leg, damage_vehicle;
    float stun;         /* ticks for each point of damage */
    float bleed_chance; /* or BULLET_BLEED_BY_DAMAGE */
    float push;
    float gravity;
    int lifetime; /* ticks */
    EntityLook look; /* the events hit, hit_wall, hit_body, hit_metal, hit_vehicle and expire */
} BulletRecord;

extern const ModType mod_type_bullet;

#endif /* SR_BULLET_RECORDS_H */
