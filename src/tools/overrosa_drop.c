/* The drop test of the pack tool (docs/pack.md): build each vehicle of the mods of a folder with the physics of the game, drop it
 * and refuse a body that is not stable. The reader of the records checks the numbers and the indexes, not the physics, so a body
 * with too few bonds can still fold or give a number that is not finite. This tool finds that before a server offers the mod.
 *
 *   overrosa_drop [folder]
 *
 * The folder holds overrosa/mods/<id>/ (the layout of a game folder). The default is the current folder. The exit code is 0 when
 * every vehicle is stable, 1 when a vehicle fails or a record is refused, and 2 when the folder has no vehicle or cannot be used. */
#include <direct.h>
#include <io.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "assets.h"
#include "bonds.h"
#include "bullets.h"
#include "humans.h"
#include "items.h"
#include "mod_files.h"
#include "object_types.h"
#include "objects.h"
#include "particles.h"
#include "sr_os.h"
#include "vehicle_mods.h"
#include "vehicle_records.h"

void x87_init(void);
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

#define MAX_MODS 64
#define DROP_TICKS 120
#define SPACING 100.0f
/* A rigid body gets its shape back after a small push, because its bonds pull the frame points to their places. Each frame point
 * starts PUSH meters from its place, and the body falls DROP_TICKS ticks. A frame distance that is more than SHAPE_LIMIT (as a
 * ratio) off its rest value means that the body has too few bonds: it folds or flies apart. A body in free fall with no push would
 * pass with no bond at all, because every point falls the same way. */
#define PUSH 0.25f
#define SHAPE_LIMIT 0.1f
/* The base bodies of the game are not rigid everywhere (the cabin of the truck gives way), so a vehicle that is made from a base
 * may change its shape as much as the base does, plus SHAPE_LIMIT. */
#define BASE_TYPES VEHICLE_BASES_FIXED
#define DROP_MAX_PARTICLES 64 /* the object type of the game holds 64 particles */

static float distance(const vec3 *a, const vec3 *b)
{
    const float x = a->x - b->x, y = a->y - b->y, z = a->z - b->z;

    return sqrtf(x * x + y * y + z * z);
}

static int finite(const vec3 *v)
{
    return isfinite(v->x) && isfinite(v->y) && isfinite(v->z);
}

typedef struct Dropped {
    int object;
    vec3 start[DROP_MAX_PARTICLES]; /* the rest place of each particle */
    float worst;                    /* the largest change of a distance between two frame points, as a ratio of the rest value */
    int worst_i, worst_j;
    float worst_before, worst_after;
} Dropped;

/* Make an object of the type, push its frame points and keep the rest place. */
static void make_dropped(Dropped *d, int type, float x)
{
    vec3 pos = {x, 50.0f, 0.0f}, vel = {0.0f, 0.0f, 0.0f}, rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Object *o;
    int p;

    memset(d, 0, sizeof *d);
    d->object = createobject(type, &pos, &vel, rot, 0);
    if (d->object < 0)
        return;
    o = &sr_objects[d->object];
    for (p = 0; p < o->num_particles && p < DROP_MAX_PARTICLES; p++) {
        Particle *pt = &sr_particles[o->particles[p]];

        d->start[p] = pt->pos;
        if (p < o->num_frame_particles) {
            /* A fixed pattern, so that a run always gives the same answer. */
            pt->pos.x += PUSH * sinf((float)p * 2.1f);
            pt->pos.y += PUSH * sinf((float)p * 3.7f + 1.0f);
            pt->pos.z += PUSH * sinf((float)p * 5.3f + 2.0f);
        }
    }
}

/* After the fall: 1 when every particle is finite and the body fell. Fills the shape change. */
static int measure(Dropped *d, const char **why)
{
    const Object *o = &sr_objects[d->object];
    const int frame = o->num_frame_particles;
    int i, j;

    for (i = 0; i < o->num_particles; i++)
        if (!finite(&sr_particles[o->particles[i]].pos)) {
            *why = "a particle is not finite after the fall";
            return 0;
        }
    if (!(sr_particles[o->particles[0]].pos.y < d->start[0].y)) {
        *why = "the body does not fall";
        return 0;
    }
    for (i = 0; i < frame; i++)
        for (j = i + 1; j < frame; j++) {
            const float before = distance(&d->start[i], &d->start[j]);
            const float after = distance(&sr_particles[o->particles[i]].pos, &sr_particles[o->particles[j]].pos);

            if (before > 0.01f && fabsf(after - before) / before > d->worst) {
                d->worst = fabsf(after - before) / before;
                d->worst_i = i;
                d->worst_j = j;
                d->worst_before = before;
                d->worst_after = after;
            }
        }
    return 1;
}

int main(int argc, char **argv)
{
    const char *ids[MAX_MODS];
    char names[MAX_MODS][128];
    struct _finddata_t found;
    intptr_t handle;
    Dropped dropped[CONTENT_NEW_VEHICLE_TYPES], bases[BASE_TYPES];
    const VehicleCatalog *catalog;
    const ModBuild *build;
    int mods = 0, count, i, step, failures = 0, changed = 0;

    if (argc > 2 || (argc == 2 && _chdir(argv[1]) != 0)) {
        fprintf(stderr, "usage: overrosa_drop [folder with overrosa/mods]\n");
        return 2;
    }
    handle = _findfirst("overrosa/mods/*", &found);
    if (handle != -1) {
        do {
            if ((found.attrib & _A_SUBDIR) && found.name[0] != '.' && mods < MAX_MODS && strlen(found.name) < sizeof names[0]) {
                strcpy(names[mods], found.name);
                ids[mods] = names[mods];
                mods++;
            }
        } while (_findnext(handle, &found) == 0);
        _findclose(handle);
    }
    if (mods == 0) {
        fprintf(stderr, "overrosa_drop: no mod in overrosa/mods\n");
        return 2;
    }
    if (!sv_record_memory_init())
        return 2;
    x87_init();
    setupbody();
    sr_server = 1;
    os_srand(1);
    setupobjecttypes();
    setupbullettypes();
    setupitemtypes();
    {
        const int active = asset_mods_set(ids, mods);

        if (active != mods)
            printf("note: %d of %d mods are invalid, skipped\n", mods - active, mods);
    }
    count = vehicle_mods_reload();
    catalog = vehicle_mods_catalog();
    build = mod_files_build();
    for (i = 0; build != NULL && i < build->issues.count; i++) {
        printf("REFUSED %s\n", build->issues.items[i]);
        failures++;
    }
    for (i = 0; i < BASE_TYPES; i++)
        changed += vehicle_mods_entry(i) != NULL;
    if (count + changed == 0 && failures == 0) {
        fprintf(stderr, "overrosa_drop: no vehicle in the mods\n");
        return 2;
    }
    /* The vehicles stand far apart, so that they do not touch each other, and fall together with the base bodies. */
    for (i = 0; i < count; i++)
        make_dropped(&dropped[i], CONTENT_OBJECT_TYPES_BASE + i, SPACING * (float)i);
    for (i = 0; i < BASE_TYPES; i++)
        make_dropped(&bases[i], i, SPACING * (float)(count + i));
    sr_data_numofstaticbonds = sr_numofbonds;
    for (step = 0; step < DROP_TICKS; step++) {
        particlesimulation();
        objectsimulation();
        bondsimulation2();
    }
    for (i = 0; i < BASE_TYPES; i++) {
        const char *ignored = NULL;

        if (bases[i].object >= 0)
            measure(&bases[i], &ignored);
        /* A patch of a vehicle of the game. Its body before the patch is not here, so only the fall counts. */
        if (vehicle_mods_entry(i) != NULL) {
            printf("%s %s:%s %s (shape change %.3f)\n", ignored != NULL ? "FAIL" : "ok  ", MOD_GAME, vehicle_mods_entry(i)->record.name,
                   ignored != NULL ? ignored : "with its patches", bases[i].worst);
            failures += ignored != NULL;
        }
    }
    for (i = 0; i < count; i++) {
        const VehicleRecord *r = &catalog->entries[i].record;
        const char *why = NULL;
        float limit = SHAPE_LIMIT;

        if (dropped[i].object < 0)
            why = "the game cannot make the object";
        else if (measure(&dropped[i], &why)) {
            if (r->parent < BASE_TYPES && bases[r->parent].object >= 0)
                limit += bases[r->parent].worst;
            if (dropped[i].worst > limit)
                why = "the body does not keep its shape in the fall";
        }
        if (why) {
            printf("FAIL %s:%s %s (shape change %.3f, limit %.3f, points %d and %d: %.3f to %.3f)\n", catalog->entries[i].mod, r->name,
                   why, dropped[i].worst, limit, dropped[i].worst_i, dropped[i].worst_j, dropped[i].worst_before, dropped[i].worst_after);
            failures++;
        } else {
            printf("ok   %s:%s (shape change %.3f, limit %.3f)\n", catalog->entries[i].mod, r->name, dropped[i].worst, limit);
        }
    }
    printf("%d vehicles, %d problems\n", count + changed, failures);
    return failures ? 1 : 0;
}
