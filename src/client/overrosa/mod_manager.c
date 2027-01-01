/* The Mod Manager. See mod_manager.h. */
#include "mod_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_core.h"
#include "files.h"
#include "mod_manifest.h"
#include "mod_message.h"

enum { ACTIVE_SIZE = 4096, WALK_DEPTH = 4, WALK_LIMIT = 20000 };

static CacheFs fs;

void mod_manager_init(const CacheFs *disk)
{
    memset(&fs, 0, sizeof fs);
    if (disk != NULL)
        fs = *disk;
}

/* ---- the folders ---- */

typedef struct Names {
    char (*items)[64];
    int count;
    int max;
} Names;

static void add_name(void *user, const char *name)
{
    Names *names = user;

    if (names->count < names->max && strlen(name) < 64)
        strcpy(names->items[names->count++], name);
}

static int list_folders(const char *folder, char (*items)[64], int max)
{
    Names names;

    names.items = items;
    names.count = 0;
    names.max = max;
    if (fs.folders != NULL)
        fs.folders(fs.context, folder, add_name, &names);
    return names.count;
}

typedef struct Walk {
    int files;
    uint64_t bytes;
    int at_root;
} Walk;

static void count_file(void *user, const char *name, uint64_t size, uint64_t last_used)
{
    Walk *walk = user;

    (void)last_used;
    /* The manifest is not a file of the mod. */
    if (walk->at_root && _stricmp(name, "mod.ini") == 0)
        return;
    if (walk->files < WALK_LIMIT) {
        walk->files++;
        walk->bytes += size;
    }
}

/* Count the files of a mod folder and their size, in the folders down to WALK_DEPTH. */
static void walk_folder(const char *folder, int depth, Walk *walk)
{
    static char names[WALK_DEPTH][64][64];
    int count, i;

    walk->at_root = depth == 0;
    if (fs.list != NULL)
        fs.list(fs.context, folder, count_file, walk);
    if (depth + 1 >= WALK_DEPTH)
        return;
    count = list_folders(folder, names[depth], 64);
    for (i = 0; i < count; i++) {
        char child[ASSET_PATH_SIZE];

        if (snprintf(child, sizeof child, "%s/%s", folder, names[depth][i]) < (int)sizeof child)
            walk_folder(child, depth + 1, walk);
    }
}

/* ---- one mod ---- */

static int has_folder(const char *folder, const char *wanted)
{
    char names[64][64];
    int count = list_folders(folder, names, 64), i;

    for (i = 0; i < count; i++)
        if (_stricmp(names[i], wanted) == 0)
            return 1;
    return 0;
}

static void read_mod(const char *id, ModEntry *entry)
{
    static char text[MOD_INI_MAX_BYTES + 1]; /* too large for the stack */
    char path[ASSET_PATH_SIZE];
    unsigned char *data;
    size_t size = 0;
    ModManifest manifest;
    char why[MESSAGE_SIZE];
    int newer = 0;

    memset(entry, 0, sizeof *entry);
    snprintf(entry->id, sizeof entry->id, "%s", id);
    snprintf(entry->name, sizeof entry->name, "%s", id);
    snprintf(path, sizeof path, "%s/%s/mod.ini", ASSET_MOD_ROOT, id);
    data = fs.read != NULL ? fs.read(fs.context, path, MOD_INI_MAX_BYTES, &size) : NULL;
    if (data == NULL) {
        entry->problem = MOD_NO_MANIFEST;
        return;
    }
    memcpy(text, data, size);
    text[size] = 0;
    free(data);
    if (!mod_manifest_parse(text, &manifest) ||
        (mod_manifest_problem(&manifest, id, why, sizeof why, &newer) != NULL && !newer)) {
        entry->problem = MOD_BAD_MANIFEST;
        return;
    }
    if (manifest.name[0] != 0)
        snprintf(entry->name, sizeof entry->name, "%s", manifest.name);
    snprintf(entry->version, sizeof entry->version, "%s", manifest.version);
    entry->library = manifest.library;
    if (newer) {
        entry->problem = MOD_NEWER_API;
        return;
    }
    snprintf(path, sizeof path, "%s/%s", ASSET_MOD_ROOT, id);
    if (has_folder(path, "scripts")) {
        entry->problem = MOD_HAS_SCRIPTS;
        return;
    }
    {
        Walk walk;

        memset(&walk, 0, sizeof walk);
        walk_folder(path, 0, &walk);
        entry->files = walk.files;
        entry->bytes = walk.bytes;
    }
}

/* ---- the list ---- */

static int compare_id(const void *a, const void *b)
{
    return _stricmp(((const ModEntry *)a)->id, ((const ModEntry *)b)->id);
}

/* The ids of active.txt in order. A line that starts with # or ; is a comment. */
static int read_active(char (*ids)[64], int max)
{
    unsigned char *data;
    size_t size = 0, at = 0;
    int count = 0;

    data = fs.read != NULL ? fs.read(fs.context, ASSET_MOD_ROOT "/active.txt", ACTIVE_SIZE, &size) : NULL;
    if (data == NULL)
        return 0;
    while (at < size && count < max) {
        size_t end = at, from, to;

        while (end < size && data[end] != '\n')
            end++;
        from = at;
        to = end;
        while (from < to && (data[from] == ' ' || data[from] == '\t'))
            from++;
        while (to > from && (data[to - 1] == ' ' || data[to - 1] == '\t' || data[to - 1] == '\r'))
            to--;
        if (to > from && data[from] != '#' && data[from] != ';' && to - from < 64) {
            memcpy(ids[count], data + from, to - from);
            ids[count][to - from] = 0;
            count++;
        }
        at = end + 1;
    }
    free(data);
    return count;
}

int mod_manager_scan(ModEntry *mods, int max)
{
    static char folders[MOD_MANAGER_MAX][64], active[ASSET_MAX_MODS * 2][64];
    static ModEntry found[MOD_MANAGER_MAX];
    int folder_count, active_count, total = 0, out = 0, on = 0, i;

    if (mods == NULL || max < 1)
        return 0;
    folder_count = list_folders(ASSET_MOD_ROOT, folders, MOD_MANAGER_MAX);
    for (i = 0; i < folder_count; i++) {
        if (!sr_name_ok(folders[i]))
            continue;
        read_mod(folders[i], &found[total]);
        total += !found[total].library;
    }
    qsort(found, (size_t)total, sizeof found[0], compare_id);
    active_count = read_active(active, ASSET_MAX_MODS * 2);
    /* The mods that are on go first, in the order of active.txt, then the rest by name. */
    for (i = 0; i < active_count && on < ASSET_MAX_MODS && out < max; i++) {
        int f;

        for (f = 0; f < total && _stricmp(found[f].id, active[i]) != 0; f++)
            ;
        if (f == total || found[f].problem != MOD_OK || found[f].active)
            continue;
        found[f].active = 1;
        mods[out++] = found[f];
        on++;
    }
    for (i = 0; i < total && out < max; i++)
        if (!found[i].active)
            mods[out++] = found[i];
    return out;
}

int mod_manager_active_count(const ModEntry *mods, int count)
{
    int i, active = 0;

    for (i = 0; i < count; i++)
        active += mods[i].active != 0;
    return active;
}

int mod_manager_toggle(ModEntry *mods, int count, int index)
{
    ModEntry moved;
    int active = mod_manager_active_count(mods, count), at, i;

    if (index < 0 || index >= count || mods[index].problem != MOD_OK)
        return -1;
    moved = mods[index];
    if (moved.active) {
        /* Off: it goes to the place that the sort by name gives it, after the mods that are on. */
        moved.active = 0;
        for (i = index; i + 1 < count; i++)
            mods[i] = mods[i + 1];
        active--;
        for (at = active; at < count - 1 && compare_id(&mods[at], &moved) < 0; at++)
            ;
        for (i = count - 1; i > at; i--)
            mods[i] = mods[i - 1];
        mods[at] = moved;
        return at;
    }
    if (active >= ASSET_MAX_MODS)
        return -1;
    moved.active = 1;
    for (i = index; i > active; i--)
        mods[i] = mods[i - 1];
    mods[active] = moved;
    return active;
}

int mod_manager_save(const ModEntry *mods, int count)
{
    char text[ACTIVE_SIZE];
    size_t used = 0;
    int i;

    if (fs.write_atomic == NULL)
        return 0;
    used += (size_t)snprintf(text + used, sizeof text - used, "# The mods that are on, in the order of the layers.\n");
    for (i = 0; i < count; i++)
        if (mods[i].active && used + 70 < sizeof text)
            used += (size_t)snprintf(text + used, sizeof text - used, "%s\n", mods[i].id);
    return fs.write_atomic(fs.context, ASSET_MOD_ROOT "/active.txt", text, used);
}

const char *mod_manager_problem_text(ModProblem problem)
{
    switch (problem) {
    case MOD_NO_MANIFEST:
        return "No mod.ini";
    case MOD_BAD_MANIFEST:
        return "Bad mod.ini";
    case MOD_NEWER_API:
        return "Needs a newer client";
    case MOD_HAS_SCRIPTS:
        return "Has scripts";
    default:
        return "";
    }
}
