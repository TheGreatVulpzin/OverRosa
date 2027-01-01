/* The catalog of a host: the mods in a folder, checked, with the hash of each file. */
#include "host_catalog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_core.h"
#include "asset_slots.h"
#include "building_chunks.h"
#include "host_records.h"
#include "files.h"
#include "host_request.h"
#include "map_check.h"
#include "media_check.h"
#include "mod_package.h"
#include "mod_records.h"
#include "sha256.h"
#include "utf8.h"

#ifdef _WIN32
#define host_stricmp _stricmp
#else
#include <strings.h>
#define host_stricmp strcasecmp
#endif

#define MAX_ENTRIES CONTENT_FOLDER_ENTRIES

/* ---- a list of names that a folder gives ---- */

typedef struct Entry {
    char name[ASSET_NAME_SIZE];
    int is_folder;
} Entry;

typedef struct EntryList {
    Entry *items;
    int count;
    int overflow;
} EntryList;

static void entry_visit(void *user, const char *name, int is_folder)
{
    EntryList *list = user;

    if (list->count >= MAX_ENTRIES) {
        list->overflow = 1;
        return;
    }
    if (strlen(name) >= ASSET_NAME_SIZE) {
        list->overflow = 1;
        return;
    }
    strcpy(list->items[list->count].name, name);
    list->items[list->count].is_folder = is_folder;
    list->count++;
}

static int entry_compare(const void *a, const void *b)
{
    return host_stricmp(((const Entry *)a)->name, ((const Entry *)b)->name);
}

/* Fill a list with the sorted entries of a folder. Return 0 when the memory fails. */
static int entry_list(EntryList *list, const HostFs *fs, const char *folder)
{
    list->count = 0;
    list->overflow = 0;
    list->items = malloc(sizeof(Entry) * MAX_ENTRIES);
    if (list->items == NULL)
        return 0;
    fs->list(fs->context, folder, entry_visit, list);
    qsort(list->items, (size_t)list->count, sizeof(Entry), entry_compare);
    return 1;
}

/* ---- issues ---- */

static void issue(HostCatalog *catalog, const char *format, const char *a, const char *b)
{
    if (catalog->issue_count >= HOST_MAX_ISSUES)
        return;
    snprintf(catalog->issues[catalog->issue_count], HOST_ISSUE_SIZE, format, a, b);
    catalog->issue_count++;
}

static void warning(HostCatalog *catalog, const char *format, const char *a, const char *b)
{
    if (catalog->warning_count < HOST_MAX_WARNINGS)
        snprintf(catalog->warnings[catalog->warning_count++], HOST_ISSUE_SIZE, format, a, b);
}

/* ---- the content of a file ---- */

#define API_RECORDS 4

/* The API that a client must have to read a file: 2 for a map file with chunks (docs/modular.md, S5b), 4 for a file of records, and 1 for each
 * other file. */
static int api_of(const char *path, const unsigned char *data, size_t size)
{
    const AssetSlot *slot = asset_slot_of_path(path);
    uint32_t version;

    if (slot == NULL || size < 4)
        return 1;
    if (host_stricmp(slot->extension, ".ini") == 0)
        return API_RECORDS;
    version = (uint32_t)data[0] | (uint32_t)data[1] << 8 | (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
    return map_file_is(path) && version / MAP_CHUNKS_VERSION == 1 ? 2 : 1;
}

const char *host_content_problem(const char *path, const unsigned char *data, size_t size)
{
    const AssetSlot *slot = asset_slot_of_path(path);

    if (slot == NULL || size == 0)
        return "empty file or unknown file type";
    if (host_stricmp(slot->extension, ".png") == 0)
        return media_check_png(data, size);
    if (host_stricmp(slot->extension, ".dds") == 0)
        return media_check_dds(data, size, NULL);
    if (host_stricmp(slot->extension, ".wav") == 0)
        return media_check_wav(data, size);
    if (host_stricmp(slot->extension, ".ogg") == 0)
        return media_check_ogg(data, size, NULL);
    if (host_stricmp(slot->extension, ".csm") == 0)
        return media_check_csm(data, size, NULL);
    if (host_stricmp(slot->extension, ".ini") == 0)
        return size > MOD_FILE_MAX_BYTES ? "file too large" : NULL;
    if (host_stricmp(slot->extension, ".sbl") == 0)
        return map_check_block(data, size);
    if (host_stricmp(slot->extension, ".sbb") == 0)
        return map_check_building(data, size);
    if (host_stricmp(slot->extension, ".sbc") == 0)
        return map_check_city(data, size);
    return NULL;
}

int host_content_ok(const char *path, const unsigned char *data, size_t size)
{
    static const unsigned char png[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    const AssetSlot *slot = asset_slot_of_path(path);

    if (slot == NULL || size == 0)
        return 0;
    if (host_stricmp(slot->extension, ".png") == 0)
        return size >= sizeof png && memcmp(data, png, sizeof png) == 0;
    if (host_stricmp(slot->extension, ".dds") == 0)
        return size >= 4 && memcmp(data, "DDS ", 4) == 0;
    if (host_stricmp(slot->extension, ".wav") == 0)
        return size >= 12 && memcmp(data, "RIFF", 4) == 0 && memcmp(data + 8, "WAVE", 4) == 0;
    if (host_stricmp(slot->extension, ".ogg") == 0)
        return size >= 4 && memcmp(data, "OggS", 4) == 0;
    if (host_stricmp(slot->extension, ".csm") == 0)
        return size >= 4 && memcmp(data, "CSMo", 4) == 0;
    return 1;
}

int host_text_ok(const char *text)
{
    return utf8_text_ok(text, strlen(text));
}

/* ---- one mod ---- */

typedef struct Scan {
    HostCatalog *catalog;
    const HostFs *fs;
    const OfferLimits *limits;
    HostMod *mod;
    char folder_path[OFFER_PATH_SIZE];
    int capacity;
    int world;
    int broken;
    /* 1: check the whole content of each file (host_content_problem), not only its first bytes. */
    int deep;
} Scan;

/* A model with bones that has no skin shader would stand at its rest pose in the wrong place. */
static int needs_of(const char *path, const unsigned char *data, size_t size)
{
    const AssetSlot *slot = asset_slot_of_path(path);
    CsmView view;

    return slot != NULL && host_stricmp(slot->extension, ".csm") == 0 && media_check_csm(data, size, &view) == NULL && view.have_skin
               ? HOST_FEATURE_SKIN
               : 0;
}

/* Say if a path that names a slot is a file of records. */
static int is_record_file(const char *path)
{
    return host_stricmp(asset_slot_of_path(path)->extension, ".ini") == 0;
}

/* Add a file of records to the list of the mod. Its bytes stay on the server. */
static int source_add(HostMod *mod, const char *relative)
{
    /* The room is a power of two, so the count says when it is full. */
    if ((mod->source_count & (mod->source_count - 1)) == 0) {
        void *grown = realloc(mod->sources, (size_t)(mod->source_count == 0 ? 1 : mod->source_count * 2) * sizeof mod->sources[0]);

        if (grown == NULL)
            return 0;
        mod->sources = grown;
    }
    strcpy(mod->sources[mod->source_count++], relative);
    return 1;
}

/* Keep the records of a map file. Every map file is in the list, because a file with no records takes the place of the one of an earlier mod. */
static int map_add(Scan *scan, const char *relative, const char *full, const unsigned char *data, size_t size)
{
    HostMod *mod = scan->mod;
    HostMapFile *map;

    if (strlen(full) >= MOD_SOURCE_PATH_SIZE) {
        issue(scan->catalog, "%s: %s: path too long", mod->folder, relative);
        return 0;
    }
    if ((mod->map_count & (mod->map_count - 1)) == 0) {
        void *grown = realloc(mod->maps, (size_t)(mod->map_count == 0 ? 1 : mod->map_count * 2) * sizeof mod->maps[0]);

        if (grown == NULL)
            return 0;
        mod->maps = grown;
    }
    map = &mod->maps[mod->map_count];
    map->text = map_file_records(relative, data, size, &map->length);
    if (map->text == NULL)
        return 0;
    strcpy(map->path, relative);
    mod->map_count++;
    if (map->length > 0 && mod->min_api < API_RECORDS)
        mod->min_api = API_RECORDS;
    return 1;
}

static int file_add(Scan *scan, const char *relative, const char *full)
{
    HostMod *mod = scan->mod;
    HostFile *file;
    unsigned char *data;
    size_t size;
    char hash[65];
    int needs, api;

    if (!asset_path_is_slot(relative)) {
        issue(scan->catalog, "%s: %s: not a mod file, ignored", mod->folder, relative);
        return 1;
    }
    if (strlen(relative) >= OFFER_PATH_SIZE) {
        issue(scan->catalog, "%s: %s: path too long", mod->folder, relative);
        return 0;
    }
    if (mod->file_count + mod->source_count >= OFFER_MAX_FILES) {
        issue(scan->catalog, "%s: %s: too many files in the mod", mod->folder, relative);
        return 0;
    }
    data = scan->fs->read_file(scan->fs->context, full, scan->limits->file, &size);
    if (data == NULL) {
        issue(scan->catalog, "%s: %s: cannot read file, or file too large", mod->folder, relative);
        return 0;
    }
    if (!host_content_ok(relative, data, size)) {
        free(data);
        issue(scan->catalog, "%s: %s: wrong file type", mod->folder, relative);
        return 0;
    }
    api = api_of(relative, data, size);
    if (api > mod->min_api)
        mod->min_api = api;
    if (scan->deep) {
        const char *problem = host_content_problem(relative, data, size);

        if (problem != NULL) {
            char text[HOST_ISSUE_SIZE];

            free(data);
            message_file(text, sizeof text, mod->folder, relative, problem);
            issue(scan->catalog, "%s", text, "");
            return 0;
        }
    }
    if (is_record_file(relative)) {
        free(data);
        if (size > MOD_FILE_MAX_BYTES || strlen(full) >= MOD_SOURCE_PATH_SIZE) {
            issue(scan->catalog, size > MOD_FILE_MAX_BYTES ? "%s: %s: file too large" : "%s: %s: path too long", mod->folder, relative);
            return 0;
        }
        scan->world = 1;
        return source_add(mod, relative);
    }
    if (map_file_is(relative) && !map_add(scan, relative, full, data, size)) {
        free(data);
        return 0;
    }
    sha256_buffer(data, size, hash);
    needs = needs_of(relative, data, size);
    free(data);
    if (mod->bytes + size > scan->limits->mod || scan->catalog->bytes + mod->bytes + size > scan->limits->total) {
        issue(scan->catalog, "%s: %s: mod size limit exceeded", mod->folder, relative);
        return 0;
    }
    if (mod->file_count >= scan->capacity) {
        int capacity = scan->capacity == 0 ? 16 : scan->capacity * 2;
        HostFile *grown = realloc(mod->files, sizeof(HostFile) * (size_t)capacity);

        if (grown == NULL)
            return 0;
        mod->files = grown;
        scan->capacity = capacity;
    }
    file = &mod->files[mod->file_count++];
    /* The memory from realloc is not empty: the address list must start at zero. */
    memset(file, 0, sizeof *file);
    strcpy(file->path, relative);
    strcpy(file->sha256, hash);
    file->size = (uint32_t)size;
    file->needs = needs;
    mod->bytes += size;
    if (asset_path_is_world_slot(relative))
        scan->world = 1;
    return 1;
}

static int file_path_compare(const void *a, const void *b)
{
    return host_stricmp((*(const HostFile *const *)a)->path, (*(const HostFile *const *)b)->path);
}

/* The files of a mod for people and for tools. They stay on the server, and no client gets them. */
static int is_mod_document(const char *name)
{
    static const char *const names[] = {"mod.ini", "files.txt", "urls.txt", "CREDITS.txt", "LICENSE.txt", "README.md", "icon.png",
                                        "preview.png"};
    size_t i;

    for (i = 0; i < sizeof names / sizeof names[0]; i++)
        if (host_stricmp(name, names[i]) == 0)
            return 1;
    return 0;
}

/* Walk a folder of the mod. "relative" is the path inside the mod ("" for the mod folder). */
static int walk(Scan *scan, const char *relative, int depth)
{
    EntryList list;
    int i, ok = 1;
    char folder[OFFER_PATH_SIZE];

    if (snprintf(folder, sizeof folder, "%s%s%s", scan->folder_path, relative[0] != 0 ? "/" : "", relative) >=
        (int)sizeof folder)
        return 0;
    if (!entry_list(&list, scan->fs, folder))
        return 0;
    if (list.overflow) {
        issue(scan->catalog, "%s: too many files in a folder, or a file name is too long", scan->mod->folder, "");
        ok = 0;
    }
    for (i = 0; ok && i < list.count; i++) {
        char child[OFFER_PATH_SIZE], full[OFFER_PATH_SIZE];

        if (snprintf(child, sizeof child, "%s%s%s", relative, relative[0] != 0 ? "/" : "", list.items[i].name) >=
                (int)sizeof child ||
            snprintf(full, sizeof full, "%s/%s", scan->folder_path, child) >= (int)sizeof full) {
            ok = 0;
            break;
        }
        if (list.items[i].is_folder) {
            if (depth + 1 >= HOST_MAX_DEPTH) {
                issue(scan->catalog, "%s: %s: folder nested too deep, ignored", scan->mod->folder, child);
                continue;
            }
            ok = walk(scan, child, depth + 1);
        } else if (relative[0] == 0 && is_mod_document(list.items[i].name)) {
            continue;
        } else {
            ok = file_add(scan, child, full);
        }
    }
    free(list.items);
    return ok;
}

#define URLS_FILE_MAX 65536

/* Add one address to a file of the mod. "source" names where the address came from, for the issues.
 * An address that names no file, breaks the rules, or is the fifth of a file is left out with an issue. */
static void append_url(HostCatalog *catalog, HostMod *mod, const char *path, const char *address, const char *source)
{
    HostFile *file = NULL;
    char who[160];
    size_t length;
    int i;

    /* issue() takes two text arguments, so the mod and the source go into one. */
    snprintf(who, sizeof who, "%s: %s", mod->folder, source);
    for (i = 0; i < mod->file_count; i++)
        if (strcmp(mod->files[i].path, path) == 0)
            file = &mod->files[i];
    if (file == NULL) {
        issue(catalog, "%s: file \"%s\" not found", who, path);
        return;
    }
    if (!offer_url_ok(address)) {
        issue(catalog, "%s: invalid URL for %s", who, path);
        return;
    }
    /* A client downloads only from GitHub, so an address on another website is left out (the host gives the file). */
    if (!offer_url_github(address)) {
        issue(catalog, "%s: URL for %s is not on GitHub, ignored", who, path);
        return;
    }
    if (file->url_count >= OFFER_MAX_URLS) {
        issue(catalog, "%s: too many URLs for %s (max 4)", who, path);
        return;
    }
    length = strlen(address);
    file->urls[file->url_count] = malloc(length + 1);
    if (file->urls[file->url_count] != NULL) {
        memcpy(file->urls[file->url_count], address, length + 1);
        file->url_count++;
    }
}

/* Read urls.txt: each line is the path of a file of the mod, a space and an address. A line that does not fit
 * a file, or breaks the rules of an address, or is the fifth address of a file, is left out with an issue. */
static void read_urls(HostCatalog *catalog, const HostFs *fs, HostMod *mod)
{
    char path[OFFER_PATH_SIZE];
    unsigned char *data;
    size_t size = 0, at = 0;

    snprintf(path, sizeof path, "%s/%s/urls.txt", catalog->root, mod->folder);
    data = fs->read_file(fs->context, path, URLS_FILE_MAX, &size);
    if (data == NULL)
        return;
    while (at < size) {
        size_t end = at, length, split;
        char line[OFFER_PATH_SIZE + OFFER_MAX_URL + 2];

        while (end < size && data[end] != '\n')
            end++;
        length = end - at;
        if (length > 0 && data[at + length - 1] == '\r')
            length--;
        if (length > 0 && length < sizeof line) {
            memcpy(line, data + at, length);
            line[length] = 0;
            for (split = 0; line[split] != 0 && line[split] != ' '; split++)
                ;
            if (line[split] == ' ') {
                line[split] = 0;
                append_url(catalog, mod, line, line + split + 1, "urls.txt");
            } else {
                issue(catalog, "%s: urls.txt: line has no URL", mod->folder, "");
            }
        }
        at = end + 1;
    }
    free(data);
}

/* The override of a mod id, or NULL. */
static const HostModOverride *find_override(const HostModOverride *overrides, int count, const char *id)
{
    int i;

    if (overrides == NULL || count <= 0)
        return NULL;
    for (i = 0; i < count; i++)
        if (overrides[i].id != NULL && host_stricmp(overrides[i].id, id) == 0)
            return &overrides[i];
    return NULL;
}

/* The extra addresses of the override of a mod. Each line is "path url", as urls.txt. */
static void apply_url_override(HostCatalog *catalog, HostMod *mod, const HostModOverride *overrides, int count)
{
    const HostModOverride *override = find_override(overrides, count, mod->id);
    int i;

    if (override == NULL || override->urls == NULL)
        return;
    for (i = 0; i < override->url_count; i++) {
        const char *line = override->urls[i];
        char path[OFFER_PATH_SIZE];
        size_t split = 0;

        if (line == NULL)
            continue;
        while (line[split] != 0 && line[split] != ' ')
            split++;
        if (line[split] != ' ' || split == 0 || split >= sizeof path)
            continue;
        memcpy(path, line, split);
        path[split] = 0;
        append_url(catalog, mod, path, line + split + 1, "mod override");
    }
}

/* Read mod.ini and check its values. "text" is changed. Return 1, or 0 with the reason in "why". */
static int manifest_ok(char *text, ModManifest *manifest, const char *folder, char *why, size_t why_size)
{
    if (!mod_manifest_parse(text, manifest)) {
        snprintf(why, why_size, "id, name or version too long (max %d, %d and %d bytes)", (int)sizeof manifest->id - 1,
                 (int)sizeof manifest->name - 1, (int)sizeof manifest->version - 1);
        return 0;
    }
    if (mod_manifest_problem(manifest, folder, why, why_size, NULL) != NULL)
        return 0;
    if (!host_text_ok(manifest->name) || !host_text_ok(manifest->version)) {
        message_value(why, why_size, host_text_ok(manifest->name) ? "version" : "name",
                      host_text_ok(manifest->name) ? manifest->version : manifest->name, "UTF-8 text with no control characters");
        return 0;
    }
    return 1;
}

/* Read mod.ini of a folder into the manifest and the package. Return 1, or 0 with an issue. */
static int read_ini(HostCatalog *catalog, const HostFs *fs, const char *folder, ModManifest *manifest, ModPackage *package)
{
    char path[OFFER_PATH_SIZE], problem[MESSAGE_SIZE];
    unsigned char *data;
    char *text;
    size_t size;
    int good;

    snprintf(path, sizeof path, "%s/%s/mod.ini", catalog->root, folder);
    data = fs->read_file(fs->context, path, MOD_INI_MAX_BYTES, &size);
    if (data == NULL) {
        issue(catalog, "%s: mod.ini not found or too large", folder, "");
        return 0;
    }
    text = malloc(size + 1);
    if (text == NULL) {
        free(data);
        issue(catalog, "%s: mod.ini: out of memory", folder, "");
        return 0;
    }
    memcpy(text, data, size);
    text[size] = 0;
    free(data);
    /* The manifest first: a mod for a newer version may have keys that this build does not know. The package reads the text before the
     * manifest changes it, and it says nothing until the manifest is good. */
    good = mod_package_read(text, size, package);
    if (!manifest_ok(text, manifest, folder, problem, sizeof problem)) {
        issue(catalog, "%s: mod.ini: %s", folder, problem);
        good = 0;
    } else if (!good) {
        issue(catalog, "%s: mod.ini%s", folder, package->wrong);
    } else if (package->note[0] != 0) {
        warning(catalog, "%s: mod.ini%s", folder, package->note);
    }
    free(text);
    return good;
}

static void free_mod(HostMod *mod)
{
    int f, u;

    for (f = 0; f < mod->file_count; f++)
        for (u = 0; u < mod->files[f].url_count; u++)
            free(mod->files[f].urls[u]);
    free(mod->files);
    free(mod->sources);
    for (f = 0; f < mod->map_count; f++)
        free(mod->maps[f].text);
    free(mod->maps);
    free(mod->options);
    memset(mod, 0, sizeof *mod);
}

/* Read the manifest and the files of one folder. Return 1 when the mod joins the catalog. */
static int mod_add(HostCatalog *catalog, const HostFs *fs, const OfferLimits *limits, const char *folder_name, int deep,
                   const HostChoices *choices, ModPackage *package)
{
    Scan scan;
    HostMod *mod = &catalog->mods[catalog->mod_count];
    ModManifest manifest;
    char path[OFFER_PATH_SIZE];
    EntryList root;
    int i, has_scripts = 0;

    memset(mod, 0, sizeof *mod);
    if (!sr_name_ok(folder_name)) {
        issue(catalog, "%s: invalid folder name", folder_name, "");
        return 0;
    }
    if (!read_ini(catalog, fs, folder_name, &manifest, package))
        return 0;
    package->library &= !choices->keep_libraries;
    if (package->unsafe_limits && !choices->allow_unsafe_limits) {
        issue(catalog, "%s: mod.ini: " MOD_UNSAFE_KEY ": requires allow_unsafe_limits=true in the config of the server", folder_name, "");
        return 0;
    }
    snprintf(path, sizeof path, "%s/%s", catalog->root, folder_name);
    if (!entry_list(&root, fs, path))
        return 0;
    for (i = 0; i < root.count; i++)
        if (root.items[i].is_folder && host_stricmp(root.items[i].name, "scripts") == 0)
            has_scripts = 1;
    free(root.items);
    if (has_scripts) {
        issue(catalog, "%s: scripts are not supported yet", folder_name, "");
        return 0;
    }

    memset(&scan, 0, sizeof scan);
    scan.catalog = catalog;
    scan.fs = fs;
    scan.limits = limits;
    scan.deep = deep;
    scan.mod = mod;
    snprintf(scan.folder_path, sizeof scan.folder_path, "%s/%s", catalog->root, folder_name);
    snprintf(mod->folder, sizeof mod->folder, "%s", folder_name);
    snprintf(mod->id, sizeof mod->id, "%s", manifest.id);
    snprintf(mod->name, sizeof mod->name, "%s", manifest.name);
    snprintf(mod->version, sizeof mod->version, "%s", manifest.version);
    mod->required = manifest.has_required ? manifest.required : 0;
    mod->min_api = 1;
    if (!walk(&scan, "", 0)) {
        free_mod(mod);
        return 0;
    }
    {
        /* Sorted, a twin of a path is next to it. A pair loop costs the square of the file count. */
        const HostFile **sorted = malloc((size_t)(mod->file_count > 0 ? mod->file_count : 1) * sizeof *sorted);

        if (sorted == NULL) {
            free_mod(mod);
            return 0;
        }
        for (i = 0; i < mod->file_count; i++)
            sorted[i] = &mod->files[i];
        qsort(sorted, (size_t)mod->file_count, sizeof *sorted, file_path_compare);
        for (i = 1; i < mod->file_count; i++)
            if (host_stricmp(sorted[i - 1]->path, sorted[i]->path) == 0) {
                issue(catalog, "%s: %s: duplicate file (names differ only in case)", folder_name,
                      sorted[i]->path);
                free(sorted);
                free_mod(mod);
                return 0;
            }
        free(sorted);
    }
    mod->sim = scan.world;
    if (mod->file_count + mod->source_count == 0) {
        issue(catalog, "%s: mod has no files", folder_name, "");
        free_mod(mod);
        return 0;
    }
    /* The owner of the server decides the final required mark. */
    {
        const HostModOverride *override = find_override(choices->overrides, choices->override_count, mod->id);

        if (override != NULL && override->required >= 0)
            mod->required = override->required;
    }
    if (mod->sim && !mod->required) {
        issue(catalog, "%s: mod.ini: missing required=true, the mod has files that change the game", folder_name, "");
        free_mod(mod);
        return 0;
    }
    /* The build of the records reads the same values, and it tells about a wrong one (host_records.c). */
    mod_options_apply(package, choices->mod_options, choices->mod_option_count, NULL, NULL);
    if (package->option_count > 0) {
        mod->options = malloc((size_t)package->option_count * sizeof *mod->options);
        if (mod->options == NULL) {
            issue(catalog, "%s: out of memory", folder_name, "");
            free_mod(mod);
            return 0;
        }
        memcpy(mod->options, package->options, (size_t)package->option_count * sizeof *mod->options);
        mod->option_count = package->option_count;
    }
    read_urls(catalog, fs, mod);
    apply_url_override(catalog, mod, choices->overrides, choices->override_count);
    catalog->bytes += mod->bytes;
    catalog->mod_count++;
    return 1;
}

static void tell_order(void *user, int number, const char *text)
{
    HostCatalog *catalog = user;

    issue(catalog, "%s: mod.ini: %s", catalog->mods[number].id, text);
}

/* Put the mods in the order of their needs, and take out the ones whose needs are not there. The order of the catalog is the order of the offer
 * and of the layers, so the server and every client load the mods in this order. */
static void apply_order(HostCatalog *catalog, const ModPackage *packages)
{
    const ModPackage *list[OFFER_MAX_MODS];
    int order[OFFER_MAX_MODS], i, count;
    HostMod *sorted = calloc(OFFER_MAX_MODS, sizeof *sorted);

    for (i = 0; i < catalog->mod_count; i++)
        list[i] = &packages[i];
    count = sorted != NULL ? mod_package_order(list, catalog->mod_count, order, tell_order, catalog) : -1;
    if (count < 0) {
        /* With no order a mod could start before the one that it needs. */
        issue(catalog, "out of memory, no mod was loaded", "", "");
        count = 0;
    }
    for (i = 0; i < catalog->mod_count; i++)
        catalog->unused_libraries += packages[i].library;
    for (i = 0; i < count; i++) {
        catalog->unused_libraries -= packages[order[i]].library;
        sorted[i] = catalog->mods[order[i]];
        memset(&catalog->mods[order[i]], 0, sizeof catalog->mods[0]);
    }
    for (i = 0; i < catalog->mod_count; i++) {
        catalog->bytes -= catalog->mods[i].bytes;
        free_mod(&catalog->mods[i]);
    }
    if (count > 0)
        memcpy(catalog->mods, sorted, (size_t)count * sizeof *sorted);
    catalog->mod_count = count;
    free(sorted);
}

int host_catalog_scan(HostCatalog *catalog, const HostFs *fs, const char *root, const OfferLimits *limits,
                      const HostModOverride *overrides, int override_count)
{
    const HostChoices choices = {overrides, override_count, NULL, 0, 0, 0};

    return host_catalog_scan_deep(catalog, fs, root, limits, 0, &choices);
}

int host_catalog_scan_deep(HostCatalog *catalog, const HostFs *fs, const char *root, const OfferLimits *limits, int deep,
                           const HostChoices *choices)
{
    static const HostChoices nothing = {NULL, 0, NULL, 0, 0, 0};
    const HostModOverride *overrides;
    EntryList list;
    ModPackage *packages;
    int i;

    if (choices == NULL)
        choices = &nothing;
    overrides = choices->overrides;
    memset(catalog, 0, sizeof *catalog);
    if (strlen(root) >= sizeof catalog->root)
        return 0;
    strcpy(catalog->root, root);
    packages = calloc(OFFER_MAX_MODS, sizeof *packages);
    if (packages == NULL || !entry_list(&list, fs, root)) {
        free(packages);
        return 0;
    }
    if (list.overflow)
        issue(catalog, "too many folders in the mods folder, or a folder name is too long", "", "");
    for (i = 0; i < list.count; i++) {
        if (!list.items[i].is_folder)
            continue;
        if (catalog->mod_count >= OFFER_MAX_MODS) {
            issue(catalog, "%s: too many mods, ignored", list.items[i].name, "");
            continue;
        }
        mod_add(catalog, fs, limits, list.items[i].name, deep, choices, &packages[catalog->mod_count]);
    }
    free(list.items);
    /* An override that names no mod is a mistake of the config. */
    if (overrides != NULL)
        for (i = 0; i < choices->override_count; i++) {
            int m, found = 0;

            if (overrides[i].id == NULL)
                continue;
            for (m = 0; m < catalog->mod_count; m++)
                if (host_stricmp(catalog->mods[m].id, overrides[i].id) == 0)
                    found = 1;
            if (!found)
                issue(catalog, "mod override: mod \"%s\" not found", overrides[i].id, "");
        }
    apply_order(catalog, packages);
    free(packages);
    host_records_build(catalog, fs, choices);
    return catalog->mod_count;
}

void host_catalog_world_hash(const HostCatalog *catalog, char out[65])
{
    Sha256 hash;
    uint8_t digest[32];
    int i, j;

    sha256_start(&hash);
    for (i = 0; i < catalog->mod_count; i++) {
        const HostMod *mod = &catalog->mods[i];

        for (j = 0; j < mod->file_count; j++)
            if (asset_path_is_world_slot(mod->files[j].path)) {
                sha256_add(&hash, mod->files[j].path, strlen(mod->files[j].path) + 1);
                sha256_add(&hash, mod->files[j].sha256, 65);
            }
    }
    sha256_add(&hash, catalog->records_sha256, strlen(catalog->records_sha256) + 1);
    sha256_finish(&hash, digest);
    sha256_hex(digest, out);
}

void host_catalog_free(HostCatalog *catalog)
{
    int i;

    for (i = 0; i < catalog->mod_count; i++)
        free_mod(&catalog->mods[i]);
    mod_build_free(catalog->records);
    memset(catalog, 0, sizeof *catalog);
}

const HostFile *host_catalog_find(const HostCatalog *catalog, const char *sha256, const HostMod **mod)
{
    int m, f;

    for (m = 0; m < catalog->mod_count; m++)
        for (f = 0; f < catalog->mods[m].file_count; f++)
            if (strcmp(catalog->mods[m].files[f].sha256, sha256) == 0) {
                if (mod != NULL)
                    *mod = &catalog->mods[m];
                return &catalog->mods[m].files[f];
            }
    return NULL;
}
