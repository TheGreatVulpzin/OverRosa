/* overrosa_pack: check a folder of mods before a server offers it. The tool runs the host scan with the full
 * check of every file (the rules that the client uses to load a model, a sound or a picture), so a mod that
 * passes here is a mod that the host offers and the client accepts. The host leaves a whole mod out when one
 * file is bad. This tool also checks each file on its own, so it lists every bad file in one run.
 *
 * Usage: overrosa_pack <folder with the mod folders> [--files]
 *   --files   also list each file with its size and hash
 * Exit code: 0 when every mod is good, 1 when the scan left something out or a file is bad, 2 for a wrong call
 * or no mod. A map file (.sbc, .sbb, .sbl) gets only the checks of its slot: its structure needs the game itself. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_slots.h"
#include "host_catalog.h"
#include "host_net.h"
#include "host_refs.h"
#include "offer.h"

enum { FILE_LIMIT = 64 * 1024 * 1024, PATH_MAX_TEXT = 512 };

typedef struct Walk {
    char folder[PATH_MAX_TEXT];
    char relative[PATH_MAX_TEXT];
    int depth;
    int files;
    int bad;
} Walk;

static void walk_folder(Walk *walk);

typedef struct Entry {
    char name[128];
    int is_folder;
} Entry;

typedef struct EntryList {
    Entry *items;
    int count;
    int capacity;
} EntryList;

static void collect(void *user, const char *name, int is_folder)
{
    EntryList *list = user;

    if (list->count == list->capacity) {
        int capacity = list->capacity == 0 ? 32 : list->capacity * 2;
        Entry *items = realloc(list->items, (size_t)capacity * sizeof *items);

        if (items == NULL)
            return;
        list->items = items;
        list->capacity = capacity;
    }
    if (strlen(name) >= sizeof list->items[0].name)
        return;
    snprintf(list->items[list->count].name, sizeof list->items[0].name, "%s", name);
    list->items[list->count].is_folder = is_folder;
    list->count++;
}

/* Check each file under walk->folder that names a slot. Deep folders and the manifest are the job of the scan. */
static void walk_folder(Walk *walk)
{
    EntryList list = {NULL, 0, 0};
    int i;

    host_net_fs.list(host_net_fs.context, walk->folder, collect, &list);
    for (i = 0; i < list.count; i++) {
        Walk next = *walk;
        const Entry *entry = &list.items[i];
        size_t length = strlen(walk->folder);

        if (length + 1 + strlen(entry->name) >= sizeof next.folder)
            continue;
        snprintf(next.folder, sizeof next.folder, "%s/%s", walk->folder, entry->name);
        if (walk->relative[0] == 0)
            snprintf(next.relative, sizeof next.relative, "%s", entry->name);
        else
            snprintf(next.relative, sizeof next.relative, "%s/%s", walk->relative, entry->name);
        if (entry->is_folder) {
            if (walk->depth < HOST_MAX_DEPTH) {
                next.depth = walk->depth + 1;
                next.files = 0;
                next.bad = 0;
                walk_folder(&next);
                walk->files += next.files;
                walk->bad += next.bad;
            }
        } else if (asset_slot_of_path(next.relative) != NULL) {
            size_t size = 0;
            unsigned char *data = host_net_fs.read_file(host_net_fs.context, next.folder, FILE_LIMIT, &size);
            const char *problem;

            walk->files++;
            if (data == NULL) {
                printf("invalid file: %s: cannot read file, or file too large\n", next.folder);
                walk->bad++;
                continue;
            }
            problem = host_content_ok(next.relative, data, size) ? host_content_problem(next.relative, data, size)
                                                                  : "wrong file type";
            if (problem != NULL) {
                char text[HOST_ISSUE_SIZE + OFFER_PATH_SIZE];

                message_file(text, sizeof text, "", next.folder, problem);
                printf("invalid file: %s\n", text);
                walk->bad++;
            }
            free(data);
        }
    }
    free(list.items);
}

int main(int argc, char **argv)
{
    const char *root = NULL;
    int list_files = 0;
    HostCatalog *catalog;
    OfferLimits limits;
    HostChoices choices = {0};
    EntryList mods = {NULL, 0, 0};
    int bad_files = 0;
    int i;
    int j;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--files") == 0) {
            list_files = 1;
        } else if (root == NULL) {
            root = argv[i];
        } else {
            root = NULL;
            break;
        }
    }
    if (root == NULL || strlen(root) >= 200) {
        fprintf(stderr, "Usage: overrosa_pack <folder with the mod folders> [--files]\n");
        return 2;
    }
    catalog = calloc(1, sizeof *catalog);
    if (catalog == NULL) {
        fprintf(stderr, "Out of memory.\n");
        return 2;
    }
    limits = offer_default_limits();
    /* The tool is for the author. The warnings list each value past its limit. */
    choices.allow_unsafe_limits = 1;
    choices.keep_libraries = 1;
    host_catalog_scan_deep(catalog, &host_net_fs, root, &limits, 1, &choices);
    host_refs_check(catalog);

    host_net_fs.list(host_net_fs.context, root, collect, &mods);
    for (i = 0; i < mods.count; i++) {
        Walk walk;

        if (!mods.items[i].is_folder)
            continue;
        memset(&walk, 0, sizeof walk);
        if (strlen(root) + 1 + strlen(mods.items[i].name) >= sizeof walk.folder)
            continue;
        snprintf(walk.folder, sizeof walk.folder, "%s/%s", root, mods.items[i].name);
        walk_folder(&walk);
        bad_files += walk.bad;
    }
    free(mods.items);

    for (i = 0; i < catalog->mod_count; i++) {
        const HostMod *mod = &catalog->mods[i];

        printf("mod %s: %s %s, %d files, %llu bytes%s\n", mod->folder, mod->name, mod->version, mod->file_count,
               (unsigned long long)mod->bytes, mod->required ? ", required" : "");
        if (list_files)
            for (j = 0; j < mod->file_count; j++)
                printf("    %s %u %s\n", mod->files[j].path, (unsigned)mod->files[j].size, mod->files[j].sha256);
    }
    for (i = 0; i < catalog->issue_count; i++)
        printf("skipped: %s\n", catalog->issues[i]);
    for (i = 0; i < catalog->warning_count; i++)
        printf("warning: %s\n", catalog->warnings[i]);
    for (i = 0; catalog->records != NULL && i < catalog->records->changes.count; i++)
        printf("changed: %s\n", catalog->records->changes.items[i]);
    if (catalog->mod_count == 0 && catalog->issue_count == 0 && bad_files == 0) {
        printf("No mod found in %s.\n", root);
        host_catalog_free(catalog);
        free(catalog);
        return 2;
    }
    printf("%d mods ready, %d skipped, %d invalid files.\n", catalog->mod_count, catalog->issue_count, bad_files);
    i = catalog->issue_count > 0 || bad_files > 0;
    host_catalog_free(catalog);
    free(catalog);
    return i;
}
