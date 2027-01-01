/* The names of the places of a map. See map_place.h. */
#include "map_place.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define FIELD(f) offsetof(ModPlace, f), sizeof(((ModPlace *)0)->f)
#define CELL_MAX 100000 /* the largest number after @ */
#define POSITION_MAX 8192.0

static int read_cell(const char *text, int *out)
{
    double number;

    if (!mod_read_number(text, MOD_UNIT_NONE, -CELL_MAX, CELL_MAX, &number) || number != floor(number))
        return 0;
    *out = (int)number;
    return 1;
}

static int starts_with(const char *text, const char *start)
{
    return strncmp(text, start, strlen(start)) == 0;
}

/* A named point of a building, an area, or the name of a section in the file of the building. */
static int point_ok(const char *text)
{
    return strlen(text) < MOD_NAME_SIZE && mod_name_ok(text) && strchr(text, '.') == NULL;
}

int map_file_place(const char *path, char name[MOD_NAME_SIZE], char location[MOD_REF_SIZE])
{
    static const struct {
        const char *folder, *end, *prefix;
    } kinds[] = {{"data/building/", ".sbb", MAP_BUILDING_PREFIX}, {"data/block/", ".sbl", MAP_BLOCK_PREFIX}};
    size_t i;

    name[0] = location[0] = 0;
    for (i = 0; i < sizeof kinds / sizeof kinds[0]; i++) {
        const char *at = path, *found = NULL;
        size_t length;

        while ((at = strstr(at, kinds[i].folder)) != NULL)
            found = at++;
        if (found == NULL)
            continue;
        found += strlen(kinds[i].folder);
        length = strlen(found);
        if (length <= strlen(kinds[i].end) || length - strlen(kinds[i].end) >= MOD_NAME_SIZE)
            return 0;
        length -= strlen(kinds[i].end);
        memcpy(name, found, length);
        name[length] = 0;
        snprintf(location, MOD_REF_SIZE, "%s%s", kinds[i].prefix, name);
        return point_ok(name);
    }
    return 1;
}

int map_place_next(const char **at, MapPlaceName *place)
{
    char one[MOD_REF_SIZE], second[MOD_REF_SIZE], *sign, *dot;

    if (!mod_list_next(at, one, sizeof one))
        return 0;
    memset(place, 0, sizeof *place);
    sign = strchr(one, '@');
    if (sign != NULL) {
        *sign = 0;
        /* The two numbers have a comma between them, so the second one is the next part of the list. */
        if (!read_cell(sign + 1, &place->x) || !mod_list_next(at, second, sizeof second))
            return -1;
        /* A point of one building comes after the place: bar1@169,82.counter */
        dot = strchr(second, '.');
        if (dot != NULL) {
            *dot = 0;
            snprintf(place->point, sizeof place->point, "%s", dot + 1);
            if (!point_ok(place->point))
                return -1;
        }
        if (!read_cell(second, &place->z))
            return -1;
        place->has_at = 1;
    }
    if (starts_with(one, MAP_BUILDING_PREFIX) || starts_with(one, MAP_BLOCK_PREFIX)) {
        const char *file = strchr(one, '/') + 1;

        place->file = starts_with(one, MAP_BLOCK_PREFIX) ? MAP_FILE_BLOCK : MAP_FILE_BUILDING;
        if (strchr(file, ':') != NULL)
            return -1;
        memmove(one, file, strlen(file) + 1);
    }
    if (!mod_ref_ok(one) || !mod_ref_split(one, "", place->mod, place->name, sizeof place->mod))
        return -1;
    /* A label, a file name and the name of a record have no dot, so what comes after one is a point. */
    dot = strchr(place->name, '.');
    if (dot != NULL) {
        *dot = 0;
        if (place->point[0] != 0 || place->name[0] == 0 || !point_ok(dot + 1))
            return -1;
        snprintf(place->point, sizeof place->point, "%s", dot + 1);
    }
    return 1;
}

int map_location_read_key(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    const char *at = value;
    MapPlaceName place;
    int result, count = 0;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    while ((result = map_place_next(&at, &place)) == 1)
        count++;
    if (result < 0 || count == 0 || strlen(value) >= MAP_LOCATION_SIZE)
        return 0;
    strcpy(field, value);
    return 1;
}

static int read_position(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    ModPosition position = {{0.0f, 0.0f, 0.0f}, 0};
    char one[MOD_REF_SIZE];
    double number;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    while (mod_list_next(&value, one, sizeof one)) {
        if (position.count == 3 || !mod_read_number(one, MOD_UNIT_LENGTH, -POSITION_MAX, POSITION_MAX, &number))
            return 0;
        position.at[position.count++] = (float)number;
    }
    if (position.count < 2)
        return 0;
    if (position.count == 2) {
        position.at[2] = position.at[1];
        position.at[1] = 0.0f;
    }
    memcpy(field, &position, sizeof position);
    return 1;
}

const ModKey mod_part_place[3] = {
    {"location", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(location), .read = map_location_read_key, .flags = MOD_KEY_HOME, .expected = MAP_LOCATION_EXPECTED,
     .help = "A place that the map or a mod already has: a building, a point or an area of it, a location, a spawn point or a prop"},
    {"position", MOD_KEY_CUSTOM, MOD_UNIT_LENGTH, FIELD(position), .read = read_position,
     .expected = "x, z on the ground, or x, y, z", .help = "The place in the world. With a location it starts at the middle of its floor, and it turns with the building"},
    {"heading", MOD_KEY_NUMBER, MOD_UNIT_ANGLE, FIELD(heading), .min = -360, .max = 360,
     .help = "The direction. 0 looks to the smaller z, and 90 to the larger x"},
};

int mod_place_problem(const ModPlace *place, char *why, size_t why_size)
{
    if (place->location[0] != 0 || place->position.count > 0)
        return 0;
    snprintf(why, why_size, "missing key, requires location or position");
    return 1;
}
