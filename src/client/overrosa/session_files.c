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

/* A taken file, in the order of the offer. */
typedef struct Taken {
    const char *sha256;
    unsigned index;
} Taken;

static int taken_compare(const void *a, const void *b)
{
    const Taken *x = a, *y = b;
    int order = strcmp(x->sha256, y->sha256);

    return order != 0 ? order : (x->index > y->index) - (x->index < y->index);
}

/* Mark each taken file that an earlier taken file repeats (same hash). A pair loop costs the square of the file count,
 * so the files are sorted by hash. "repeat" has one byte for each taken file, in the order of the offer. Return 0 when
 * the memory fails. */
static int mark_repeats(const Offer *offer, const SessionChoice *choice, unsigned char *repeat, unsigned count)
{
    Taken *taken = malloc((count > 0 ? count : 1) * sizeof *taken);
    unsigned n = 0, i;
    int m, f;

    if (taken == NULL)
        return 0;
    for (m = 0; m < offer->mod_count; m++)
        if (choice->take[m])
            for (f = 0; f < offer->mods[m].file_count; f++, n++) {
                taken[n].sha256 = offer->mods[m].files[f].sha256;
                taken[n].index = n;
            }
    qsort(taken, n, sizeof *taken, taken_compare);
    for (i = 0; i < n; i++)
        repeat[taken[i].index] = i > 0 && strcmp(taken[i - 1].sha256, taken[i].sha256) == 0;
    free(taken);
    return 1;
}

static unsigned taken_count(const Offer *offer, const SessionChoice *choice)
{
    unsigned count = 0;
    int m;

    for (m = 0; m < offer->mod_count; m++)
        if (choice->take[m])
            count += (unsigned)offer->mods[m].file_count;
    return count;
}

uint64_t session_chosen_bytes(const Offer *offer, const SessionChoice *choice)
{
    unsigned all = taken_count(offer, choice), at = 0;
    unsigned char *repeat = malloc(all > 0 ? all : 1);
    uint64_t total = 0;
    int m, f;

    if (repeat == NULL || !mark_repeats(offer, choice, repeat, all)) {
        free(repeat);
        return 0;
    }
    for (m = 0; m < offer->mod_count; m++)
        if (choice->take[m])
            for (f = 0; f < offer->mods[m].file_count; f++, at++)
                if (!repeat[at])
                    total += offer->mods[m].files[f].size;
    free(repeat);
    return total;
}

int session_missing(const Offer *offer, const SessionChoice *choice, SessionNeed *needs, int max, uint64_t *total_bytes)
{
    int m, f, count = 0;
    uint64_t total = 0;
    unsigned all, at = 0;
    unsigned char *repeat;

    if (!session_choice_ok(offer, choice))
        return -1;
    all = taken_count(offer, choice);
    repeat = malloc(all > 0 ? all : 1);
    if (repeat == NULL || !mark_repeats(offer, choice, repeat, all)) {
        free(repeat);
        return -1;
    }
    for (m = 0; m < offer->mod_count; m++) {
        if (!choice->take[m])
            continue;
        for (f = 0; f < offer->mods[m].file_count; f++, at++) {
            const OfferFile *file = &offer->mods[m].files[f];

            if (repeat[at] || cache_verify(file->sha256, file->size))
                continue;
            if (count < max && needs != NULL) {
                needs[count].mod = m;
                needs[count].file = f;
            }
            count++;
            total += file->size;
        }
    }
    free(repeat);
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
