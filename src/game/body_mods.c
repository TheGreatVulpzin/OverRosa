/* The bodies that the mods add: the records of content/*.ini with type=body (docs/modular.md, S5d).
 *
 * The server and the client read the same records file, so both have the same numbers. The body with default=true sets the hit radii. A record never gives a file or code: only a name and numbers with limits. */
#include "body_mods.h"

#include <stdio.h>
#include <string.h>

#include "collide.h"
#include "media_check.h"
#include "mod_files.h"

static BodyCatalog catalog;

/* hit_mode=model on a server: read the chunk HITS of model/<model>_0.csm of the mod that has the record. A file that does not pass the checks gives
 * no radii. */
static void read_model_hits(const BodyCatalogEntry *entry)
{
    static uint8_t bytes[MEDIA_CSM2_MAX_FILE];
    char name[MOD_REF_SIZE], path[ASSET_PATH_SIZE];
    float radii[15];
    FILE *f;
    size_t n;

    snprintf(name, sizeof name, "%s_0", entry->record.model);
    if (asset_core_registry_file(ASSET_KIND_MODEL, mod_file_number(ASSET_KIND_MODEL, entry->mod, name), path, sizeof path) != 1)
        return;
    f = fopen(path, "rb");
    if (f == NULL)
        return;
    n = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    if (n < sizeof bytes && media_csm_hits(bytes, n, radii))
        body_mods_set_model_hits(radii);
}

int body_mods_reload(int server)
{
    size_t length;
    const char *text = mod_files_records(&length);
    const BodyRecord *record;
    int bone, bodies;

    human_hit_radii_reset();
    bodies = body_catalog_build(&catalog, text, length);
    record = body_mods_record();
    if (record != NULL && record->hit_mode == BODY_HIT_MANUAL)
        for (bone = 0; bone < BODY_BONES; bone++)
            if (record->hit[bone] > 0.0f)
                human_hit_radius_set(bone, record->hit[bone]);
    if (server && record != NULL && record->hit_mode == BODY_HIT_MODEL)
        read_model_hits(body_catalog_find(&catalog, BODY_FOR_HUMAN, 0));
    return bodies;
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
