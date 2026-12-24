/* The reader of the vehicle records. See vehicle_records.h and docs/modular.md (S4). */
#include "vehicle_records.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"
#include "item_records.h"

const char *const vehicle_base_names[VEHICLE_BASES] = {"town", "town2", "metro", "limo", "turbo", "turbo_s", "beamer", "van", "minivan", "truck", "trailer", "custom"};

/* The size of the body of each base: width, height and length in meters. The key "size" gives a scale from them. A test compares
 * these numbers with the particles of the game. */
const float vehicle_base_size[VEHICLE_BASES][3] = {
    {2.0f, 0.875f, 5.6875f}, {2.0f, 0.875f, 5.6875f}, {2.0f, 0.875f, 4.59375f}, {2.0f, 0.875f, 7.4375f}, {2.0f, 0.765625f, 4.59375f},
    {2.0f, 0.765625f, 4.59375f}, {2.0f, 0.7875f, 4.5f}, {2.25f, 1.25f, 5.25f}, {2.0f, 0.9f, 4.75f}, {2.25f, 2.375f, 4.5f},
    {2.25f, 3.5f, 15.25f}, {1.0f, 1.0f, 1.0f}};

#define SCALE_MIN 0.5
#define SCALE_MAX 2.0

typedef enum KeyType { KEY_FLOAT, KEY_INT, KEY_BOOL, KEY_VEC3, KEY_TITLE, KEY_BASE, KEY_NAME, KEY_SHOP } KeyType;

typedef struct Key {
    const char *name;
    KeyType type;
    size_t offset;
    double min, max;
    int server;
    int required;
    int tune; /* a VEHICLE_TUNE bit that the key sets, or 0 */
} Key;

#define FIELD(f) offsetof(VehicleRecord, f)

/* The limits keep the car inside what the physics of the game handles: a scale of 0.5 to 2 and a mass of 100 kg to 20 t for a car of
 * a base (a custom body may be as light as 1 kg, because a prop is light). */
static const Key keys[] = {
    {"base", KEY_BASE, FIELD(base), 0, 0, 0, 1},
    {"title", KEY_TITLE, FIELD(title), 0, 0, 0, 0},
    {"mass", KEY_FLOAT, FIELD(mass), 1.0, 20000.0, 0, 0},
    {"power", KEY_FLOAT, FIELD(power), 0.1, 4.0, 0, 0},
    {"scale", KEY_VEC3, FIELD(scale), SCALE_MIN, SCALE_MAX, 0, 0},
    {"size", KEY_VEC3, FIELD(size), 0.25, 16.0, 0, 0},
    {"wheel_mass", KEY_FLOAT, FIELD(wheel_mass), 4.0, 200.0, 0, 0},
    {"wheel_radius", KEY_FLOAT, FIELD(wheel_radius), 0.2, 1.0, 0, 0},
    {"cabin", KEY_INT, FIELD(cabin), 1, VEHICLE_CABINS, 0, 0},
    {"body", KEY_INT, FIELD(body), 1, VEHICLE_BODIES, 0, 0},
    {"model", KEY_NAME, FIELD(model), 0, 0, 0, 0},
    {"texture", KEY_NAME, FIELD(texture), 0, 0, 0, 0},
    {"wheel_model", KEY_NAME, FIELD(wheel_model), 0, 0, 0, 0},
    {"wheel_texture", KEY_NAME, FIELD(wheel_texture), 0, 0, 0, 0},
    {"axle_front", KEY_FLOAT, FIELD(axle_front), 0.0, 1.0, 0, 0, VEHICLE_TUNE_AXLE_FRONT},
    {"axle_rear", KEY_FLOAT, FIELD(axle_rear), 0.0, 1.0, 0, 0, VEHICLE_TUNE_AXLE_REAR},
    {"wheel_ride", KEY_FLOAT, FIELD(wheel_ride), -1.0, 1.0, 0, 0, VEHICLE_TUNE_WHEEL_RIDE},
    {"frame", KEY_INT, FIELD(frame), 4, VEHICLE_SHAPE_PARTICLES, 0, 0},
    {"state", KEY_INT, FIELD(state), 0, 1, 0, 0},
    {"axle_width", KEY_FLOAT, FIELD(axle_width), 0.5, 4.0, 0, 0},
    {"wheelbase", KEY_FLOAT, FIELD(wheelbase), 1.0, 16.0, 0, 0},
    {"price", KEY_INT, FIELD(price), 1, 10000000, 1, 0},
    {"shop", KEY_SHOP, FIELD(shop), 0, 1, 1, 0},
    {"traffic", KEY_BOOL, FIELD(traffic), 0, 1, 1, 0},
};

enum { KEY_COUNT = (int)(sizeof keys / sizeof keys[0]) };

typedef struct Reader {
    VehicleParse *parse;
    VehicleRecord cur;
    char section[VEHICLE_RECORD_NAME_SIZE];
    int open, bad, line, key_line;
    unsigned long seen;
    int added;
} Reader;

static void issue(VehicleParse *parse, int line, const char *section, const char *text)
{
    VehicleIssue *it;

    if (parse->issues == NULL || parse->issue_count >= parse->max_issues)
        return;
    it = &parse->issues[parse->issue_count++];
    it->line = line;
    snprintf(it->section, sizeof it->section, "%s", section);
    snprintf(it->text, sizeof it->text, "%s", text);
}

static int equal_no_case(const char *a, const char *b)
{
    for (;; a++, b++) {
        unsigned char x = (unsigned char)*a, y = (unsigned char)*b;

        if (x >= 'A' && x <= 'Z')
            x = (unsigned char)(x + 32);
        if (y >= 'A' && y <= 'Z')
            y = (unsigned char)(y + 32);
        if (x != y)
            return 0;
        if (x == 0)
            return 1;
    }
}

/* A name of a section: it passes the file name rule of the game and has no space or colon. */
static int name_ok(const char *name)
{
    return sr_name_ok(name) && strchr(name, ' ') == NULL && strchr(name, ':') == NULL;
}

static void reset_record(Reader *r)
{
    int axis;

    memset(&r->cur, 0, sizeof r->cur);
    for (axis = 0; axis < 3; axis++)
        r->cur.scale[axis] = 1.0f;
    r->seen = 0;
    r->bad = 0;
}

int vehicle_record_scale(const VehicleRecord *record, float scale[3])
{
    int axis;

    for (axis = 0; axis < 3; axis++) {
        float v = record->size[axis] > 0.0f ? record->size[axis] / vehicle_base_size[record->base][axis] : record->scale[axis];

        if (!(v >= SCALE_MIN && v <= SCALE_MAX))
            return 0;
        scale[axis] = v;
    }
    return 1;
}

/* 1 when the section has the key of this name. */
static int has_key(const Reader *r, const char *name)
{
    int k;

    for (k = 0; k < KEY_COUNT; k++)
        if (strcmp(keys[k].name, name) == 0)
            return (r->seen & (1ul << k)) != 0;
    return 0;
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

/* The rules of the body of the base "custom": every index is inside the list, no bond has a length that the solver cannot hold, and
 * the lists have the sizes that the object needs. The numbers of a key have their own limits (read_shape_key). Return 1 and fill "why" when
 * a rule fails. */
static int shape_problem(const Reader *r, char *why, size_t why_size)
{
    const VehicleShape *sh = &r->cur.shape;
    int i, k;

    if (sh->particle_count < 4 || sh->bond_count < 3 || sh->face_count < 1) {
        snprintf(why, why_size, "base: custom requires at least 4 particles, 3 bonds and 1 face");
        return 1;
    }
    if (r->cur.mass <= 0.0f) {
        snprintf(why, why_size, "missing key \"mass\"");
        return 1;
    }
    if (r->cur.frame > sh->particle_count) {
        snprintf(why, why_size, "frame: invalid value \"%d\", expected a whole number from 4 to %d", r->cur.frame, sh->particle_count);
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
static int key_rule(const Reader *r, const char *const *names, size_t count, const char *problem, char *why, size_t why_size)
{
    size_t k;

    for (k = 0; k < count; k++)
        if (has_key(r, names[k])) {
            snprintf(why, why_size, "%s: %s", names[k], problem);
            return 1;
        }
    return 0;
}

#define COUNT(list) (sizeof(list) / sizeof(list)[0])

/* The rules between keys. Return 1 and fill "why" when a rule fails. */
static int record_problem(const Reader *r, char *why, size_t why_size)
{
    static const char *const size_key[] = {"size"};
    static const char *const cabin_body[] = {"cabin", "body"};
    static const char *const sold[] = {"shop", "traffic"};
    static const char *const engine[] = {"power", "shop", "traffic"};
    static const char *const base_only[] = {"size", "cabin", "body", "wheel_mass", "wheel_radius", "axle_front", "axle_rear", "wheel_ride"};
    static const char *const custom_only[] = {"frame", "state", "axle_width", "wheelbase"};
    float scale[3];
    const int custom = r->cur.base == VEHICLE_BASE_CUSTOM;
    const VehicleShape *sh = &r->cur.shape;

    if (has_key(r, "scale") && key_rule(r, size_key, 1, "cannot be used with scale", why, why_size))
        return 1;
    if (r->cur.base >= VEHICLE_BASE_CARS && !custom && key_rule(r, cabin_body, COUNT(cabin_body), "requires a car base, not a van", why, why_size))
        return 1;
    if (custom) {
        if (key_rule(r, base_only, COUNT(base_only), "cannot be used with base=custom", why, why_size))
            return 1;
        if (r->cur.state != 1 && key_rule(r, sold, COUNT(sold), "requires state=1", why, why_size))
            return 1;
        return shape_problem(r, why, why_size);
    }
    if (key_rule(r, custom_only, COUNT(custom_only), "requires base=custom", why, why_size))
        return 1;
    if (r->cur.base == VEHICLE_BASE_TRAILER && key_rule(r, engine, COUNT(engine), "cannot be used with base=trailer", why, why_size))
        return 1;
    if (sh->particle_count + sh->bond_count + sh->face_count + sh->wheel_count + sh->seat_count > 0) {
        snprintf(why, why_size, "particles, bonds, faces, wheels and seats require base=custom");
        return 1;
    }
    if (r->cur.mass > 0.0f && r->cur.mass < 100.0f) {
        snprintf(why, why_size, "mass: invalid value \"%g\", expected a number from 100 to 20000", (double)r->cur.mass);
        return 1;
    }
    if (!vehicle_record_scale(&r->cur, scale)) {
        const float *size = vehicle_base_size[r->cur.base];

        snprintf(why, why_size, "size: out of range for base=%s, expected %g, %g, %g to %g, %g, %g", vehicle_base_names[r->cur.base],
                 size[0] * SCALE_MIN, size[1] * SCALE_MIN, size[2] * SCALE_MIN, size[0] * SCALE_MAX, size[1] * SCALE_MAX, size[2] * SCALE_MAX);
        return 1;
    }
    return 0;
}

static void finish(Reader *r)
{
    VehicleParse *parse = r->parse;
    int k, i;

    if (!r->open)
        return;
    r->open = 0;
    if (r->bad)
        return;
    for (k = 0; k < KEY_COUNT; k++)
        if (keys[k].required && !(r->seen & (1ul << k))) {
            char text[VEHICLE_ISSUE_TEXT_SIZE];

            snprintf(text, sizeof text, "missing key \"%s\"", keys[k].name);
            issue(parse, r->line, r->section, text);
            return;
        }
    {
        char why[VEHICLE_ISSUE_TEXT_SIZE];

        if (record_problem(r, why, sizeof why)) {
            issue(parse, r->line, r->section, why);
            return;
        }
    }
    for (i = 0; i < parse->count; i++)
        if (equal_no_case(parse->records[i].name, r->section)) {
            issue(parse, r->line, r->section, "duplicate section name");
            return;
        }
    if (parse->count >= parse->max) {
        issue(parse, r->line, r->section, "too many records");
        return;
    }
    snprintf(r->cur.name, sizeof r->cur.name, "%s", r->section);
    if (r->cur.title[0] == 0)
        snprintf(r->cur.title, sizeof r->cur.title, "%.*s", VEHICLE_RECORD_TITLE_SIZE - 1, r->section);
    parse->records[parse->count++] = r->cur;
    r->added++;
}

static char *trim(char *s)
{
    char *end;

    while (*s == ' ' || *s == '\t')
        s++;
    end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r'))
        end--;
    *end = 0;
    return s;
}

static int read_number(const char *text, double min, double max, double *out)
{
    char *end;
    double v;

    if (*text == 0)
        return 0;
    v = strtod(text, &end);
    if (*end != 0 || !isfinite(v) || v < min || v > max)
        return 0;
    *out = v;
    return 1;
}

/* The title is plain text for the player: printable ASCII only. */
static int title_ok(const char *text)
{
    size_t i, n = strlen(text);

    if (n == 0 || n >= VEHICLE_RECORD_TITLE_SIZE)
        return 0;
    for (i = 0; i < n; i++)
        if ((unsigned char)text[i] < 32 || (unsigned char)text[i] > 126)
            return 0;
    return 1;
}

/* The words after "expected" for the value of a key. */
static void expected_value(const Key *key, char *out, size_t size)
{
    switch (key->type) {
    case KEY_FLOAT:
    case KEY_INT:
    case KEY_BOOL:
        message_range(out, size, key->min, key->max, key->type != KEY_FLOAT);
        break;
    case KEY_VEC3:
        message_vec3(out, size, key->min, key->max);
        break;
    case KEY_NAME:
        snprintf(out, size, "%s", MESSAGE_EXPECT_FILE);
        break;
    case KEY_SHOP:
        snprintf(out, size, "%s", MESSAGE_EXPECT_SHOP);
        break;
    case KEY_TITLE:
        message_text(out, size, VEHICLE_RECORD_TITLE_SIZE - 1);
        break;
    case KEY_BASE:
        message_list(out, size, vehicle_base_names, VEHICLE_BASES);
        break;
    }
}

static void set_value(Reader *r, const Key *key, int index, char *value)
{
    char *base = (char *)&r->cur + key->offset;
    char shown[MESSAGE_SHOWN_SIZE];
    double v;

    /* A list loses its commas when it is read. */
    message_shown(shown, value);
    switch (key->type) {
    case KEY_FLOAT:
        if (!read_number(value, key->min, key->max, &v))
            goto bad_value;
        *(float *)base = (float)v;
        break;
    case KEY_INT:
    case KEY_BOOL:
        if (!read_number(value, key->min, key->max, &v) || v != floor(v))
            goto bad_value;
        *(int *)base = (int)v;
        break;
    case KEY_SHOP: {
        /* 0 or 1, or a label of a shop: a to z, digits and the underscore. A label means 1. */
        size_t i, n = strlen(value);

        r->cur.shop_label[0] = 0;
        if (n == 1 && (value[0] == '0' || value[0] == '1')) {
            r->cur.shop = value[0] - '0';
            break;
        }
        if (n == 0 || n >= CONTENT_SHOP_LABEL_SIZE)
            goto bad_value;
        for (i = 0; i < n; i++)
            if (!((value[i] >= 'a' && value[i] <= 'z') || (value[i] >= '0' && value[i] <= '9') || value[i] == '_'))
                goto bad_value;
        strcpy(r->cur.shop_label, value);
        r->cur.shop = 1;
        break;
    }
    case KEY_VEC3: {
        char *part = value;
        int axis;

        for (axis = 0; axis < 3; axis++) {
            char *comma = strchr(part, ',');

            if ((comma == NULL) != (axis == 2))
                goto bad_value;
            if (comma != NULL)
                *comma = 0;
            if (!read_number(trim(part), key->min, key->max, &v))
                goto bad_value;
            ((float *)base)[axis] = (float)v;
            part = comma + 1;
        }
        break;
    }
    case KEY_NAME:
        if (strlen(value) >= VEHICLE_RECORD_NAME_SIZE || !name_ok(value))
            goto bad_value;
        strcpy(base, value);
        break;
    case KEY_TITLE:
        if (!title_ok(value))
            goto bad_value;
        strcpy(base, value);
        break;
    case KEY_BASE: {
        int b;

        for (b = 0; b < VEHICLE_BASES; b++)
            if (equal_no_case(vehicle_base_names[b], value))
                break;
        if (b == VEHICLE_BASES)
            goto bad_value;
        *(int *)base = b;
        break;
    }
    }
    r->seen |= 1ul << index;
    r->cur.tune |= key->tune;
    return;
bad_value: {
    char text[VEHICLE_ISSUE_TEXT_SIZE], expected[128];

    expected_value(key, expected, sizeof expected);
    message_value(text, sizeof text, key->name, shown, expected);
    issue(r->parse, r->key_line, r->section, text);
    r->bad = 1;
}
}

/* The numbers of a value: "1, 2.5, 3". Return the count, or -1 when a part is not a finite number or there are more than "max". */
static int read_list(char *value, double *out, int max)
{
    int n = 0;
    char *part = value;

    for (;;) {
        char *comma = strchr(part, ',');
        char *end;
        char *text;

        if (comma != NULL)
            *comma = 0;
        text = trim(part);
        if (n >= max || *text == 0)
            return -1;
        out[n] = strtod(text, &end);
        if (*end != 0 || !isfinite(out[n]))
            return -1;
        n++;
        if (comma == NULL)
            return n;
        part = comma + 1;
    }
}

static int in_range(double v, double min, double max)
{
    return v >= min && v <= max;
}

static int whole(double v, double max)
{
    return v == floor(v) && v >= 0.0 && v <= max;
}

/* One of the lists of a custom body: how many entries it has and can have, and what an entry looks like. */
typedef struct ShapeList {
    int count, most;
    const char *what;
    const char *expected;
} ShapeList;

static ShapeList shape_list(const VehicleShape *sh, char kind)
{
    const ShapeList particles = {sh->particle_count, VEHICLE_SHAPE_PARTICLES, "particles", "x, y, z from -16 to 16 and a mass from 0.1 to 1000"};
    const ShapeList bonds = {sh->bond_count, VEHICLE_SHAPE_BONDS, "bonds", "two particle numbers"};
    const ShapeList quads = {sh->face_count, VEHICLE_SHAPE_FACES, "faces", "4 particle numbers, armor from 0.1 to 64, window 0 or 1"};
    const ShapeList triangles = {sh->face_count, VEHICLE_SHAPE_FACES, "faces", "3 particle numbers, armor from 0.1 to 64, window 0 or 1"};
    const ShapeList wheels = {sh->wheel_count, VEHICLE_SHAPE_WHEELS, "wheels",
                              "2 particle numbers, place 0 to 1, radius 0.2 to 1, mass 4 to 200, ride -1 to 1"};
    const ShapeList seats = {sh->seat_count, VEHICLE_SHAPE_SEATS, "seats", "three numbers x, y, z from -16 to 16"};

    return kind == 'p' ? particles : kind == 'b' ? bonds : kind == 'f' ? quads : kind == 't' ? triangles : kind == 'w' ? wheels : seats;
}

/* A key of the body of a custom car: a letter and a number. p particle (x, y, z, mass), b bond (a, b), f quad face (4 particles,
 * armor, window), t triangle face (3 particles, armor, window), w wheel (a, b, where on the line, radius, mass, ride) and s seat
 * (x, y, z). The number is the place in the list, and the lists have no gap: the first key is 0. Return 1 when the name is such a
 * key, even when the value is wrong. */
static int read_shape_key(Reader *r, const char *name, char *value, int number)
{
    VehicleShape *sh = &r->cur.shape;
    const char kind = name[0];
    double v[8];
    int n, index, k, ok = 0;
    char *end;
    char text[VEHICLE_ISSUE_TEXT_SIZE], shown[MESSAGE_SHOWN_SIZE];
    ShapeList list;

    if (strchr("pbftws", kind) == NULL || name[1] == 0)
        return 0;
    for (k = 1; name[k] != 0; k++)
        if (name[k] < '0' || name[k] > '9')
            return 0;
    message_shown(shown, value);
    list = shape_list(sh, kind);
    index = k > 4 ? -1 : (int)strtol(name + 1, &end, 10);
    if (index != list.count) {
        snprintf(text, sizeof text, "%s: out of order, expected %c%d", name, kind, list.count);
        goto bad;
    }
    if (list.count >= list.most) {
        snprintf(text, sizeof text, "%s: too many %s (max %d)", name, list.what, list.most);
        goto bad;
    }
    message_value(text, sizeof text, name, shown, list.expected);
    n = read_list(value, v, 8);
    if (n < 0)
        goto bad;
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
    if (ok)
        return 1;
bad:
    issue(r->parse, number, r->section, text);
    r->bad = 1;
    return 1;
}

/* The issue of a key that the reader does not know, with the closest key that it knows. */
static void unknown_key(char *out, size_t size, const char *name)
{
    MessageMatch match;
    int k;

    message_match_start(&match, name);
    for (k = 0; k < KEY_COUNT; k++)
        message_match_add(&match, keys[k].name);
    message_name(out, size, "unknown key", name, &match);
}

/* An issue of the section that is open. The rest of the section is not read. */
static void wrong(Reader *r, int number, const char *text)
{
    issue(r->parse, number, r->section, text);
    r->bad = 1;
}

static void read_line(Reader *r, char *line, int number)
{
    char text[VEHICLE_ISSUE_TEXT_SIZE];
    VehicleParse *parse = r->parse;
    char *s = trim(line), *eq, *name, *value;
    int k;

    if (*s == 0 || *s == ';' || *s == '#')
        return;
    if (*s == '[') {
        size_t n = strlen(s);

        finish(r);
        r->open = 1;
        r->line = number;
        reset_record(r);
        r->section[0] = 0;
        if (s[n - 1] != ']' || n < 3 || n - 2 >= sizeof r->section) {
            r->bad = 1;
            message_invalid(text, sizeof text, "section header", s, MESSAGE_EXPECT_HEADER);
            issue(parse, number, "", text);
            return;
        }
        s[n - 1] = 0;
        s++;
        if (!name_ok(s)) {
            r->bad = 1;
            message_invalid(text, sizeof text, "section name", s, MESSAGE_EXPECT_NAME);
            issue(parse, number, "", text);
            return;
        }
        strcpy(r->section, s);
        return;
    }
    if (!r->open) {
        issue(parse, number, "", "key outside of a section");
        return;
    }
    if (r->bad)
        return;
    eq = strchr(s, '=');
    if (eq == NULL) {
        message_invalid(text, sizeof text, "line", s, MESSAGE_EXPECT_LINE);
        wrong(r, number, text);
        return;
    }
    *eq = 0;
    name = trim(s);
    value = trim(eq + 1);
    for (k = 0; k < KEY_COUNT; k++)
        if (equal_no_case(keys[k].name, name))
            break;
    if (k == KEY_COUNT) {
        if (read_shape_key(r, name, value, number))
            return;
        unknown_key(text, sizeof text, name);
        wrong(r, number, text);
        return;
    }
    if (r->seen & (1ul << k)) {
        message_name(text, sizeof text, "duplicate key", name, NULL);
        wrong(r, number, text);
        return;
    }
    if (parse->client && keys[k].server) {
        /* A client must not use a value of the server group. It checks the value and drops it. */
        double v;

        if (!read_number(value, keys[k].min, keys[k].max, &v)) {
            char expected[128];

            expected_value(&keys[k], expected, sizeof expected);
            message_value(text, sizeof text, keys[k].name, value, expected);
            wrong(r, number, text);
            return;
        }
        r->seen |= 1ul << k;
        return;
    }
    r->key_line = number;
    set_value(r, &keys[k], k, value);
}

int vehicle_records_parse(VehicleParse *parse, const char *text, size_t length)
{
    Reader r;
    size_t pos = 0;
    int number = 0, sections = 0;
    char line[ITEM_LINE_MAX + 2];

    if (parse == NULL || text == NULL || length > ITEM_FILE_MAX_BYTES)
        return -1;
    memset(&r, 0, sizeof r);
    r.parse = parse;
    while (pos < length) {
        size_t start = pos, n;

        while (pos < length && text[pos] != '\n')
            pos++;
        n = pos - start;
        if (pos < length)
            pos++;
        number++;
        if (n > ITEM_LINE_MAX) {
            issue(parse, number, r.section, "line too long");
            r.bad = 1;
            continue;
        }
        memcpy(line, text + start, n);
        line[n] = 0;
        if (strlen(line) != n) {
            issue(parse, number, r.section, "line contains a null byte");
            r.bad = 1;
            continue;
        }
        {
            const char *first = line;

            while (*first == ' ' || *first == '\t')
                first++;
            if (*first == '[' && ++sections > VEHICLE_FILE_MAX_SECTIONS) {
                issue(parse, number, "", "too many sections");
                finish(&r);
                return r.added;
            }
        }
        read_line(&r, line, number);
    }
    finish(&r);
    return r.added;
}

const char *vehicle_records_check(const char *text, size_t length, char *why, size_t why_size)
{
    VehicleRecord *records = (VehicleRecord *)calloc(VEHICLE_FILE_MAX_SECTIONS, sizeof *records);
    VehicleIssue issues[4];
    VehicleParse parse;
    int added;

    if (records == NULL)
        return "out of memory";
    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = VEHICLE_FILE_MAX_SECTIONS;
    parse.issues = issues;
    parse.max_issues = 4;
    added = vehicle_records_parse(&parse, text, length);
    free(records);
    if (added < 0)
        return "file too large";
    if (parse.issue_count > 0) {
        if (why != NULL && why_size > 0)
            message_line(why, why_size, issues[0].line, issues[0].section, issues[0].text);
        return "invalid section";
    }
    if (added == 0)
        return "file has no sections";
    return NULL;
}
