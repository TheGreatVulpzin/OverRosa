/* From an offer to the files that the game uses. See session_files.h. */
#include "session_files.h"

#include <stdlib.h>
#include <string.h>

#include "asset_cache.h"
#include "asset_core.h"

SessionChoice session_take_all(const Offer *offer)
{
    SessionChoice choice;
    int i;

    memset(&choice, 0, sizeof choice);
    for (i = 0; i < offer->mod_count && i < OFFER_MAX_MODS; i++)
        choice.take[i] = 1;
    return choice;
}

int session_choice_ok(const Offer *offer, const SessionChoice *choice)
{
    int i;

    if (offer == NULL || choice == NULL || offer->status != OFFER_STATUS_OK)
        return 0;
    for (i = 0; i < offer->mod_count; i++)
        if (offer->mods[i].required && !choice->take[i])
            return 0;
    return 1;
}

/* Say if an earlier taken mod already has a file with this hash. */
static int listed_before(const Offer *offer, const SessionChoice *choice, int mod, int file)
{
    int m, f;

    for (m = 0; m <= mod; m++) {
        if (!choice->take[m])
            continue;
        for (f = 0; f < offer->mods[m].file_count && (m < mod || f < file); f++)
            if (strcmp(offer->mods[m].files[f].sha256, offer->mods[mod].files[file].sha256) == 0)
                return 1;
    }
    return 0;
}

int session_missing(const Offer *offer, const SessionChoice *choice, SessionNeed *needs, int max, uint64_t *total_bytes)
{
    int m, f, count = 0;
    uint64_t total = 0;

    if (!session_choice_ok(offer, choice))
        return -1;
    for (m = 0; m < offer->mod_count; m++) {
        if (!choice->take[m])
            continue;
        for (f = 0; f < offer->mods[m].file_count; f++) {
            const OfferFile *file = &offer->mods[m].files[f];

            if (listed_before(offer, choice, m, f) || cache_verify(file->sha256, file->size))
                continue;
            if (count < max && needs != NULL) {
                needs[count].mod = m;
                needs[count].file = f;
            }
            count++;
            total += file->size;
        }
    }
    if (total_bytes != NULL)
        *total_bytes = total;
    return count;
}

int session_activate(const Offer *offer, const SessionChoice *choice)
{
    int m, f, active = 0;

    if (!session_choice_ok(offer, choice))
        return -1;
    /* Every file is checked again before the game can use it: another program can change the cache. */
    for (m = 0; m < offer->mod_count; m++) {
        if (!choice->take[m])
            continue;
        for (f = 0; f < offer->mods[m].file_count; f++)
            if (!cache_verify(offer->mods[m].files[f].sha256, offer->mods[m].files[f].size))
                return -1;
    }
    asset_core_session_begin();
    {
        AssetRegistryMod order[OFFER_MAX_MODS];

        /* Every mod of the offer counts for the numbers of new assets, also a mod that the player did not
         * take: the host counts the same way. A registry that refuses the offer leaves its kind with no new
         * asset, and the session still starts. */
        for (m = 0; m < offer->mod_count && m < OFFER_MAX_MODS; m++) {
            order[m].id = offer->mods[m].id;
            order[m].paths = offer->mods[m].files;
            order[m].stride = sizeof *offer->mods[m].files;
            order[m].count = offer->mods[m].file_count;
        }
        asset_core_session_order(order, m);
    }
    for (m = 0; m < offer->mod_count; m++) {
        AssetEntry *entries;
        int ok;

        if (!choice->take[m])
            continue;
        entries = malloc(sizeof *entries * (size_t)(offer->mods[m].file_count > 0 ? offer->mods[m].file_count : 1));
        if (entries == NULL) {
            asset_core_session_end();
            return -1;
        }
        for (f = 0; f < offer->mods[m].file_count; f++) {
            entries[f].path = offer->mods[m].files[f].path;
            entries[f].hash = offer->mods[m].files[f].sha256;
        }
        ok = asset_core_session_add(offer->mods[m].id, entries, offer->mods[m].file_count);
        free(entries);
        if (!ok) {
            asset_core_session_end();
            return -1;
        }
        active++;
    }
    return active;
}

void session_leave(void)
{
    asset_core_session_end();
}

void session_trim_cache(const Offer *offer, const SessionChoice *choice)
{
    const char **protect;
    int m, f, count = 0, total = 0;

    for (m = 0; m < offer->mod_count; m++)
        if (choice->take[m])
            total += offer->mods[m].file_count;
    protect = malloc(sizeof *protect * (size_t)(total > 0 ? total : 1));
    if (protect == NULL)
        return;
    for (m = 0; m < offer->mod_count; m++) {
        if (!choice->take[m])
            continue;
        for (f = 0; f < offer->mods[m].file_count; f++)
            protect[count++] = offer->mods[m].files[f].sha256;
    }
    cache_trim(protect, count);
    free(protect);
}
