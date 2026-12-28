/* The statuses of the players. See statuses.h. */
#include "statuses.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "mod_files.h"
#include "sr_runtime.h"

#define PLAYERS 256
/* All the statuses of a human together. The speed of a run is 0.15 meters a tick, so 10 is near BODY_SPEED_LIMIT. */
#define SCALE_LIMIT 10.0f
#define UNSAFE_SCALE_LIMIT 10000.0f
#define TIME_STEP 30u  /* a new time of a status that the player already sees goes out this often */
#define SYNC_STEP 300u /* each time goes out again, because the clock of the player and the ticks of a slow server drift apart */
#define LAST_STEP 60u  /* the same for the last LAST_TICKS of a status, so the player does not see 0 seconds for long */
#define LAST_TICKS 600u
#define TIME_GAP 6     /* a player gets at most one packet for a time in this many ticks, so many statuses leave room for the other packets */
#define RETRY_STEP 60  /* the wait after a packet that did not go out */
#define WARN_STEP 600u

typedef struct Status {
    int number;      /* STATUS_NONE: the slot is free */
    unsigned until;  /* 0: it stays */
    unsigned next_tick;
    int started;     /* 1: the start event came */
    int over;        /* 1: it is gone, and only the end event is left */
} Status;

typedef struct Holder {
    int count;  /* the slots in use */
    int player; /* at the last tick, or -1 */
    int changes;
    Status slots[STATUS_SLOTS];
    StatusScales scales;
} Holder;

/* What a player sees now. */
typedef struct Shown {
    int number;
    unsigned until;
    unsigned sent; /* the tick of the last packet */
} Shown;

static StatusCatalog catalog;
static int *icons; /* for each place of the catalog */
static Holder holders[SR_HUMAN_CAPACITY];
static Status kept[PLAYERS][STATUS_SLOTS]; /* between the death and the next human of the player */
static Shown shown[PLAYERS][STATUS_SLOTS];
static unsigned retry_at[PLAYERS];
static int next_time[PLAYERS]; /* the slot where the search for an old time goes on */
static unsigned warned_at;
static unsigned now; /* ticks since the start of the program */
static int last_round;

/* ---- the records ---- */

int statuses_reload(void)
{
    size_t length;
    const char *text = mod_files_records(&length);
    int i;

    status_catalog_build(&catalog, text, length);
    free(icons);
    icons = malloc((size_t)(catalog.count + 1) * sizeof icons[0]);
    for (i = 0; icons != NULL && i < catalog.count; i++) {
        const StatusCatalogEntry *entry = &catalog.entries[i];

        icons[i] = entry->mod[0] != 0 ? mod_file_number(ASSET_KIND_TEXTURE, entry->mod, entry->record.icon) : -1;
    }
    statuses_clear();
    return catalog.count;
}

void statuses_clear(void)
{
    memset(holders, 0, sizeof holders);
    memset(kept, 0, sizeof kept);
}

int status_find(const char *mod, const char *ref)
{
    return status_catalog_resolve(&catalog, mod, ref);
}

const StatusCatalogEntry *status_entry(int number)
{
    return status_catalog_entry(&catalog, number);
}

int status_icon(int number)
{
    return icons != NULL && status_entry(number) != NULL ? icons[number - 1] : -1;
}

/* ---- the statuses of a human ---- */

static Holder *holder_of(int human)
{
    return (unsigned)human < SR_HUMAN_CAPACITY ? &holders[human] : NULL;
}

static float limited(float scale, float limit)
{
    return scale < limit ? scale : limit;
}

/* Count the slots and what they change. Call it after each change of a slot. */
static void update(Holder *holder)
{
    StatusScales *all = &holder->scales;
    float limit = SCALE_LIMIT;
    int i, k;

    holder->count = holder->changes = 0;
    all->walk = all->run = all->jump = 1.0f;
    for (k = 0; k <= STATUS_PARTS; k++)
        all->damage[k] = 1.0f;
    for (i = 0; i < STATUS_SLOTS; i++) {
        const Status *s = &holder->slots[i];
        const StatusCatalogEntry *entry = status_entry(s->number);
        const StatusRecord *r;

        if (entry == NULL)
            continue;
        holder->count++;
        if (s->over)
            continue;
        r = &entry->record;
        all->walk *= r->walk_scale;
        all->run *= r->run_scale;
        all->jump *= r->jump_scale;
        for (k = 0; k < STATUS_PARTS; k++)
            all->damage[k] *= r->damage_part[k];
        all->damage[STATUS_PARTS] *= r->damage_scale;
        if (entry->unsafe)
            limit = UNSAFE_SCALE_LIMIT;
    }
    all->walk = limited(all->walk, limit);
    all->run = limited(all->run, limit);
    all->jump = limited(all->jump, limit);
    holder->changes = all->walk != 1.0f || all->run != 1.0f || all->jump != 1.0f;
    for (k = 0; k <= STATUS_PARTS; k++)
        holder->changes = holder->changes || all->damage[k] != 1.0f;
}

static Status *find_slot(Holder *holder, int number)
{
    int i;

    for (i = 0; i < STATUS_SLOTS; i++)
        if (holder->slots[i].number == number && !holder->slots[i].over)
            return &holder->slots[i];
    return NULL;
}

/* A second dose. Return 1 when the time changes. */
static int stack(Status *s, const StatusRecord *r, int duration)
{
    unsigned until = now + (unsigned)duration;

    if (r->stacking == STATUS_IGNORE || s->until == 0)
        return 0;
    if (duration == 0) {
        s->until = 0;
        return 1;
    }
    if (r->stacking == STATUS_EXTEND) {
        const unsigned most = r->max_duration > 0 ? (unsigned)r->max_duration : STATUS_TIME_MAX;
        const unsigned left = s->until > now ? s->until - now : 0;

        until = now + (left + (unsigned)duration < most ? left + (unsigned)duration : most);
    }
    if (until <= s->until)
        return 0;
    s->until = until;
    return 1;
}

static void warn_full(int human, const StatusCatalogEntry *entry)
{
    char text[MESSAGE_SIZE];

    if (warned_at != 0 && now - warned_at < WARN_STEP)
        return;
    warned_at = now;
    snprintf(text, sizeof text, "%s: [%s] status not added to human %d: too many statuses (max %d)", entry->mod, entry->record.name, human, STATUS_SLOTS);
    actions_warn(text);
}

int human_status_add(int human, int number, int duration)
{
    Holder *holder = holder_of(human);
    const StatusCatalogEntry *entry = status_entry(number);
    Status *s;
    int i;

    if (holder == NULL || entry == NULL || sr_humans[human].active == 0 || (sr_humans[human].health < 1 && !entry->record.keep_on_death))
        return 0;
    if (duration == 0)
        duration = entry->record.duration;
    s = find_slot(holder, number);
    if (s != NULL)
        return stack(s, &entry->record, duration);
    for (i = 0; i < STATUS_SLOTS && holder->slots[i].number != STATUS_NONE; i++)
        ;
    if (i == STATUS_SLOTS) {
        warn_full(human, entry);
        return 0;
    }
    if (holder->count == 0)
        holder->player = sr_humans[human].player_id;
    s = &holder->slots[i];
    memset(s, 0, sizeof *s);
    s->number = number;
    s->until = duration > 0 ? now + (unsigned)duration : 0;
    s->next_tick = now + (unsigned)entry->record.tick_delay;
    update(holder);
    return 1;
}

int human_status_remove(int human, int number)
{
    Holder *holder = holder_of(human);
    Status *s = holder != NULL && number != STATUS_NONE ? find_slot(holder, number) : NULL;

    if (s == NULL)
        return 0;
    s->over = 1;
    update(holder);
    return 1;
}

int human_has_status(int human, int number)
{
    Holder *holder = holder_of(human);

    return holder != NULL && number != STATUS_NONE && find_slot(holder, number) != NULL;
}

const StatusScales *human_status_scales(const Human *human)
{
    const Holder *holder = &holders[human - sr_humans];

    return holder->changes ? &holder->scales : NULL;
}

int human_status_damage(const Human *human, int damage, BodyPart part)
{
    const StatusScales *scales = human_status_scales(human);

    if (scales == NULL || damage < 1)
        return damage;
    return whole_points(damage * (double)scales->damage[part < PART_VEHICLE ? (int)part : STATUS_PARTS]);
}

/* ---- the tick ---- */

/* The player left the human. The statuses with keep_on_death wait for the next one, and the others stay with the human. */
static void keep(Holder *holder)
{
    const int player = holder->player;
    int i;

    if ((unsigned)player >= PLAYERS || sr_players[player].active == 0)
        return;
    for (i = 0; i < STATUS_SLOTS; i++) {
        Status *s = &holder->slots[i];
        const StatusCatalogEntry *entry = status_entry(s->number);

        if (entry == NULL || s->over || !entry->record.keep_on_death)
            continue;
        kept[player][i] = *s;
        memset(s, 0, sizeof *s);
    }
    update(holder);
}

static void leave(Holder *holder)
{
    if (holder->count > 0)
        keep(holder);
    memset(holder, 0, sizeof *holder);
    holder->player = -1;
}

void statuses_human_created(int human)
{
    leave(&holders[human]);
}

static void take_back(int player, int human)
{
    Holder *holder = &holders[human];
    int i, k = 0;

    for (i = 0; i < STATUS_SLOTS; i++) {
        Status *s = &kept[player][i];

        if (s->number == STATUS_NONE)
            continue;
        while (k < STATUS_SLOTS && holder->slots[k].number != STATUS_NONE)
            k++;
        if (k < STATUS_SLOTS && find_slot(holder, s->number) == NULL)
            holder->slots[k] = *s;
        memset(s, 0, sizeof *s);
        holder->player = player;
        update(holder);
    }
}

/* An event can add and remove statuses of the same human, so each step looks at the slot again. */
static void slot_tick(int human, Status *s)
{
    Holder *holder = &holders[human];
    const StatusRecord *r = &status_entry(s->number)->record;
    const int number = s->number;
    int started = s->started;

    s->started = 1;
    if (!s->over && sr_humans[human].health < 1 && !r->keep_on_death)
        s->over = 1;
    if (!s->over && !started)
        actions_status_event(human, number, EVENT_START);
    if (!s->over && now >= s->next_tick) {
        s->next_tick = now + (unsigned)r->tick_delay;
        actions_status_event(human, number, EVENT_TICK);
    }
    if (!s->over && s->until != 0 && now >= s->until)
        s->over = 1;
    if (!s->over)
        return;
    memset(s, 0, sizeof *s);
    update(holder);
    /* A status that came and went in one tick never started. */
    if (started)
        actions_status_event(human, number, EVENT_END);
}

static Shown wanted(const Holder *holder, int slot)
{
    Shown want = {STATUS_NONE, 0, now};

    if (holder != NULL && holder->count > 0 && !holder->slots[slot].over) {
        want.number = holder->slots[slot].number;
        want.until = holder->slots[slot].until;
    }
    return want;
}

static int show_slot(int player, int slot, const Shown *want)
{
    if (!actions_show_status(player, slot, want->number, want->until != 0 ? (int)(want->until - now) : 0)) {
        retry_at[player] = now + RETRY_STEP;
        return 0;
    }
    shown[player][slot] = *want;
    return 1;
}

/* The wait before the time of a status goes out again. */
static unsigned time_wait(const Shown *want, const Shown *have)
{
    if (want->until != have->until)
        return TIME_STEP;
    return want->until - now < LAST_TICKS ? LAST_STEP : SYNC_STEP;
}

/* Tell a player what changed. A status that comes or goes is there at once, and the times take turns. */
static void show_player(int player)
{
    const int human = sr_players[player].human_id;
    const Holder *holder = (unsigned)human < SR_HUMAN_CAPACITY && sr_humans[human].active != 0 ? &holders[human] : NULL;
    int i;

    if (now < retry_at[player])
        return;
    for (i = 0; i < STATUS_SLOTS; i++) {
        const Shown want = wanted(holder, i);

        if (want.number != shown[player][i].number && !show_slot(player, i, &want))
            return;
    }
    if (now % TIME_GAP != 0)
        return;
    for (i = 0; i < STATUS_SLOTS; i++) {
        const int slot = (next_time[player] + i) % STATUS_SLOTS;
        const Shown want = wanted(holder, slot), *have = &shown[player][slot];

        if (want.number == STATUS_NONE || (want.until == 0 && have->until == 0) ||
            now - have->sent < time_wait(&want, have))
            continue;
        next_time[player] = slot + 1;
        show_slot(player, slot, &want);
        return;
    }
}

void statuses_tick(void)
{
    int i, k;

    now++;
    if (!sr_server || catalog.count == 0)
        return;
    if (last_round != sr_game.round_number)
        statuses_clear();
    last_round = sr_game.round_number;
    for (i = 0; i < SR_HUMAN_CAPACITY; i++) {
        Holder *holder = &holders[i];

        if (holder->count == 0)
            continue;
        if (sr_humans[i].active == 0) {
            leave(holder);
            continue;
        }
        if (sr_humans[i].player_id != holder->player)
            keep(holder);
        holder->player = sr_humans[i].player_id;
        for (k = 0; k < STATUS_SLOTS; k++)
            if (holder->slots[k].number != STATUS_NONE)
                slot_tick(i, &holder->slots[k]);
    }
    for (i = 0; i < PLAYERS; i++) {
        const int human = sr_players[i].human_id;

        if (sr_players[i].active == 0) {
            memset(kept[i], 0, sizeof kept[i]);
            /* A local game has the screen of the player that left. */
            for (k = 0; k < STATUS_SLOTS; k++)
                if (shown[i][k].number != STATUS_NONE)
                    actions_show_status(i, k, STATUS_NONE, 0);
            memset(shown[i], 0, sizeof shown[i]);
            retry_at[i] = 0;
            continue;
        }
        if ((unsigned)human < SR_HUMAN_CAPACITY && sr_humans[human].active != 0 && sr_humans[human].player_id == i)
            take_back(i, human);
        show_player(i);
    }
}
