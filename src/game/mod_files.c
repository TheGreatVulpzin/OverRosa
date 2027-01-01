/* The records of the active mods. See mod_files.h. */
#include "mod_files.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "content_limits.h"
#include "map_check.h"
#include "mod_parts.h"

#define OPTIONS_PATH "overrosa/" MOD_OPTIONS_FILE

static ModBuild *build;
static char *session_text;
static size_t session_length;
static unsigned made_for; /* the number of asset_core_generation, and 0 before the first use */

/* A ModReadFn. */
static int read_file(void *context, const char *file, char *buffer, size_t size)
{
    FILE *f = fopen(file, "rb");
    size_t n;
    int more;

    (void)context;
    if (f == NULL)
        return -1;
    n = fread(buffer, 1, size, f);
    more = fgetc(f) != EOF;
    fclose(f);
    return more ? -1 : (int)n;
}

/* The values of the owner for the options of the mods. A file that is not there gives none. */
static int read_options(ModOptionFile *out)
{
    char *text = malloc(MOD_OPTIONS_FILE_MAX_BYTES);
    int length = text != NULL ? read_file(NULL, OPTIONS_PATH, text, MOD_OPTIONS_FILE_MAX_BYTES) : -1, good;

    good = mod_options_read(text, length > 0 ? (size_t)length : 0, out);
    free(text);
    return good;
}

/* The files of content/ and the map files of the local mods. The caller frees the list. Return NULL with no memory. */
static AssetFileRef *local_files(int *count)
{
    static const char *const folders[] = {MOD_FOLDER, "data", "data/building", "data/block"};
    int room = 256, i;

    for (;;) {
        AssetFileRef *refs = malloc((size_t)room * sizeof *refs);

        if (refs == NULL)
            return NULL;
        *count = 0;
        for (i = 0; i < (int)MOD_COUNT(folders) && *count < room; i++)
            *count += asset_core_local_files(folders[i], refs + *count, room - *count);
        if (*count < room)
            return refs;
        free(refs);
        room *= 2;
    }
}

/* The records in a map file, from malloc. A file that cannot be read has none. */
static char *read_map(const char *file, size_t *length)
{
    FILE *f = fopen(file, "rb");
    long size = 0;
    unsigned char *data = NULL;
    char *text;

    if (f != NULL && fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0)
        data = malloc((size_t)size);
    if (data == NULL || fread(data, 1, (size_t)size, f) != (size_t)size)
        size = 0;
    if (f != NULL)
        fclose(f);
    text = map_file_records(file, size > 0 ? data : NULL, (size_t)size, length);
    free(data);
    return text;
}

static ModBuild *build_local(void)
{
    static ModSource mods[ASSET_MAX_MODS];
    ModBuildInput input = {0};
    ModOptionFile options = {0};
    ModSource *sources;
    AssetFileRef *refs;
    ModBuild *made = NULL;
    int i, count = 0;

    refs = local_files(&count);
    sources = calloc((size_t)count + 1, sizeof *sources);
    for (i = 0; i < asset_core_mod_count(); i++) {
        snprintf(mods[i].mod, sizeof mods[i].mod, "%s", asset_core_mod_id(i));
        snprintf(mods[i].file, sizeof mods[i].file, "%s/%s/mod.ini", ASSET_MOD_ROOT, mods[i].mod);
    }
    if (refs != NULL && sources != NULL && read_options(&options)) {
        for (i = 0; i < count; i++) {
            snprintf(sources[i].mod, sizeof sources[i].mod, "%s", refs[i].mod);
            snprintf(sources[i].file, sizeof sources[i].file, "%s", refs[i].file);
            if (map_file_is(refs[i].file))
                sources[i].text = read_map(refs[i].file, &sources[i].length);
        }
        input.mods = mods;
        input.mod_count = asset_core_mod_count();
        input.sources = sources;
        input.source_count = count;
        input.options = options.values;
        input.option_count = options.count;
        input.read = read_file;
        made = mod_build(&input);
        mod_options_free(&options);
    }
    for (i = 0; sources != NULL && i < count; i++)
        free((void *)(uintptr_t)sources[i].text);
    free(refs);
    free(sources);
    return made;
}

static void read_session(void)
{
    char path[ASSET_PATH_SIZE];
    int length;

    if (!asset_core_records_file(path, sizeof path))
        return;
    session_text = malloc(CONTENT_RECORDS_MAX_BYTES);
    if (session_text == NULL)
        return;
    length = read_file(NULL, path, session_text, CONTENT_RECORDS_MAX_BYTES);
    session_length = length > 0 ? (size_t)length : 0;
}

static void update(void)
{
    const unsigned now = asset_core_generation();

    if (made_for == now && now != 0)
        return;
    mod_build_free(build);
    free(session_text);
    build = NULL;
    session_text = NULL;
    session_length = 0;
    if (asset_core_session_active())
        read_session();
    else
        build = build_local();
    made_for = now;
}

const char *mod_files_records(size_t *length)
{
    update();
    *length = build != NULL ? build->server.length : session_length;
    return *length == 0 ? "" : build != NULL ? build->server.bytes : session_text;
}

const ModBuild *mod_files_build(void)
{
    update();
    return build;
}

int mod_file_number(int kind, const char *mod, const char *name)
{
    const AssetRegistry *registry = asset_core_registry(kind);
    char owner[MOD_REF_SIZE], file[MOD_REF_SIZE];

    /* A name with a mod id is a file of that mod. */
    return name[0] != 0 && registry != NULL && mod_ref_split(name, mod, owner, file, sizeof owner) ? asset_registry_find(registry, owner, file) : -1;
}
