/* overrosa_map: list the places of a map that a mod can name in the key "location" (docs/mod-keys.md). The tool reads the city file and the building
 * files, and it needs no game that runs.
 *
 * Usage: overrosa_map <game folder> [<mod folder>]
 *   <game folder>   the folder with data/city.sbc and data/building
 *   <mod folder>    a mod with a map of its own. Its files win, and the game folder has the other ones
 * Exit code: 0, 1 when a file of the map is bad or missing, 2 for a wrong call. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "map_read.h"
#include "mod_names.h"

enum { FILE_LIMIT = 64 * 1024 * 1024, PATH_SIZE = 600, CELL = 4 };

typedef struct Row {
    const MapFilePlace *place;
    const BuildingRole *role;
    MapFileBuilding *building; /* NULL when the file is bad */
    int from_mod;
} Row;

static const char *game_folder, *mod_folder;

static uint8_t *read_from(const char *folder, const char *relative, size_t *size)
{
    char path[PATH_SIZE];
    FILE *file;
    long length;
    uint8_t *data = NULL;

    if (folder == NULL || snprintf(path, sizeof path, "%s/%s", folder, relative) >= (int)sizeof path)
        return NULL;
    file = fopen(path, "rb");
    if (file == NULL)
        return NULL;
    if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 && length <= FILE_LIMIT && fseek(file, 0, SEEK_SET) == 0) {
        data = malloc((size_t)length);
        if (data != NULL && fread(data, 1, (size_t)length, file) != (size_t)length) {
            free(data);
            data = NULL;
        }
        *size = (size_t)length;
    }
    fclose(file);
    return data;
}

static uint8_t *read_file(const char *relative, size_t *size, int *from_mod)
{
    uint8_t *data = read_from(mod_folder, relative, size);

    *from_mod = data != NULL;
    return data != NULL ? data : read_from(game_folder, relative, size);
}

/* The last part of the path of the mod is its id. */
static const char *mod_id(void)
{
    const char *at, *id = mod_folder;

    for (at = mod_folder; *at != 0; at++)
        if ((*at == '/' || *at == '\\') && at[1] != 0)
            id = at + 1;
    return id;
}

static int by_name(const void *a, const void *b)
{
    const MapFilePlace *x = ((const Row *)a)->place, *y = ((const Row *)b)->place;
    const int order = strcmp(x->name, y->name);

    return order != 0 ? order : x->x != y->x ? (x->x > y->x) - (x->x < y->x) : (x->z > y->z) - (x->z < y->z);
}

static int read_rows(const MapFileCity *city, Row *rows)
{
    int i, k, bad = 0;

    for (i = 0; i < city->count; i++) {
        Row *row = &rows[i];
        const char *problem = "file not found";
        char relative[MAP_FILE_NAME_SIZE + 32];
        size_t size = 0;
        uint8_t *data;

        row->place = &city->buildings[i];
        for (k = 0; k < i && strcmp(rows[k].place->name, row->place->name) != 0; k++)
            ;
        if (k < i) {
            row->building = rows[k].building;
            row->from_mod = rows[k].from_mod;
        } else {
            snprintf(relative, sizeof relative, "data/building/%s.sbb", row->place->name);
            data = read_file(relative, &size, &row->from_mod);
            row->building = malloc(sizeof *row->building);
            if (data != NULL && row->building != NULL)
                problem = map_read_building(data, size, row->building);
            if (problem != NULL) {
                printf("invalid file: %s: %s\n", relative, problem);
                free(row->building);
                row->building = NULL;
                bad++;
            }
            free(data);
        }
        row->role = row->building != NULL && row->building->chunks.role.present ? &row->building->chunks.role : NULL;
    }
    return bad;
}

static void print_row(const MapFileCity *city, const Row *row)
{
    const MapFilePlace *p = row->place;
    const CityRole *placed = city_chunks_role(&city->chunks, (uint32_t)(p - city->buildings));
    const char *label = placed != NULL ? placed->label : row->role != NULL ? row->role->label : "";
    const int team = building_file_team(p->name);
    const int kind = placed != NULL ? placed->kind : row->role != NULL ? row->role->kind : building_file_kind(p->name);
    char name[MOD_REF_SIZE * 2], used_for[32];
    int i;

    snprintf(name, sizeof name, "%s:%s@%d,%d", row->from_mod ? mod_id() : MOD_GAME, p->name, p->x, p->z);
    if (team >= 0)
        snprintf(used_for, sizeof used_for, "base of team %d", team + 1);
    else
        snprintf(used_for, sizeof used_for, "%s", building_kind_word(kind));
    printf("%-38s  %-14s", name, used_for);
    if (row->building != NULL) {
        const MapFileBuilding *b = row->building;
        const int side = p->turns % 2 != 0, size_x = side ? b->size_z : b->size_x, size_z = side ? b->size_x : b->size_z;

        printf("  %5d, %-5d  %3d  %3d x %-3d m, %2d floors", p->x * CELL + size_x * CELL / 2, p->z * CELL + size_z * CELL / 2, p->turns * 90, size_x * CELL,
               size_z * CELL, b->floors);
        if (label[0] != 0)
            printf("  label %s", label);
        for (i = 0; i < MAP_FILE_AREAS; i++)
            if (b->areas[i].size_x > 0 && b->areas[i].size_z > 0)
                printf("  .area%d", i + 1);
        for (i = 0; i < b->chunks.anchor_count; i++)
            printf("  .%s", b->chunks.anchors[i].name);
    }
    printf("\n");
}

int main(int argc, char **argv)
{
    static const char *const spawn_words[] = {"player", "vehicle", "item"};
    MapFileCity *city = calloc(1, sizeof *city);
    Row *rows;
    const char *problem = "file not found";
    size_t size = 0;
    uint8_t *data;
    int i, k, bad, from_mod;

    if (argc < 2 || argc > 3 || city == NULL) {
        fprintf(stderr, "Usage: overrosa_map <game folder> [<mod folder>]\n");
        free(city);
        return 2;
    }
    game_folder = argv[1];
    mod_folder = argc == 3 ? argv[2] : NULL;
    data = read_file("data/city.sbc", &size, &from_mod);
    if (data != NULL)
        problem = map_read_city(data, size, city);
    free(data);
    rows = calloc((size_t)city->count + 1, sizeof *rows);
    if (problem != NULL || rows == NULL) {
        printf("invalid file: data/city.sbc: %s\n", problem != NULL ? problem : "out of memory");
        free(rows);
        free(city);
        return 1;
    }
    bad = read_rows(city, rows);
    qsort(rows, (size_t)city->count, sizeof *rows, by_name);
    printf("%d buildings. The columns: the name for the key \"location\", what the game uses it for, the middle (x, z), the heading, the size with this heading,\nthe label, the parts.\n\n", city->count);
    for (i = 0; i < city->count; i++)
        print_row(city, &rows[i]);
    if (city->chunks.spawn_count > 0)
        printf("\n%d spawn points.\n\n", city->chunks.spawn_count);
    for (i = 0; i < city->chunks.spawn_count; i++) {
        const CitySpawn *s = &city->chunks.spawns[i];

        printf("%-38s  %-14s  %5d, %-5d\n", s->name, spawn_words[s->kind], (int)s->pos[0], (int)s->pos[2]);
    }
    for (i = 0; i < city->count; i++) {
        for (k = 0; k < i && rows[k].building != rows[i].building; k++)
            ;
        if (k == i)
            free(rows[i].building);
    }
    free(rows);
    free(city);
    return bad > 0;
}
