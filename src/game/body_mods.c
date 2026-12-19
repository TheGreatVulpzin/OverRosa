/* The body of the humans that the mods choose: the first record of content/*.ini with type=body.
 *
 * The first version has one body for the whole server (docs/modular.md, S5d). The server and the client read the same files in the same order,
 * so both pick the same record and both set the same hit radii. A record never gives a file or code: only a name and numbers with limits. */
#include "body_mods.h"

#include <stdio.h>
#include <string.h>

#include "collide.h"
#include "media_check.h"
#include "content_file.h"
#include "vehicle_mods.h"

#define SOURCES_MAX 128

static BodyCatalog catalog;

static int read_file(void *context, const char *file, char *buffer, size_t size)
{
    FILE *f = fopen(file, "rb");
    size_t n;

    (void)context;
    if (f == NULL)
        return -1;
    n = fread(buffer, 1, size + 1, f);
    fclose(f);
    return n > size ? -1 : (int)n;
}

/* hit_mode=model on a server: read the chunk HITS of model/<model>_0.csm in the folder of the mod that has the record. The path of the record is
 * <folder>/content/<file>.ini, so the model is <folder>/model/<model>_0.csm. A file that does not pass the checks gives no radii. */
static void read_model_hits(const BodyCatalogEntry *entry, const ItemSource *sources, int count)
{
    static uint8_t bytes[MEDIA_CSM2_MAX_FILE];
    char path[512], *cut = NULL, *at;
    float radii[15];
    FILE *f;
    size_t n;
    int s;

    for (s = 0; s < count; s++)
        if (sources[s].content && !strcmp(sources[s].mod, entry->mod)) {
            snprintf(path, sizeof path, "%s", sources[s].file);
            for (at = path; (at = strstr(at, CONTENT_FOLDER "/")) != NULL; at++)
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
    static ItemSource sources[SOURCES_MAX];
    const int count = vehicle_mods_sources(sources, SOURCES_MAX);
    const BodyRecord *record;
    int bone;

    human_hit_radii_reset();
    body_catalog_build(&catalog, sources, count, read_file, NULL);
    record = body_mods_record();
    if (record != NULL && record->hit_mode == BODY_HIT_MANUAL)
        for (bone = 0; bone < BODY_BONES; bone++)
            if (record->hit[bone] > 0.0f)
                human_hit_radius_set(bone, record->hit[bone]);
    if (server && record != NULL && record->hit_mode == BODY_HIT_MODEL)
        read_model_hits(body_catalog_first(&catalog), sources, count);
    return catalog.count;
}

const BodyCatalog *body_mods_catalog(void)
{
    return &catalog;
}

const BodyRecord *body_mods_record(void)
{
    const BodyCatalogEntry *entry = body_catalog_first(&catalog);

    return entry != NULL ? &entry->record : NULL;
}

unsigned body_mods_default_parts(int entity, int number)
{
    const BodyCatalogEntry *entry = body_catalog_find(&catalog, entity, number);

    return entry != NULL ? ~entry->record.unworn & (((unsigned)1 << CONTENT_SKIN_PARTS) - 1u) : 0;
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
