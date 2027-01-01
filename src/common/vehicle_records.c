/* The keys of a vehicle. See vehicle_records.h and docs/modular.md (S4). */
#include "vehicle_records.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "content_limits.h"

/* The size of the body of each base: width, height and length in meters. The key "size" gives a scale from them. A test compares
 * these numbers with the particles of the game. */
const float vehicle_base_size[VEHICLE_BASES][3] = {
    {2.0f, 0.875f, 5.6875f}, {2.0f, 0.875f, 5.6875f}, {2.0f, 0.875f, 4.59375f}, {2.0f, 0.875f, 7.4375f}, {2.0f, 0.765625f, 4.59375f},
    {2.0f, 0.765625f, 4.59375f}, {2.0f, 0.7875f, 4.5f}, {2.25f, 1.25f, 5.25f}, {2.0f, 0.9f, 4.75f}, {2.25f, 2.375f, 4.5f},
    {2.25f, 3.5f, 15.25f}, {1.0f, 1.0f, 1.0f}};

#define SCALE_MIN 0.5
#define SCALE_MAX 2.0

int vehicle_record_scale(const VehicleRecord *record, float scale[3])
{
    int axis;

    for (axis = 0; axis < 3; axis++) {
        float v = record->size[axis] > 0.0f ? record->size[axis] / vehicle_base_size[record->parent][axis] : record->scale[axis];

        if (!(v >= SCALE_MIN && v <= SCALE_MAX))
            return 0;
        scale[axis] = v;
    }
    return 1;
}

static float distance(const float *a, const float *b)
{
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

    return sqrtf(x * x + y * y + z * z);
}

/* Write a rule of a list of the body: "<key>: <problem>". Return 1. */
static int shape_wrong(char *why, size_t why_size, char kind, int index, const char *problem)
{
    snprintf(why, why_size, "%c%d: %s", kind, index, problem);
    return 1;
}

/* The rules of the body of overrosa:custom: every index is inside the list, no bond has a length that the solver cannot hold, and
 * the lists have the sizes that the object needs. The numbers of a key have their own limits (read_shape). Return 1 and fill "why" when
 * a rule fails. */
static int shape_problem(const VehicleRecord *r, char *why, size_t why_size)
{
    const VehicleShape *sh = &r->shape;
    int i, k;

    if (sh->particle_count < 4 || sh->bond_count < 3 || sh->face_count < 1) {
        snprintf(why, why_size, "parent: overrosa:custom requires at least 4 particles, 3 bonds and 1 face");
        return 1;
    }
    if (r->mass <= 0.0f) {
        snprintf(why, why_size, "missing key \"mass\"");
        return 1;
    }
    if (r->frame > sh->particle_count) {
        snprintf(why, why_size, "frame: invalid value \"%d\", expected a whole number from 4 to %d", r->frame, sh->particle_count);
        return 1;
    }
    for (i = 0; i < sh->bond_count; i++) {
        const int a = sh->bond[i][0], b = sh->bond[i][1];

        if (a >= sh->particle_count || b >= sh->particle_count)
            return shape_wrong(why, why_size, 'b', i, "particle not found");
        if (a == b)
            return shape_wrong(why, why_size, 'b', i, "duplicate particle");
        if (distance(sh->particle[a], sh->particle[b]) < 0.1f)
            return shape_wrong(why, why_size, 'b', i, "bond too short (min 0.1)");
    }
    for (i = 0; i < sh->face_count; i++) {
        const VehicleFace *f = &sh->face[i];
        const char kind = f->corners == 4 ? 'f' : 't';

        for (k = 0; k < f->corners; k++) {
            int j;

            if (f->v[k] >= sh->particle_count)
                return shape_wrong(why, why_size, kind, i, "particle not found");
            for (j = 0; j < k; j++)
                if (f->v[j] == f->v[k])
                    return shape_wrong(why, why_size, kind, i, "duplicate particle");
        }
    }
    for (i = 0; i < sh->wheel_count; i++) {
        const VehicleWheel *w = &sh->wheel[i];

        if (w->a >= sh->particle_count || w->b >= sh->particle_count)
            return shape_wrong(why, why_size, 'w', i, "particle not found");
        if (w->a == w->b)
            return shape_wrong(why, why_size, 'w', i, "duplicate particle");
        if (distance(sh->particle[w->a], sh->particle[w->b]) < 0.1f)
            return shape_wrong(why, why_size, 'w', i, "particles too close (min 0.1)");
    }
    return 0;
}

/* Write "<key>: <problem>" for the first of the keys that came. Return 1 when one came. */
static int key_rule(const ModSeen *seen, const char *const *names, int count, const char *problem, char *why, size_t why_size)
{
    int k;

    for (k = 0; k < count; k++)
        if (mod_seen(seen, names[k])) {
            snprintf(why, why_size, "%s: %s", names[k], problem);
            return 1;
        }
    return 0;
}

/* The rules between keys. Return 1 and fill "why" when a rule fails. */
static int record_problem(const VehicleRecord *r, const ModSeen *seen, char *why, size_t why_size)
{
    static const char *const size_key[] = {"size"};
    static const char *const cabin_body[] = {"cabin", "body"};
    static const char *const sold[] = {"shop", "traffic"};
    static const char *const engine[] = {"drive.power", "shop", "traffic"};
    static const char *const base_only[] = {"size", "cabin", "body", "axle_front", "axle_rear", "wheel.mass", "wheel.radius", "wheel.ride_height"};
    static const char *const custom_only[] = {"frame", "state", "axle_width", "wheelbase"};
    float scale[3];
    const int custom = r->parent == VEHICLE_BASE_CUSTOM;
    const VehicleShape *sh = &r->shape;

    if (mod_seen(seen, "scale") && key_rule(seen, size_key, 1, "cannot be used with scale", why, why_size))
        return 1;
    if (r->parent >= VEHICLE_BASE_CARS && !custom && key_rule(seen, cabin_body, MOD_COUNT(cabin_body), "requires a car as parent, not a van", why, why_size))
        return 1;
    if (custom) {
        if (key_rule(seen, base_only, MOD_COUNT(base_only), "cannot be used with parent=overrosa:custom", why, why_size))
            return 1;
        if (r->state != 1 && key_rule(seen, sold, MOD_COUNT(sold), "requires state=1", why, why_size))
            return 1;
        return shape_problem(r, why, why_size);
    }
    if (key_rule(seen, custom_only, MOD_COUNT(custom_only), "requires parent=overrosa:custom", why, why_size))
        return 1;
    if (r->parent == VEHICLE_BASE_TRAILER && key_rule(seen, engine, MOD_COUNT(engine), "cannot be used with parent=overrosa:trailer", why, why_size))
        return 1;
    if (sh->particle_count + sh->bond_count + sh->face_count + sh->wheel_count + sh->seat_count > 0) {
        snprintf(why, why_size, "particles, bonds, faces, wheels and seats require parent=overrosa:custom");
        return 1;
    }
    if (r->mass > 0.0f && r->mass < 100.0f) {
        snprintf(why, why_size, "mass: invalid value \"%g\", expected a number from 100 to 20000", (double)r->mass);
        return 1;
    }
    if (!vehicle_record_scale(r, scale)) {
        const float *size = vehicle_base_size[r->parent];

        snprintf(why, why_size, "size: out of range for parent=overrosa:%s, expected %g, %g, %g to %g, %g, %g", mod_game_name(MOD_TARGET_VEHICLE, r->parent),
                 size[0] * SCALE_MIN, size[1] * SCALE_MIN, size[2] * SCALE_MIN, size[0] * SCALE_MAX, size[1] * SCALE_MAX, size[2] * SCALE_MAX);
        return 1;
    }
    return 0;
}

/* The numbers of a value: "1, 2.5, 3". Return the count, or -1 when a part is not a number or there are more than "max". */
static int read_list(const char *value, double *out, int max)
{
    char one[MOD_LINE_MAX + 1];
    int n = 0;

    if (value[0] == 0 || value[strlen(value) - 1] == ',')
        return -1;
    while (mod_list_next(&value, one, sizeof one))
        if (n >= max || !mod_read_number(one, MOD_UNIT_NONE, -1e9, 1e9, &out[n++]))
            return -1;
    return n;
}

static int in_range(double v, double min, double max)
{
    return v >= min && v <= max;
}

static int whole(double v, double max)
{
    return v == floor(v) && v >= 0.0 && v <= max;
}

/* One of the lists of a custom body: how many entries it has and can have. */
typedef struct ShapeList {
    int count, most;
    const char *what;
} ShapeList;

static ShapeList shape_list(const VehicleShape *sh, char kind)
{
    const ShapeList particles = {sh->particle_count, VEHICLE_SHAPE_PARTICLES, "particles"};
    const ShapeList bonds = {sh->bond_count, VEHICLE_SHAPE_BONDS, "bonds"};
    const ShapeList faces = {sh->face_count, VEHICLE_SHAPE_FACES, "faces"};
    const ShapeList wheels = {sh->wheel_count, VEHICLE_SHAPE_WHEELS, "wheels"};
    const ShapeList seats = {sh->seat_count, VEHICLE_SHAPE_SEATS, "seats"};

    return kind == 'p' ? particles : kind == 'b' ? bonds : kind == 'w' ? wheels : kind == 's' ? seats : faces;
}

/* A key of the body of overrosa:custom: a letter and a number. p particle (x, y, z, mass), b bond (a, b), f quad face (4 particles, armor, window),
 * t triangle face (3 particles, armor, window), w wheel (a, b, where on the line, radius, mass, ride) and s seat (x, y, z). The number is the
 * place in the list, and the lists have no gap: the first key is 0. */
static int read_shape(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    VehicleShape *sh = field;
    const char kind = (char)(name[0] | 32);
    double v[8];
    int n, index, k, ok = 0;
    const ShapeList list = shape_list(sh, kind);

    index = strlen(part) > 3 ? -1 : atoi(part);
    if (index != list.count) {
        snprintf(why, why_size, "%s: out of order, expected %c%d", name, kind, list.count);
        return 0;
    }
    if (list.count >= list.most) {
        snprintf(why, why_size, "%s: too many %s (max %d)", name, list.what, list.most);
        return 0;
    }
    n = read_list(value, v, 8);
    if (n < 0)
        return 0;
    switch (kind) {
    case 'p':
        ok = n == 4 && in_range(v[0], -16, 16) &&
             in_range(v[1], -16, 16) && in_range(v[2], -16, 16) && in_range(v[3], 0.1, 1000);
        if (ok) {
            for (k = 0; k < 4; k++)
                sh->particle[index][k] = (float)v[k];
            sh->particle_count++;
        }
        break;
    case 'b':
        ok = n == 2 && whole(v[0], VEHICLE_SHAPE_PARTICLES - 1) &&
             whole(v[1], VEHICLE_SHAPE_PARTICLES - 1);
        if (ok) {
            sh->bond[index][0] = (unsigned char)v[0];
            sh->bond[index][1] = (unsigned char)v[1];
            sh->bond_count++;
        }
        break;
    case 'f':
    case 't': {
        const int corners = kind == 'f' ? 4 : 3;

        ok = n == corners + 2 && in_range(v[corners], 0.1, 64) &&
             whole(v[corners + 1], 1);
        for (k = 0; ok && k < corners; k++)
            ok = whole(v[k], VEHICLE_SHAPE_PARTICLES - 1);
        if (ok) {
            VehicleFace *f = &sh->face[index];

            f->corners = (unsigned char)corners;
            for (k = 0; k < corners; k++)
                f->v[k] = (unsigned char)v[k];
            f->armor = (float)v[corners];
            f->window = (unsigned char)v[corners + 1];
            sh->face_count++;
        }
        break;
    }
    case 'w':
        ok = n == 6 && whole(v[0], VEHICLE_SHAPE_PARTICLES - 1) &&
             whole(v[1], VEHICLE_SHAPE_PARTICLES - 1) && in_range(v[2], 0, 1) && in_range(v[3], 0.2, 1) && in_range(v[4], 4, 200) &&
             in_range(v[5], -1, 1);
        if (ok) {
            VehicleWheel *w = &sh->wheel[index];

            w->a = (unsigned char)v[0];
            w->b = (unsigned char)v[1];
            w->weight_b = (float)v[2];
            w->radius = (float)v[3];
            w->mass = (float)v[4];
            w->ride = (float)v[5];
            sh->wheel_count++;
        }
        break;
    case 's':
        ok = n == 3 && in_range(v[0], -16, 16) &&
             in_range(v[1], -16, 16) && in_range(v[2], -16, 16);
        if (ok) {
            for (k = 0; k < 3; k++)
                sh->seat[index][k] = (float)v[k];
            sh->seat_count++;
        }
        break;
    }
    return ok;
}

#define FIELD(f) offsetof(VehicleRecord, f), sizeof(((VehicleRecord *)0)->f)
#define SHAPE(name, expected, help) {name, MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(shape), 0, 0, MOD_KEY_PLACE, MOD_TARGET_NONE, NULL, NULL, expected, read_shape, help}

/* The order of the names of MOD_TARGET_VEHICLE. A test compares the two lists. */
static const char *const parent_words[] = {"overrosa:town", "overrosa:town2", "overrosa:metro", "overrosa:limo", "overrosa:turbo", "overrosa:turbo_s", "overrosa:beamer",
                                         "overrosa:van", "overrosa:minivan", "overrosa:truck", "overrosa:trailer", "overrosa:custom", NULL};

/* The limits keep the car inside what the physics of the game handles: a scale of 0.5 to 2 and a mass of 100 kg to 20 t for a car of
 * a base (a custom body may be as light as 1 kg, because a prop is light). */
static const ModKey own[] = {
    {"parent", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(parent), .words = parent_words, .flags = MOD_KEY_NEEDED, .help = "The vehicle that it starts from"},
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The name that a player sees. With no key it is the name of the section"},
    {"mass", MOD_KEY_NUMBER, MOD_UNIT_MASS, FIELD(mass), .min = 1, .max = 20000, .flags = MOD_KEY_PLAY, .help = "The weight"},
    {"scale", MOD_KEY_VEC3, MOD_UNIT_NONE, FIELD(scale), .min = SCALE_MIN, .max = SCALE_MAX, .standard = "1, 1, 1", .help = "Changes the size of the parent: width, height, length"},
    {"size", MOD_KEY_VEC3, MOD_UNIT_LENGTH, FIELD(size), .min = 0.25, .max = 16, .help = "The size in place of the scale"},
    {"cabin", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(cabin), .min = 1, .max = VEHICLE_CABINS, .help = "The shape of the cabin of a car"},
    {"body", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(body), .min = 1, .max = VEHICLE_BODIES, .help = "The shape of the body of a car"},
    {"model", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(model), .target = MOD_TARGET_MODEL, .help = "The model"},
    {"texture", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(texture), .target = MOD_TARGET_TEXTURE, .help = "The picture of the model"},
    {"axle_front", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(axle_front), .min = 0, .max = 1, .help = "The place of the front axle on the body"},
    {"axle_rear", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(axle_rear), .min = 0, .max = 1, .help = "The place of the rear axle on the body"},
    {"axle_width", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(axle_width), .min = 0.5, .max = 4, .help = "overrosa:custom: the width between the wheels"},
    {"wheelbase", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(wheelbase), .min = 1, .max = 16, .help = "overrosa:custom: the length between the axles"},
    {"frame", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(frame), .min = 4, .max = VEHICLE_SHAPE_PARTICLES, .help = "overrosa:custom: how many of the first particles are the frame"},
    {"state", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(state), .min = 0, .max = 1, .help = "overrosa:custom: 1 is a car, 0 is a thing that the physics moves"},
    SHAPE("p<n>", "x, y, z from -16 to 16 and a mass from 0.1 to 1000", "overrosa:custom: a particle"),
    SHAPE("b<n>", "two particle numbers", "overrosa:custom: a bond"),
    SHAPE("f<n>", "4 particle numbers, armor from 0.1 to 64, window 0 or 1", "overrosa:custom: a face with 4 corners"),
    SHAPE("t<n>", "3 particle numbers, armor from 0.1 to 64, window 0 or 1", "overrosa:custom: a face with 3 corners"),
    SHAPE("w<n>", "2 particle numbers, place 0 to 1, radius 0.2 to 1, mass 4 to 200, ride -1 to 1", "overrosa:custom: a wheel"),
    SHAPE("s<n>", "three numbers x, y, z from -16 to 16", "overrosa:custom: a seat"),
    {"traffic", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(traffic), .min = 0, .max = 100, .flags = MOD_KEY_SERVER,
     .help = "How often the traffic uses it, next to the other vehicles of the mods. 0 is never"},
};

static const ModKeyGroup groups[] = {
    MOD_OWN(own),
    MOD_PART(mod_part_drive, VehicleRecord, drive),
    MOD_PART(mod_part_wheel, VehicleRecord, wheel),
    MOD_PART(mod_part_sale, VehicleRecord, sale),
    MOD_PART(mod_part_look, VehicleRecord, look),
    MOD_PART(mod_part_event, VehicleRecord, look),
    MOD_PART(mod_part_loop_effect, VehicleRecord, loops),
    MOD_PART(mod_part_states, VehicleRecord, states),
};

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    VehicleRecord *r = data;

    if (record_problem(r, seen, why, why_size) || !entity_look_check(&r->look, VEHICLE_EVENTS, why, why_size) ||
        !mod_states_check(&r->states, &r->look, &r->loops, VEHICLE_STATES, why, why_size))
        return 0;
    /* 0 is a good value for these three keys, so a bit tells that the record has one. */
    r->tune = (mod_seen(seen, "axle_front") ? VEHICLE_TUNE_AXLE_FRONT : 0) | (mod_seen(seen, "axle_rear") ? VEHICLE_TUNE_AXLE_REAR : 0) |
              (mod_seen(seen, "wheel.ride_height") ? VEHICLE_TUNE_WHEEL_RIDE : 0);
    if (!mod_seen(seen, "price"))
        r->sale.price = MOD_PRICE_NOT_SET;
    if (r->title[0] == 0)
        snprintf(r->title, sizeof r->title, "%.*s", MOD_TITLE_SIZE - 1, r->name);
    return 1;
}

const ModType mod_type_vehicle = {
    .name = "vehicle", .record_size = sizeof(VehicleRecord), .max_sections = 256, .max_records = CONTENT_NEW_VEHICLE_TYPES,
    .first_number = CONTENT_OBJECT_TYPES_BASE, .game = MOD_TARGET_VEHICLE, .game_count = VEHICLE_BASES_FIXED, .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish,
    .stand_in = "parent=overrosa:town\n", .help = "A car, a trailer or a thing that the physics moves",
};
