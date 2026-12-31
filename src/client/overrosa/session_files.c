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

const OfferFile *session_file(const Offer *offer, SessionNeed need)
{
    return need.mod == SESSION_RECORDS ? &offer->records : &offer->mods[need.mod].files[need.file];
}

/* A file that the session uses. */
typedef struct Taken {
    const OfferFile *file;
    SessionNeed need;
    int repeat; /* 1: an earlier file has the same hash */
} Taken;

static int taken_compare(const void *a, const void *b)
{
    const Taken *x = *(Taken *const *)a, *y = *(Taken *const *)b;
    int order = strcmp(x->file->sha256, y->file->sha256);

    return order != 0 ? order : (x > y) - (x < y);
}

/* The files of a choice: the records file, and then the files of each taken mod in the order of the offer. A pair loop for the repeats costs the
 * square of the file count, so a list of pointers is sorted by hash. The caller frees the list. Return NULL when the memory fails. */
static Taken *taken_files(const Offer *offer, const SessionChoice *choice, int *count)
{
    size_t room = 1;
    Taken *list, **sorted;
    int m, f, i, n = 0;

    for (m = 0; m < offer->mod_count; m++)
        if (choice->take[m])
            room += (size_t)offer->mods[m].file_count;
    list = malloc(room * sizeof *list);
    sorted = malloc(room * sizeof *sorted);
    if (list == NULL || sorted == NULL) {
        free(list);
        free(sorted);
        return NULL;
    }
    if (offer->records.size > 0) {
        list[n].need.mod = SESSION_RECORDS;
        list[n++].need.file = 0;
    }
    for (m = 0; m < offer->mod_count; m++)
        for (f = 0; choice->take[m] && f < offer->mods[m].file_count; f++) {
            list[n].need.mod = m;
            list[n++].need.file = f;
        }
    for (i = 0; i < n; i++) {
        list[i].file = session_file(offer, list[i].need);
        sorted[i] = &list[i];
    }
    qsort(sorted, (size_t)n, sizeof *sorted, taken_compare);
    for (i = 0; i < n; i++)
        sorted[i]->repeat = i > 0 && strcmp(sorted[i - 1]->file->sha256, sorted[i]->file->sha256) == 0;
    free(sorted);
    *count = n;
    return list;
}

uint64_t session_chosen_bytes(const Offer *offer, const SessionChoice *choice)
{
    int i, count = 0;
    Taken *taken = taken_files(offer, choice, &count);
    uint64_t total = 0;

    for (i = 0; taken != NULL && i < count; i++)
        if (!taken[i].repeat)
            total += taken[i].file->size;
    free(taken);
    return total;
}

int session_missing(const Offer *offer, const SessionChoice *choice, SessionNeed *needs, int max, uint64_t *total_bytes)
{
    int i, count = 0, all = 0;
    uint64_t total = 0;
    Taken *taken;

    if (!session_choice_ok(offer, choice))
        return -1;
    taken = taken_files(offer, choice, &all);
    if (taken == NULL)
        return -1;
    for (i = 0; i < all; i++) {
        const OfferFile *file = taken[i].file;

        if (taken[i].repeat || cache_verify(file->sha256, file->size))
            continue;
        if (count < max && needs != NULL)
            needs[count] = taken[i].need;
        count++;
        total += file->size;
    }
    free(taken);
    if (total_bytes != NULL)
        *total_bytes = total;
    return count;
}

/* The names of the mods of the session. */
static struct {
    char id[64], name[65];
} names[OFFER_MAX_MODS];
static int name_count;

const char *session_mod_name(const char *id)
{
    int i;

    for (i = 0; i < name_count; i++)
        if (strcmp(names[i].id, id) == 0)
            return names[i].name;
    return NULL;
}

int session_activate(const Offer *offer, const SessionChoice *choice)
{
    int m, f, i, count = 0, good, active = 0;
    Taken *taken;

    if (!session_choice_ok(offer, choice))
        return -1;
    taken = taken_files(offer, choice, &count);
    good = taken != NULL;
    /* Every file is checked again before the game can use it: another program can change the cache. */
    for (i = 0; good && i < count; i++)
        good = cache_verify(taken[i].file->sha256, taken[i].file->size);
    free(taken);
    if (!good)
        return -1;
    asset_core_session_begin();
    if (offer->records.size > 0 && !asset_core_session_records(offer->records.sha256)) {
        asset_core_session_end();
        return -1;
    }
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
        for (name_count = 0; name_count < m; name_count++) {
            memcpy(names[name_count].id, offer->mods[name_count].id, sizeof names[0].id);
            memcpy(names[name_count].name, offer->mods[name_count].name, sizeof names[0].name);
        }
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
    name_count = 0;
    asset_core_session_end();
}

void session_trim_cache(const Offer *offer, const SessionChoice *choice)
{
    int i, count = 0;
    Taken *taken = taken_files(offer, choice, &count);
    const char **protect = malloc(sizeof *protect * (size_t)(count + 1));

    if (taken != NULL && protect != NULL) {
        for (i = 0; i < count; i++)
            protect[i] = taken[i].file->sha256;
        cache_trim(protect, count);
    }
    free((void *)protect);
    free(taken);
}
