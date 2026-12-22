/* The record files of the mods of a host. See host_sources.h. */
#include "host_sources.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The folder of a path, with no case, when the file is a direct child of it (the rule of asset_core_files). */
static int in_folder(const char *path, const char *folder)
{
    size_t length = strlen(folder), i;

    for (i = 0; i < length; i++) {
        char a = path[i], b = folder[i];

        if (a >= 'A' && a <= 'Z')
            a = (char)(a + 32);
        if (a != b)
            return 0;
    }
    return path[length] == '/' && strchr(path + length + 1, '/') == NULL;
}

int host_sources_read(void *context, const char *file, char *buffer, size_t size)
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

/* The files of one folder of every mod, mod by mod, as the client lists them. The path for the reader function is the
 * path on the disk of the host. */
int host_sources_add(const HostCatalog *catalog, const char *root, const char *folder, int content, ItemSource *sources, int used, int max)
{
    int m, f;

    for (m = 0; m < catalog->mod_count && m < OFFER_MAX_MODS; m++) {
        const HostMod *mod = &catalog->mods[m];

        for (f = 0; f < mod->file_count && used < max; f++) {
            ItemSource *source, none;
            int length;

            if (!in_folder(mod->files[f].path, folder))
                continue;
            source = sources != NULL ? &sources[used] : &none;
            length = snprintf(source->file, sizeof source->file, "%s/%s/%s", root, mod->folder, mod->files[f].path);
            if (length < 0 || (size_t)length >= sizeof source->file)
                continue;
            snprintf(source->mod, sizeof source->mod, "%s", mod->id);
            source->content = content;
            used++;
        }
    }
    return used;
}
