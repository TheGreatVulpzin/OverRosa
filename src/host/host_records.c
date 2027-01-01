/* The records file of a host. See host_records.h. */
#include "host_records.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sha256.h"

static void add(char (*list)[HOST_ISSUE_SIZE], int *count, int max, const char *text)
{
    if (*count < max)
        snprintf(list[(*count)++], HOST_ISSUE_SIZE, "%s", text);
}

/* A ModReadFn. "context" is the HostFs. */
static int read_file(void *context, const char *file, char *buffer, size_t size)
{
    const HostFs *fs = context;
    size_t got = 0;
    unsigned char *data = fs->read_file(fs->context, file, size, &got);

    if (data == NULL)
        return -1;
    if (got > size) {
        free(data);
        return -1;
    }
    memcpy(buffer, data, got);
    free(data);
    return (int)got;
}

static int set_source(ModSource *source, const HostCatalog *catalog, const HostMod *mod, const char *path)
{
    const int length = snprintf(source->file, sizeof source->file, "%s/%s/%s", catalog->root, mod->folder, path);

    snprintf(source->mod, sizeof source->mod, "%s", mod->id);
    return length > 0 && (size_t)length < sizeof source->file;
}

void host_records_build(HostCatalog *catalog, const HostFs *fs, const HostChoices *choices)
{
    ModBuildInput input = {0};
    ModSource *mods, *sources;
    ModBuild *build = NULL;
    int m, f, i, count = 0, failed;

    for (m = 0; m < catalog->mod_count; m++)
        count += catalog->mods[m].source_count + catalog->mods[m].map_count;
    /* With no record the build still says which values of the owner are wrong. */
    if (count == 0 && choices->mod_option_count == 0)
        return;
    mods = calloc((size_t)catalog->mod_count + 1, sizeof *mods);
    sources = calloc((size_t)count + 1, sizeof *sources);
    failed = mods == NULL || sources == NULL;
    for (m = 0; !failed && m < catalog->mod_count; m++) {
        const HostMod *mod = &catalog->mods[m];

        /* host_catalog.c checks the length of these paths. */
        failed |= !set_source(&mods[input.mod_count++], catalog, mod, "mod.ini");
        for (f = 0; !failed && f < mod->source_count; f++)
            failed |= !set_source(&sources[input.source_count++], catalog, mod, mod->sources[f]);
        for (f = 0; !failed && f < mod->map_count; f++) {
            ModSource *source = &sources[input.source_count++];

            failed |= !set_source(source, catalog, mod, mod->maps[f].path);
            source->text = mod->maps[f].text;
            source->length = mod->maps[f].length;
        }
    }
    if (!failed) {
        input.mods = mods;
        input.sources = sources;
        input.options = choices->mod_options;
        input.option_count = choices->mod_option_count;
        input.keep_libraries = choices->keep_libraries;
        input.read = read_file;
        input.context = (void *)fs;
        build = mod_build(&input);
    }
    free(mods);
    free(sources);
    if (build == NULL) {
        add(catalog->issues, &catalog->issue_count, HOST_MAX_ISSUES, "records: out of memory");
        return;
    }
    for (i = 0; i < build->issues.count; i++)
        add(catalog->issues, &catalog->issue_count, HOST_MAX_ISSUES, build->issues.items[i]);
    for (i = 0; i < build->warnings.count; i++)
        add(catalog->warnings, &catalog->warning_count, HOST_MAX_WARNINGS, build->warnings.items[i]);
    catalog->records = build;
    if (build->client.length > 0)
        sha256_buffer(build->client.bytes, build->client.length, catalog->records_sha256);
}
