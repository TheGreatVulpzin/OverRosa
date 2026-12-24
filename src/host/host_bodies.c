/* The bodies of the mods of a host. See host_bodies.h. */
#include "host_bodies.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"
#include "host_sources.h"
#include "media_check.h"
#include "mod_message.h"

#ifdef _WIN32
#define host_stricmp _stricmp
#else
#include <strings.h>
#define host_stricmp strcasecmp
#endif

static void note(HostCatalog *catalog, const BodyCatalogEntry *entry, const char *text)
{
    if (catalog->issue_count < HOST_MAX_ISSUES)
        snprintf(catalog->issues[catalog->issue_count++], HOST_ISSUE_SIZE, "%s: [%s] %s", entry->mod, entry->record.name, text);
}

/* Read the number of vertices of each part model/<model>_<n>.csm. Return the number of parts. */
static int read_parts(const BodyCatalogEntry *entry, const HostMod *mod, const HostFs *fs, const char *root, uint32_t vertices[BODY_PARTS])
{
    int part, f;

    for (part = 0; part < BODY_PARTS; part++) {
        char name[OFFER_PATH_SIZE], path[512];
        unsigned char *data;
        const char *problem;
        CsmView view;
        size_t size = 0;

        snprintf(name, sizeof name, "model/%s_%d.csm", entry->record.model, part);
        for (f = 0; f < mod->file_count && host_stricmp(mod->files[f].path, name) != 0; f++)
            ;
        if (f == mod->file_count || snprintf(path, sizeof path, "%s/%s/%s", root, mod->folder, mod->files[f].path) >= (int)sizeof path)
            break;
        data = fs->read_file(fs->context, path, MEDIA_CSM2_MAX_FILE, &size);
        if (data == NULL)
            break;
        problem = media_check_csm(data, size, &view);
        vertices[part] = problem == NULL ? view.verts : 0;
        free(data);
        if (problem != NULL)
            break;
    }
    return part;
}

void host_bodies_build(BodyCatalog *bodies, HostCatalog *catalog, const HostFs *fs, const char *root)
{
    const int count = host_sources_add(catalog, root, CONTENT_FOLDER, 1, NULL, 0, CONTENT_MAX_MODS * CONTENT_MOD_FILES);
    ItemSource *sources = calloc((size_t)count + 1, sizeof *sources);
    int e, m;

    memset(bodies, 0, sizeof *bodies);
    if (sources == NULL)
        return;
    host_sources_add(catalog, root, CONTENT_FOLDER, 1, sources, 0, count);
    body_catalog_build(bodies, sources, count, host_sources_read, (void *)fs);
    free(sources);
    for (e = 0; e < bodies->count; e++) {
        const BodyCatalogEntry *entry = &bodies->entries[e];
        uint32_t vertices[BODY_PARTS] = {0};
        const char *problem;
        int parts;

        for (m = 0; m < catalog->mod_count && strcmp(catalog->mods[m].id, entry->mod) != 0; m++)
            ;
        if (m == catalog->mod_count)
            continue;
        parts = read_parts(entry, &catalog->mods[m], fs, root, vertices);
        if (parts == 0) {
            char expected[MESSAGE_NAME_SIZE], text[MESSAGE_SIZE], line[MESSAGE_SIZE + 8];

            snprintf(expected, sizeof expected, "model/%s_0.csm", entry->record.model);
            message_not_found(text, sizeof text, "model", entry->record.model, NULL, expected);
            snprintf(line, sizeof line, "model: %s", text);
            note(catalog, entry, line);
            continue;
        }
        problem = body_record_fits(&entry->record, vertices, parts);
        if (problem != NULL)
            note(catalog, entry, problem);
    }
}
