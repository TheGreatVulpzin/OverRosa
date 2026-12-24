/* The files of records of the active mods. See mod_files.h. */
#include "mod_files.h"

#include <stdio.h>

int mod_files(const ModSource **sources)
{
    static AssetFileRef refs[MOD_FILES_MAX];
    static ModSource list[MOD_FILES_MAX];
    const int count = asset_core_files(MOD_FOLDER, refs, MOD_FILES_MAX);
    int i;

    for (i = 0; i < count; i++) {
        snprintf(list[i].mod, sizeof list[i].mod, "%s", refs[i].mod);
        snprintf(list[i].file, sizeof list[i].file, "%s", refs[i].file);
    }
    *sources = list;
    return count;
}

int mod_file_read(void *context, const char *file, char *buffer, size_t size)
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

int mod_file_number(int kind, const char *mod, const char *name)
{
    const AssetRegistry *registry = asset_core_registry(kind);

    return name[0] != 0 && registry != NULL ? asset_registry_find(registry, mod, name) : -1;
}
