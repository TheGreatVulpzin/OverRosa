/* The bodies that the mods add: the records of content/*.ini with type=body (docs/modular.md, S5d).
 *
 * The server and the client read the same files in the same order, so both have the same numbers. The body with default=yes sets the hit radii. A record never gives a file or code: only a name and numbers with limits. */
#include "body_mods.h"

#include <stdio.h>
#include <string.h>

#include "collide.h"
#include "media_check.h"
#include "mod_files.h"

static BodyCatalog catalog;

/* hit_mode=model on a server: read the chunk HITS of model/<model>_0.csm in the folder of the mod that has the record. The path of the record is
 * <folder>/content/<file>.ini, so the model is <folder>/model/<model>_0.csm. A file that does not pass the checks gives no radii. */
static void read_model_hits(const BodyCatalogEntry *entry, const ModSource *sources, int count)
{
    static uint8_t bytes[MEDIA_CSM2_MAX_FILE];
    char path[512], *cut = NULL, *at;
    float radii[15];
    FILE *f;
    size_t n;
    int s;

    for (s = 0; s < count; s++)
        if (!strcmp(sources[s].mod, entry->mod)) {
            snprintf(path, sizeof path, "%s", sources[s].file);
            for (at = path; (at = strstr(at, MOD_FOLDER "/")) != NULL; at++)
                cut = at;
            if (cut == NULL)
                continue;
            snprintf(cut, sizeof path - (size_t)(cut - path), "model/%s_0.csm", entry->record.model);
            f = fopen(path, "rb");
            if (f == NULL)
                continue;
            n = fread(bytes, 1, sizeof bytes, f);
            fclose(f);
            if (n < sizeof bytes && media_csm_hits(bytes, n, radii)) {
                body_mods_set_model_hits(radii);
                return;
            }
        }
}

int body_mods_reload(int server)
{
    const ModSource *sources;
    const int count = mod_files(&sources);
    const BodyRecord *record;
    int bone;

    human_hit_radii_reset();
    body_catalog_build(&catalog, sources, count, mod_file_read, NULL);
    record = body_mods_record();
    if (record != NULL && record->hit_mode == BODY_HIT_MANUAL)
        for (bone = 0; bone < BODY_BONES; bone++)
            if (record->hit[bone] > 0.0f)
                human_hit_radius_set(bone, record->hit[bone]);
    if (server && record != NULL && record->hit_mode == BODY_HIT_MODEL)
        read_model_hits(body_catalog_find(&catalog, BODY_FOR_HUMAN, 0), sources, count);
    return catalog.count;
}

const BodyCatalog *body_mods_catalog(void)
{
    return &catalog;
}

const BodyRecord *body_mods_record(void)
{
    const BodyCatalogEntry *entry = body_catalog_find(&catalog, BODY_FOR_HUMAN, 0);

    return entry != NULL ? &entry->record : NULL;
}

void body_mods_set_model_hits(const float radii[15])
{
    const BodyRecord *record = body_mods_record();
    int bone;

    if (record == NULL || record->hit_mode != BODY_HIT_MODEL || radii == NULL)
        return;
    for (bone = 0; bone < BODY_BONES; bone++)
        human_hit_radius_set(bone, radii[bone]);
}
