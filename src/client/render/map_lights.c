/* The lights of the map. See map_lights.h. */
#include "render/map_lights.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "mod_condition.h"
#include "mod_files.h"
#include "mod_records.h"
#include "render/night_sky.h"
#include "vectors.h"

typedef struct LightEntry {
    char mod[MOD_NAME_SIZE];
    LightRecord record;
} LightEntry;

MapLight *map_lights;
int map_light_count;

static ModTable table = {&mod_type_light};
static Condition *conditions; /* one for each record */
static int room;
static unsigned version;

MapLightCell *map_light_cells;
int map_light_cell_count;

/* The condition of a record in this tick. */
typedef struct LightSwitch {
    unsigned char is_known, is_on;
    int age; /* ticks since it changed */
} LightSwitch;

static LightSwitch *switches; /* one for each record */

#define AGE_MOST (1 << 30)
#define CELL_SIZE 32.0f /* a square of the map in m */

static MapLight *new_light(void)
{
    if (map_light_count == room && room < MAP_LIGHTS_MAX) {
        const int wanted = room == 0 ? 64 : room * 2;
        MapLight *more = realloc(map_lights, (size_t)wanted * sizeof *more);

        if (more == NULL)
            return NULL;
        map_lights = more;
        room = wanted;
    }
    if (map_light_count == room)
        return NULL;
    memset(&map_lights[map_light_count], 0, sizeof map_lights[0]);
    return &map_lights[map_light_count++];
}

/* A number from 0 to 1 that looks like chance and is always the same for one place. */
static float chance_of(const vec3 *pos)
{
    uint32_t bits[3], n = 2166136261u;
    int i;

    memcpy(bits, pos, sizeof bits);
    for (i = 0; i < 3; i++) {
        n = (n ^ bits[i]) * 16777619u;
        n ^= n >> 15;
    }
    n *= 2246822519u;
    n ^= n >> 13;
    return (float)(n & 0xffffu) / 65535.0f;
}

/* A direction (right, up, back) at a place with this heading. */
static vec3 beam_of(const float direction[3], float heading)
{
    const float s = sinf(heading), c = cosf(heading);
    vec3 out = {direction[0] * c - direction[2] * s, direction[1], direction[0] * s + direction[2] * c};

    normalizevector(&out, &out);
    return out;
}

static void add_record(const LightEntry *entry, int number)
{
    const LightRecord *r = &entry->record;
    MapPlaceList places = {0}, boxes = {0};
    int i;

    map_places_of(&places, entry->mod, &r->place);
    /* The same names give the same places in the same order, and here the key "position" has not moved them. */
    if (r->inside_only)
        map_places_find(&boxes, entry->mod, r->place.location);
    for (i = 0; i < places.count; i++) {
        MapLight *light;

        /* A prop has lights of its own (light.<name>), which move with it. */
        if (places.items[i].kind == MAP_PLACE_PROP)
            continue;
        light = new_light();
        if (light == NULL)
            break;
        light->record = r;
        light->number = number;
        light->pos = places.items[i].pos;
        light->chance = chance_of(&light->pos);
        light->beam = beam_of(r->light.direction, places.items[i].heading);
        if (i < boxes.count)
            light->box = boxes.items[i];
        if (light->box.kind == MAP_PLACE_CIRCLE) {
            light->box.kind = MAP_PLACE_BOX;
            light->box.width = light->box.depth = light->box.radius * 2.0f;
        }
    }
    map_places_free(&places);
    map_places_free(&boxes);
}

static int cell_of(float at)
{
    return (int)floorf(at / CELL_SIZE);
}

static int by_cell(const void *a, const void *b)
{
    const MapLight *x = a, *y = b;
    const int dz = cell_of(x->pos.z) - cell_of(y->pos.z), dx = cell_of(x->pos.x) - cell_of(y->pos.x);

    return dz != 0 ? dz : dx != 0 ? dx : x->number - y->number;
}

/* The ball around the lights of a cell. */
static void close_cell(MapLightCell *cell)
{
    vec3 low = map_lights[cell->first].pos, top = low;
    int i;

    for (i = 0; i < cell->count; i++) {
        const vec3 *pos = &map_lights[cell->first + i].pos;

        low.x = fminf(low.x, pos->x);
        low.y = fminf(low.y, pos->y);
        low.z = fminf(low.z, pos->z);
        top.x = fmaxf(top.x, pos->x);
        top.y = fmaxf(top.y, pos->y);
        top.z = fmaxf(top.z, pos->z);
    }
    addvectors(&cell->middle, &low, &top);
    scalevector(&cell->middle, &cell->middle, 0.5f);
    for (i = 0; i < cell->count; i++) {
        const MapLight *light = &map_lights[cell->first + i];
        const float reach = fmaxf(light->record->light.range, light->record->light.flare_size);

        cell->radius = fmaxf(cell->radius, vectordistance(&cell->middle, &light->pos) + reach);
    }
}

/* Put the lights of each square of the map side by side, so a frame skips a whole square that is not in the view. */
static void make_cells(void)
{
    int i;

    free(map_light_cells);
    map_light_cells = calloc((size_t)map_light_count + 1, sizeof *map_light_cells);
    map_light_cell_count = 0;
    if (map_light_cells == NULL || map_light_count == 0)
        return;
    qsort(map_lights, (size_t)map_light_count, sizeof map_lights[0], by_cell);
    for (i = 0; i < map_light_count; i++) {
        const vec3 *pos = &map_lights[i].pos, *last = i > 0 ? &map_lights[i - 1].pos : NULL;

        if (last == NULL || cell_of(pos->x) != cell_of(last->x) || cell_of(pos->z) != cell_of(last->z))
            map_light_cells[map_light_cell_count++].first = i;
        map_light_cells[map_light_cell_count - 1].count++;
    }
    for (i = 0; i < map_light_cell_count; i++)
        close_cell(&map_light_cells[i]);
}

static void find_places(void)
{
    int i;

    map_light_count = 0;
    version = map_places_version();
    for (i = 0; i < table.count; i++) {
        const LightEntry *entry = (const LightEntry *)table.entries + i;

        if (entry->mod[0] != 0)
            add_record(entry, i);
    }
    make_cells();
}

void map_lights_reload(void)
{
    static char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    size_t length;
    const char *text = mod_files_records(&length);
    int i;

    free(table.entries);
    free(conditions);
    free(switches);
    map_light_count = map_light_cell_count = 0;
    table.entries = NULL;
    table.room = 0;
    table.grows = 1;
    table.entry_size = sizeof(LightEntry);
    table.record_at = offsetof(LightEntry, record);
    table.issues = issues;
    mod_table_read(&table, text, length);
    conditions = calloc((size_t)table.count + 1, sizeof *conditions);
    switches = calloc((size_t)table.count + 1, sizeof *switches);
    for (i = 0; conditions != NULL && i < table.count; i++)
        condition_read(((const LightEntry *)table.entries)[i].record.light.condition, &conditions[i], NULL, 0);
    find_places();
}

static int get_value(const void *user, ConditionWho who, ConditionValue value, int number, double *out)
{
    (void)user;
    (void)who;
    (void)number;
    /* The sun on the screen: a server can give a client another hour. */
    if (value == CONDITION_NIGHT) {
        *out = condition_is_night(night_sky_sun()->y);
        return 1;
    }
    return actions_game_value(value, out);
}

void map_lights_tick(void)
{
    int i;

    if (version != map_places_version())
        find_places();
    for (i = 0; conditions != NULL && switches != NULL && i < table.count; i++) {
        LightSwitch *s = &switches[i];
        const unsigned char is_on = (unsigned char)condition_true(&conditions[i], get_value, NULL);

        /* A player who comes in at night finds the lamps on. */
        if (!s->is_known)
            s->age = AGE_MOST;
        else if (s->is_on != is_on)
            s->age = 0;
        else if (s->age < AGE_MOST)
            s->age++;
        s->is_known = 1;
        s->is_on = is_on;
    }
}

int map_light_is_on(const MapLight *light)
{
    const LightSwitch *s;

    if (switches == NULL)
        return 0;
    s = &switches[light->number];
    /* During its delay, the light stays as it was. */
    return (float)s->age < mod_range_at(&light->record->delay, light->chance) ? !s->is_on : s->is_on;
}
