/* The asset layer.
 *
 * The game reads its data from fixed folders. A slot is one such folder with one file extension,
 * for example "data/block" with ".sbl". A mod is a folder under overrosa/mods/ that holds files at
 * the same game paths. For a game path that names a slot, the layer gives the file of the last
 * active mod that has it. Without such a file, it gives the game file.
 *
 * A mod has no other power: the layer does not read paths that name no slot, and a file name must
 * pass sr_name_ok. The files of a mod go through the same readers as the game files.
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

typedef struct AssetSlot {
    const char *folder;
    const char *extension;
    /* A slot with a fixed file name holds one file. The others hold any file with the extension. */
    const char *fixed;
    /* The most names that a list of this slot may hold. The tables that the names fill are this size. */
    int max_names;
} AssetSlot;

static const AssetSlot slots[] = {
    {"texture", ".png", NULL, MAX_NAMES - 1},
    {"data/texture", ".png", NULL, MAX_MATERIAL_FILES},
    {"sound", ".wav", NULL, MAX_NAMES - 1},
    {"model", ".csm", NULL, MAX_NAMES - 1},
    {"data", ".sbc", "city.sbc", 1},
    {"data/building", ".sbb", NULL, MAX_NAMES - 1},
    {"data/block", ".sbl", NULL, MAX_NAMES - 1},
};

static char mods[ASSET_MAX_MODS][NAME_SIZE];
static int mod_total;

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

int asset_path(const char *path, char *out, size_t size)
{
    int i, length;

    length = snprintf(out, size, "%s", path != NULL ? path : "");
    if (length < 0 || (size_t)length >= size)
        return -1;
    if (slot_of_path(path) == NULL)
        return 0;
    for (i = mod_total - 1; i >= 0; i--) {
        char mod_path[ASSET_PATH_SIZE];
        void *file;

        length = snprintf(mod_path, sizeof mod_path, "%s/%s/%s", ASSET_MOD_ROOT, mods[i], path);
        if (length < 0 || (size_t)length >= sizeof mod_path)
            continue;
        file = os_fopen(mod_path, "rb");
        if (file == NULL)
            continue;
        os_fclose(file);
        length = snprintf(out, size, "%s", mod_path);
        return length < 0 || (size_t)length >= size ? -1 : 1;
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

/* Add the files of one mod to a list. A name that the list holds already is left out (the file
 * names of Windows have no case). The new names are sorted. */
static void add_mod_names(FileListSlot *list, const AssetSlot *slot, const char *id)
{
    struct _finddata64i32_t found;
    char pattern[ASSET_PATH_SIZE];
    intptr_t handle, next;
    int first = list->count, i;
    int length = snprintf(pattern, sizeof pattern, "%s/%s/%s/*%s", ASSET_MOD_ROOT, id, slot->folder, slot->extension);

    if (length < 0 || (size_t)length >= sizeof pattern)
        return;
    handle = os_findfirst64i32(pattern, &found);
    for (next = handle; next != -1 && list->count < slot->max_names; next = os_findnext64i32(handle, &found)) {
        const char *dot = strrchr(found.name, '.');

        if ((found.attrib & _A_SUBDIR) || dot == NULL || _stricmp(dot, slot->extension) != 0 ||
            !sr_name_ok(found.name))
            continue;
        for (i = 0; i < list->count; i++)
            if (_stricmp(list->name[i], found.name) == 0)
                break;
        if (i < list->count)
            continue;
        strcpy(list->name[list->count], found.name);
        list->count++;
    }
    os_findclose(handle);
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
    for (m = 0; m < mod_total; m++)
        add_mod_names(names, &slots[i], mods[m]);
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
