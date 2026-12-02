/* The asset layer.
 *
 * The game reads its data from fixed folders. A slot is one such folder with one file extension,
 * for example "data/block" with ".sbl". A mod holds files at the same game paths. For a game path
 * that names a slot, the layer gives the file of the first layer that has it:
 *
 *   1. the session layer: the mods that the server of this session offers. The files are in the
 *      cache, named by their SHA-256 (overrosa/cache/<hash>).
 *   2. the local layer: the mods of the player, folders under overrosa/mods/.
 *   3. the game files.
 *
 * A mod has no other power: the layer does not read paths that name no slot, and a file name must
 * pass sr_name_ok. The files of a mod go through the same readers as the game files.
 *
 * World files (the city, the buildings, the blocks and new material pictures) change the
 * simulation. While a session is on, the local layer gives no world file, so the files that the
 * client uses are the ones that the server offers or the game files.
 */
#include "assets.h"

#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"
#include "sr_os.h"
#include "sr_runtime.h"

/* The material list of the game holds 128 file materials. */
enum { NAME_SIZE = 64, MAX_NAMES = 1024, MAX_LISTS = 8, MAX_MATERIAL_FILES = 128, INI_SIZE = 2048,
       ACTIVE_SIZE = 2048 };

/* How a slot counts for the simulation. */
enum { SLOT_COSMETIC, SLOT_WORLD, SLOT_WORLD_IF_NEW };

typedef struct AssetSlot {
    const char *folder;
    const char *extension;
    /* A slot with a fixed file name holds one file. The others hold any file with the extension. */
    const char *fixed;
    /* The most names that a list of this slot may hold. The tables that the names fill are this size. */
    int max_names;
    int world;
} AssetSlot;

static const AssetSlot slots[] = {
    {"texture", ".png", NULL, MAX_NAMES - 1, SLOT_COSMETIC},
    {"data/texture", ".png", NULL, MAX_MATERIAL_FILES, SLOT_WORLD_IF_NEW},
    {"sound", ".wav", NULL, MAX_NAMES - 1, SLOT_COSMETIC},
    {"model", ".csm", NULL, MAX_NAMES - 1, SLOT_COSMETIC},
    {"data", ".sbc", "city.sbc", 1, SLOT_WORLD},
    {"data/building", ".sbb", NULL, MAX_NAMES - 1, SLOT_WORLD},
    {"data/block", ".sbl", NULL, MAX_NAMES - 1, SLOT_WORLD},
};

typedef struct ManifestEntry {
    char path[ASSET_PATH_SIZE];
    char hash[ASSET_HASH_SIZE + 1];
} ManifestEntry;

typedef struct SessionMod {
    char id[NAME_SIZE];
    ManifestEntry *entries;
    int count;
} SessionMod;

static char mods[ASSET_MAX_MODS][NAME_SIZE];
static int mod_total;
static SessionMod session[ASSET_MAX_MODS];
static int session_total;
static int session_on;
static unsigned generation;

unsigned asset_generation(void)
{
    return generation;
}

/* The slot of a game path, or NULL. The path is a folder, a slash and a file name. */
static const AssetSlot *slot_of_path(const char *path)
{
    const char *slash, *file, *dot;
    size_t i, folder_length;

    if (path == NULL)
        return NULL;
    slash = strrchr(path, '/');
    if (slash == NULL)
        return NULL;
    file = slash + 1;
    folder_length = (size_t)(slash - path);
    dot = strrchr(file, '.');
    if (dot == NULL)
        return NULL;
    for (i = 0; i < sizeof slots / sizeof slots[0]; i++) {
        const AssetSlot *slot = &slots[i];

        if (strlen(slot->folder) != folder_length || strncmp(path, slot->folder, folder_length) != 0)
            continue;
        if (_stricmp(dot, slot->extension) != 0)
            continue;
        if (slot->fixed != NULL ? _stricmp(file, slot->fixed) != 0 : !sr_name_ok(file))
            continue;
        return slot;
    }
    return NULL;
}

int asset_is_world_path(const char *path)
{
    const AssetSlot *slot = slot_of_path(path);
    void *file;

    if (slot == NULL || slot->world == SLOT_COSMETIC)
        return 0;
    if (slot->world == SLOT_WORLD)
        return 1;
    /* A material picture that the game has is cosmetic. A new one adds a material. */
    file = os_fopen(path, "rb");
    if (file == NULL)
        return 1;
    os_fclose(file);
    return 0;
}

static int hash_ok(const char *hash)
{
    int i;

    if (hash == NULL || strlen(hash) != ASSET_HASH_SIZE)
        return 0;
    for (i = 0; i < ASSET_HASH_SIZE; i++)
        if (!((hash[i] >= '0' && hash[i] <= '9') || (hash[i] >= 'a' && hash[i] <= 'f')))
            return 0;
    return 1;
}

static int entry_compare(const void *a, const void *b)
{
    return strcmp(((const ManifestEntry *)a)->path, ((const ManifestEntry *)b)->path);
}

static const ManifestEntry *session_find(const SessionMod *mod, const char *path)
{
    ManifestEntry key;

    if (strlen(path) >= sizeof key.path)
        return NULL;
    strcpy(key.path, path);
    return bsearch(&key, mod->entries, (size_t)mod->count, sizeof key, entry_compare);
}

/* Return 1 when a file opens. */
static int file_exists(const char *path)
{
    void *file = os_fopen(path, "rb");

    if (file == NULL)
        return 0;
    os_fclose(file);
    return 1;
}

/* Copy a path into the result. Return 1 when it fits. */
static int give(char *out, size_t size, const char *path)
{
    int length = snprintf(out, size, "%s", path);

    return length >= 0 && (size_t)length < size;
}

int asset_path(const char *path, char *out, size_t size)
{
    int i;

    if (!give(out, size, path != NULL ? path : ""))
        return -1;
    if (slot_of_path(path) == NULL)
        return 0;
    for (i = session_total - 1; i >= 0; i--) {
        const ManifestEntry *entry = session_find(&session[i], path);
        char cache_path[ASSET_PATH_SIZE];
        int length;

        if (entry == NULL)
            continue;
        length = snprintf(cache_path, sizeof cache_path, "%s/%s", ASSET_CACHE_ROOT, entry->hash);
        if (length < 0 || (size_t)length >= sizeof cache_path || !file_exists(cache_path))
            continue;
        return give(out, size, cache_path) ? 1 : -1;
    }
    if (session_on && asset_is_world_path(path))
        return 0;
    for (i = mod_total - 1; i >= 0; i--) {
        char mod_path[ASSET_PATH_SIZE];
        int length = snprintf(mod_path, sizeof mod_path, "%s/%s/%s", ASSET_MOD_ROOT, mods[i], path);

        if (length < 0 || (size_t)length >= sizeof mod_path || !file_exists(mod_path))
            continue;
        return give(out, size, mod_path) ? 1 : -1;
    }
    return 0;
}

void *asset_open(const char *path)
{
    char chosen[ASSET_PATH_SIZE];

    if (asset_path(path, chosen, sizeof chosen) < 0)
        return NULL;
    return os_fopen(chosen, "rb");
}

/* Add a file name to a list when it has the extension of the slot, is a safe name and the list does
 * not hold it. The names of Windows have no case. Return 1 when the name is added. */
static int append_name(FileListSlot *list, const AssetSlot *slot, const char *name)
{
    const char *dot = strrchr(name, '.');
    int i;

    if (list->count >= slot->max_names)
        return 0;
    if (dot == NULL || _stricmp(dot, slot->extension) != 0 || !sr_name_ok(name))
        return 0;
    for (i = 0; i < list->count; i++)
        if (_stricmp(list->name[i], name) == 0)
            return 0;
    strcpy(list->name[list->count], name);
    list->count++;
    return 1;
}

/* Add the files of one local mod to a list. The new names are sorted. */
static void add_mod_names(FileListSlot *list, const AssetSlot *slot, const char *id)
{
    struct _finddata64i32_t found;
    char pattern[ASSET_PATH_SIZE];
    intptr_t handle, next;
    int first = list->count;
    int length = snprintf(pattern, sizeof pattern, "%s/%s/%s/*%s", ASSET_MOD_ROOT, id, slot->folder, slot->extension);

    if (length < 0 || (size_t)length >= sizeof pattern)
        return;
    handle = os_findfirst64i32(pattern, &found);
    for (next = handle; next != -1 && list->count < slot->max_names; next = os_findnext64i32(handle, &found)) {
        if (!(found.attrib & _A_SUBDIR))
            append_name(list, slot, found.name);
    }
    os_findclose(handle);
    qsort(list->name[first], (size_t)(list->count - first), NAME_SIZE, comparestrings);
}

/* Add the files of one session mod to a list: the entries that sit directly in the folder of the slot. */
static void add_session_names(FileListSlot *list, const AssetSlot *slot, const SessionMod *mod)
{
    size_t folder_length = strlen(slot->folder);
    int first = list->count, i;

    for (i = 0; i < mod->count && list->count < slot->max_names; i++) {
        const char *path = mod->entries[i].path;

        if (strncmp(path, slot->folder, folder_length) != 0 || path[folder_length] != '/' ||
            strchr(path + folder_length + 1, '/') != NULL)
            continue;
        append_name(list, slot, path + folder_length + 1);
    }
    qsort(list->name[first], (size_t)(list->count - first), NAME_SIZE, comparestrings);
}

int asset_list(const char *folder, int list)
{
    FileListSlot *names;
    char pattern[ASSET_PATH_SIZE];
    size_t i;
    int found = 0, length, m;

    if (folder == NULL || list < 0 || list >= MAX_LISTS)
        return -1;
    for (i = 0; i < sizeof slots / sizeof slots[0]; i++)
        if (slots[i].fixed == NULL && strcmp(slots[i].folder, folder) == 0) {
            found = 1;
            break;
        }
    if (!found)
        return -1;
    length = snprintf(pattern, sizeof pattern, "%s/*%s", folder, slots[i].extension);
    if (length < 0 || (size_t)length >= sizeof pattern)
        return -1;
    listfiles(pattern, list, 0);
    names = &sr_data_filelist.list[list];
    if (names->count > slots[i].max_names)
        names->count = slots[i].max_names;
    /* A world slot gets names from the local mods only while no session is on. */
    if (!(session_on && slots[i].world != SLOT_COSMETIC))
        for (m = 0; m < mod_total; m++)
            add_mod_names(names, &slots[i], mods[m]);
    for (m = 0; m < session_total; m++)
        add_session_names(names, &slots[i], &session[m]);
    ((char *)names->name)[names->count * NAME_SIZE] = 0;
    removeflieextentions(list);
    return names->count;
}

/* Cut the spaces at both ends of a text in place. Return the start. */
static char *trim(char *text)
{
    char *end;

    while (*text == ' ' || *text == '\t')
        text++;
    end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n'))
        end--;
    *end = 0;
    return text;
}

/* Read a whole small file into a text. Return the length, or -1 when the file is missing or too long. */
static int read_text(const char *path, char *text, int size)
{
    void *file = os_fopen(path, "rb");
    size_t got;

    if (file == NULL)
        return -1;
    got = os_fread(text, 1, (size_t)size - 1, file);
    os_fclose(file);
    if (got >= (size_t)size - 1)
        return -1;
    text[got] = 0;
    return (int)got;
}

/* A mod is valid when its folder holds a manifest (mod.ini) with an id that is the name of the
 * folder and a min_api from 1 up to ASSET_API, and when it has no scripts folder. */
static int mod_valid(const char *id)
{
    char path[ASSET_PATH_SIZE], text[INI_SIZE];
    struct _finddata64i32_t found;
    int got, id_matches = 0, api = 0, length;
    intptr_t handle;
    char *line, *next;

    if (!sr_name_ok(id))
        return 0;
    length = snprintf(path, sizeof path, "%s/%s/mod.ini", ASSET_MOD_ROOT, id);
    if (length < 0 || (size_t)length >= sizeof path)
        return 0;
    got = read_text(path, text, sizeof text);
    if (got < 0)
        return 0;
    for (line = text; line != NULL; line = next) {
        char *equals, *key, *value;

        next = strchr(line, '\n');
        if (next != NULL)
            *next++ = 0;
        key = trim(line);
        if (*key == 0 || *key == '#' || *key == ';')
            continue;
        equals = strchr(key, '=');
        if (equals == NULL)
            continue;
        *equals = 0;
        value = trim(equals + 1);
        key = trim(key);
        if (strcmp(key, "id") == 0)
            id_matches = strcmp(value, id) == 0;
        else if (strcmp(key, "min_api") == 0) {
            char *end;
            long number = strtol(value, &end, 10);

            api = (*value != 0 && *end == 0 && number >= 1 && number <= 1000) ? (int)number : 0;
        }
    }
    if (!id_matches || api < 1 || api > ASSET_API)
        return 0;
    length = snprintf(path, sizeof path, "%s/%s/scripts", ASSET_MOD_ROOT, id);
    if (length < 0 || (size_t)length >= sizeof path)
        return 0;
    handle = os_findfirst64i32(path, &found);
    if (handle != -1) {
        os_findclose(handle);
        return 0;
    }
    return 1;
}

int asset_mods_set(const char *const *ids, int count)
{
    int i, k;

    generation++;
    mod_total = 0;
    for (i = 0; i < count && mod_total < ASSET_MAX_MODS; i++) {
        if (ids[i] == NULL || !mod_valid(ids[i]))
            continue;
        for (k = 0; k < mod_total; k++)
            if (_stricmp(mods[k], ids[i]) == 0)
                break;
        if (k < mod_total)
            continue;
        strcpy(mods[mod_total++], ids[i]);
    }
    return mod_total;
}

int asset_mods_load(void)
{
    char text[ACTIVE_SIZE];
    const char *ids[ASSET_MAX_MODS];
    int count = 0;
    char *line, *next;

    if (read_text(ASSET_MOD_ROOT "/active.txt", text, sizeof text) < 0)
        return asset_mods_set(ids, 0);
    for (line = text; line != NULL && count < ASSET_MAX_MODS; line = next) {
        char *id;

        next = strchr(line, '\n');
        if (next != NULL)
            *next++ = 0;
        id = trim(line);
        if (*id == 0 || *id == '#' || *id == ';')
            continue;
        ids[count++] = id;
    }
    return asset_mods_set(ids, count);
}

int asset_mod_count(void)
{
    return mod_total;
}

const char *asset_mod_id(int index)
{
    return index >= 0 && index < mod_total ? mods[index] : NULL;
}

static void session_clear(void)
{
    int i;

    for (i = 0; i < session_total; i++)
        os_free(session[i].entries);
    memset(session, 0, sizeof session);
    session_total = 0;
}

void asset_session_begin(void)
{
    generation++;
    session_clear();
    session_on = 1;
}

void asset_session_end(void)
{
    generation++;
    session_clear();
    session_on = 0;
}

int asset_session_active(void)
{
    return session_on;
}

int asset_session_mod_count(void)
{
    return session_total;
}

int asset_session_add(const char *id, const AssetEntry *entries, int count)
{
    SessionMod *mod;
    ManifestEntry *kept;
    int i, k;

    if (!session_on || session_total >= ASSET_MAX_MODS || !sr_name_ok(id) || count < 0 || count > ASSET_MAX_ENTRIES)
        return 0;
    for (k = 0; k < session_total; k++)
        if (_stricmp(session[k].id, id) == 0)
            return 0;
    kept = os_malloc(sizeof *kept * (size_t)(count > 0 ? count : 1));
    if (kept == NULL)
        return 0;
    for (i = 0, k = 0; i < count; i++) {
        if (entries[i].path == NULL || strlen(entries[i].path) >= sizeof kept[k].path || slot_of_path(entries[i].path) == NULL ||
            !hash_ok(entries[i].hash))
            continue;
        strcpy(kept[k].path, entries[i].path);
        strcpy(kept[k].hash, entries[i].hash);
        k++;
    }
    qsort(kept, (size_t)k, sizeof *kept, entry_compare);
    generation++;
    mod = &session[session_total++];
    strcpy(mod->id, id);
    mod->entries = kept;
    mod->count = k;
    return 1;
}

unsigned asset_names_signature(const char *folder)
{
    const FileListSlot *names = &sr_data_filelist.list[MAX_LISTS - 1];
    unsigned hash = 2166136261u;
    int count = asset_list(folder, MAX_LISTS - 1), i;

    if (count < 0)
        return 0;
    for (i = 0; i < count; i++) {
        const unsigned char *name = (const unsigned char *)names->name[i];

        for (; *name; name++)
            hash = (hash ^ *name) * 16777619u;
        hash = (hash ^ 0xffu) * 16777619u;
    }
    return hash ^ (unsigned)count;
}
