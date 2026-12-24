/* The records of bullet types: the sections of content/<file>.ini with type=bullet. A gun names one with gun.bullet. The speed belongs to the
 * gun, so two guns can share a bullet. The code has no dependency on the game. */
#ifndef SR_BULLET_RECORDS_H
#define SR_BULLET_RECORDS_H

#include "mod_records.h"

typedef struct BulletRecord {
    char name[MOD_NAME_SIZE];
    float mass; /* kg */
    float drag;
    float caliber; /* meters */
    float length;  /* meters */
} BulletRecord;

extern const ModType mod_type_bullet;

#endif /* SR_BULLET_RECORDS_H */
