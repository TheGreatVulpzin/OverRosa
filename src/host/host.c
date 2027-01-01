/* The host module: joins, rings, answers, the policy, and the HTTP calls. */
#include "host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_registry.h"
#include "budget.h"
#include "effect_catalog.h"
#include "host_bodies.h"
#include "host_refs.h"
#include "sha256.h"

#define SESSION_HEX 16

typedef struct Entry {
    int used;
    HostAddress address;
    HostState state;
    uint64_t last_ms;
    int rings;
    uint32_t number;
    uint8_t session[WIRE_SESSION_SIZE];
    HostDecision decision;
    char reason[HOST_REASON_SIZE];
    unsigned offered_mask;
    unsigned offered_version;
    /* The flags of the answer of the client (WIRE_ANSWER_...), and the version of the protocol that both sides talk:
     * the lower of the version of the host and of the client. */
    uint8_t answer_flags;
    uint8_t api;
    /* The item "features" of the answer (WIRE_FEATURE_...). */
    uint32_t features;
    /* The number of the last state packet that the host sent to this client (the item "sequence"). */
    uint16_t state_seq;
    /* One token bucket for each class of game packets (BudgetClass). */
    Budget budget[6];
    /* The bucket of the network block of the address (see block_bucket). */
    uint16_t bucket;
} Entry;

/* The states that a client has not confirmed yet (WIRE_TYPE_STATE_ACK). The host keeps the last packet of each key for each client that named
 * WIRE_FEATURE_STATE_ACK and sends it again, with a growing wait, until the ack comes, the state is replaced, its time is over, the client
 * leaves, or STATE_GIVE_UP_MS pass. The pool is shared by all clients, and a client holds at most STATE_PER_PEER of them. A slot of a client
 * that left is found by its session number, so a reused entry never gets the states of the old client. */
#define STATE_POOL 4096
#define STATE_PER_PEER CONTENT_STATES_PER_CLIENT
#define STATE_FIRST_RESEND_MS 250
#define STATE_RESEND_MAX_MS 2000
#define STATE_GIVE_UP_MS 60000

typedef struct StatePending {
    int used;
    int entry;
    uint8_t session[WIRE_SESSION_SIZE];
    WireStateKey key;
    uint16_t sequence;
    uint64_t next_ms;
    uint64_t give_up_ms;
    unsigned delay_ms;
    size_t length;
    uint8_t packet[WIRE_PACKET_MAX];
} StatePending;

static void on_state_ack(Host *host, Entry *entry, const uint8_t *packet, size_t length);

/* What a scan of the mod folder finds: the catalog, the image of the server and its message. A scan needs no
 * Host, so a server can do it in a thread of its own and take the result in with host_apply. */
struct HostScan {
    HostCatalog catalog;
    BodyCatalog bodies;
    EffectCatalog effects;
    char icon_sha256[65];
    uint32_t icon_size;
    char icon_path[OFFER_PATH_SIZE];
    char motd[OFFER_MOTD_SIZE];
};

struct Host {
    HostConfig config;
    HostCatalog catalog;
    BodyCatalog bodies;
    EffectCatalog effects;
    unsigned catalog_version;
    /* The image of the server, when the file is a good PNG. */
    char icon_sha256[65];
    uint32_t icon_size;
    char icon_path[OFFER_PATH_SIZE];
    char motd[OFFER_MOTD_SIZE];
    /* A secret number for the hash of the network blocks, so a peer cannot choose a block that shares a bucket with another. */
    uint32_t block_key;
    int limit_ip, limit_block, limit_waiting_ip, limit_waiting_block;
    Entry entries[HOST_MAX_ENTRIES];
    StatePending states[STATE_POOL];
    /* The registries of the last set of offered mods that a game packet used. Most clients get the same mods,
     * so the host builds them again only when the catalog or the set changes. */
    int registry_ready;
    unsigned registry_version;
    unsigned registry_mask;
    AssetRegistry registries[ASSET_KIND_COUNT];
    /* The point of the game that the server gave last (host_set_game_point). */
    int has_point;
    WireGamePoint point;
};

#define BLOCK_BUCKETS 1024

/* ---- create, destroy, reload ---- */

/* Read the image of the server and its message. A file that is not a good PNG, or a text that is not
 * plain UTF-8, is left out and the catalog says why. */
static void load_info(const HostConfig *config, HostScan *scan)
{
    unsigned char *data;
    size_t size = 0;

    scan->icon_sha256[0] = 0;
    scan->icon_size = 0;
    scan->icon_path[0] = 0;
    scan->motd[0] = 0;
    if (config->motd != NULL && config->motd[0] != 0) {
        if (strlen(config->motd) < sizeof scan->motd && host_text_ok(config->motd))
            strcpy(scan->motd, config->motd);
        else if (scan->catalog.issue_count < HOST_MAX_ISSUES)
            snprintf(scan->catalog.issues[scan->catalog.issue_count++], HOST_ISSUE_SIZE,
                     "message of the day is too long or not valid UTF-8, ignored");
    }
    if (config->icon_path == NULL || config->icon_path[0] == 0)
        return;
    data = strlen(config->icon_path) >= sizeof scan->icon_path
               ? NULL
               : config->fs->read_file(config->fs->context, config->icon_path, OFFER_ICON_MAX, &size);
    if (data != NULL && size > 0 && size <= OFFER_ICON_MAX && size >= 8 &&
        memcmp(data, "\x89PNG\x0d\x0a\x1a\x0a", 8) == 0) {
        sha256_buffer(data, size, scan->icon_sha256);
        scan->icon_size = (uint32_t)size;
        strcpy(scan->icon_path, config->icon_path);
    } else if (scan->catalog.issue_count < HOST_MAX_ISSUES) {
        snprintf(scan->catalog.issues[scan->catalog.issue_count++], HOST_ISSUE_SIZE,
                 "server icon not found, larger than 256 KB or not a PNG, ignored");
    }
    free(data);
}

HostScan *host_scan(const HostConfig *config)
{
    HostScan *scan;
    HostChoices choices = {0};
    OfferLimits limits;

    if (config == NULL || config->fs == NULL || config->fs->list == NULL || config->fs->read_file == NULL ||
        config->root == NULL)
        return NULL;
    scan = calloc(1, sizeof *scan);
    if (scan == NULL)
        return NULL;
    limits = config->limits.file == 0 ? offer_default_limits() : config->limits;
    choices.overrides = config->overrides;
    choices.override_count = config->override_count;
    choices.mod_options = config->mod_options;
    choices.mod_option_count = config->mod_option_count;
    choices.allow_unsafe_limits = config->allow_unsafe_limits;
    host_catalog_scan_deep(&scan->catalog, config->fs, config->root, &limits, config->deep_check, &choices);
    host_bodies_build(&scan->bodies, &scan->catalog, config->fs);
    if (scan->catalog.records != NULL)
        effect_catalog_build(&scan->effects, scan->catalog.records->client.bytes, scan->catalog.records->client.length);
    host_refs_check(&scan->catalog);
    load_info(config, scan);
    return scan;
}

const HostCatalog *host_scan_catalog(const HostScan *scan)
{
    return scan == NULL ? NULL : &scan->catalog;
}

void host_scan_free(HostScan *scan)
{
    if (scan == NULL)
        return;
    host_catalog_free(&scan->catalog);
    free(scan);
}

int host_apply(Host *host, HostScan *scan)
{
    int count;

    if (scan == NULL)
        return host->catalog.mod_count;
    host_catalog_free(&host->catalog);
    host->catalog = scan->catalog;
    host->bodies = scan->bodies;
    host->effects = scan->effects;
    memcpy(host->icon_sha256, scan->icon_sha256, sizeof host->icon_sha256);
    host->icon_size = scan->icon_size;
    memcpy(host->icon_path, scan->icon_path, sizeof host->icon_path);
    memcpy(host->motd, scan->motd, sizeof host->motd);
    host->catalog_version++;
    count = host->catalog.mod_count;
    free(scan);
    return count;
}

int host_reload(Host *host)
{
    HostConfig config = host->config;

    /* The message that the host holds now, because the pointer of the first config can be gone. */
    config.motd = host->motd;
    return host_apply(host, host_scan(&config));
}

/* A limit of the config: 0 is the default, and any value stays between 1 and the size of the table. */
static int limit_value(int wanted, int fallback)
{
    if (wanted == 0)
        return fallback;
    if (wanted < 1)
        return 1;
    return wanted > HOST_MAX_ENTRIES ? HOST_MAX_ENTRIES : wanted;
}

Host *host_create(const HostConfig *config)
{
    Host *host;

    if (config == NULL || config->fs == NULL || config->fs->list == NULL || config->fs->read_file == NULL ||
        config->root == NULL || config->random == NULL || config->plugin_count < 0 ||
        config->plugin_count > OFFER_MAX_PLUGINS || (config->plugin_count > 0 && config->plugins == NULL))
        return NULL;
    host = calloc(1, sizeof *host);
    if (host == NULL)
        return NULL;
    host->config = *config;
    if (host->config.limits.file == 0)
        host->config.limits = offer_default_limits();
    host->config.random(host->config.random_user, (uint8_t *)&host->block_key, sizeof host->block_key);
    host->limit_ip = limit_value(config->limit_per_ip, HOST_PER_IP);
    host->limit_block = limit_value(config->limit_per_block, HOST_PER_BLOCK);
    host->limit_waiting_ip = limit_value(config->limit_waiting_per_ip, HOST_WAITING_PER_IP);
    host->limit_waiting_block = limit_value(config->limit_waiting_per_block, HOST_WAITING_PER_BLOCK);
    host_apply(host, host_scan(&host->config));
    return host;
}

void host_destroy(Host *host)
{
    if (host == NULL)
        return;
    host_catalog_free(&host->catalog);
    free(host);
}

const HostCatalog *host_catalog(const Host *host)
{
    return &host->catalog;
}

/* ---- the table of peers ---- */

static int same_ip(const HostAddress *a, const HostAddress *b)
{
    return a->ip_length == b->ip_length && memcmp(a->ip, b->ip, a->ip_length) == 0;
}

static int same_address(const HostAddress *a, const HostAddress *b)
{
    return a->port == b->port && same_ip(a, b);
}

/* Say if an entry has had no packet for too long. A clock that goes back never makes an entry old. */
static int too_old(const Entry *entry, uint64_t now_ms)
{
    return now_ms > entry->last_ms && now_ms - entry->last_ms > HOST_ENTRY_LIFE_MS;
}

/* The entry of an address, or NULL. An entry that is too old is dropped. */
static Entry *find_entry(Host *host, const HostAddress *address, uint64_t now_ms)
{
    int i;

    for (i = 0; i < HOST_MAX_ENTRIES; i++) {
        Entry *entry = &host->entries[i];

        if (!entry->used || !same_address(&entry->address, address))
            continue;
        if (too_old(entry, now_ms)) {
            memset(entry, 0, sizeof *entry);
            return NULL;
        }
        return entry;
    }
    return NULL;
}

/* The length in bytes of the network block of an address: a /24 for IPv4 and a /48 for IPv6. */
static size_t block_length(const HostAddress *a)
{
    size_t n = a->ip_length > 16 ? 16 : a->ip_length;

    return n == 4 ? 3 : n == 16 ? 6 : n;
}

static int same_block(const HostAddress *a, const HostAddress *b)
{
    return a->ip_length == b->ip_length && memcmp(a->ip, b->ip, block_length(a)) == 0;
}

/* A keyed hash of the network block, for the count of entries of each block. */
static unsigned block_bucket(const Host *host, const HostAddress *a)
{
    uint32_t hash = host->block_key ^ 2166136261u;
    size_t i, n = block_length(a);

    for (i = 0; i < n; i++)
        hash = (hash ^ a->ip[i]) * 16777619u;
    return hash % BLOCK_BUCKETS;
}

/* Say if the handshake of an entry is not over. */
static int is_waiting(const Entry *entry)
{
    return entry->state == HOST_STATE_WAITING;
}

/* Make an entry for a new address. A peer gets none when its IP or its network block has too many entries, or
 * too many that are still waiting. When the table is full, an entry of the block with the most entries goes: one
 * that has finished its handshake first, then the oldest. A flood from a few blocks drops its own entries and not
 * the entries of other peers. */
static Entry *new_entry(Host *host, const HostAddress *address, uint64_t now_ms)
{
    uint16_t counts[BLOCK_BUCKETS];
    Entry *victim = NULL, *free_slot = NULL;
    int i, same = 0, in_block = 0, waiting_same = 0, waiting_block = 0;

    memset(counts, 0, sizeof counts);
    for (i = 0; i < HOST_MAX_ENTRIES; i++) {
        Entry *entry = &host->entries[i];

        if (!entry->used) {
            if (free_slot == NULL)
                free_slot = entry;
            continue;
        }
        if (too_old(entry, now_ms)) {
            memset(entry, 0, sizeof *entry);
            if (free_slot == NULL)
                free_slot = entry;
            continue;
        }
        counts[entry->bucket]++;
        if (same_ip(&entry->address, address)) {
            same++;
            if (is_waiting(entry))
                waiting_same++;
        }
        if (same_block(&entry->address, address)) {
            in_block++;
            if (is_waiting(entry))
                waiting_block++;
        }
    }
    if (same >= host->limit_ip || in_block >= host->limit_block || waiting_same >= host->limit_waiting_ip ||
        waiting_block >= host->limit_waiting_block)
        return NULL;
    if (free_slot == NULL) {
        for (i = 0; i < HOST_MAX_ENTRIES; i++) {
            Entry *entry = &host->entries[i];

            if (victim == NULL || counts[entry->bucket] > counts[victim->bucket]) {
                victim = entry;
            } else if (counts[entry->bucket] == counts[victim->bucket]) {
                if (is_waiting(victim) && !is_waiting(entry))
                    victim = entry;
                else if (is_waiting(victim) == is_waiting(entry) && entry->last_ms < victim->last_ms)
                    victim = entry;
            }
        }
        free_slot = victim;
    }
    memset(free_slot, 0, sizeof *free_slot);
    free_slot->used = 1;
    free_slot->address = *address;
    free_slot->bucket = (uint16_t)block_bucket(host, address);
    free_slot->state = HOST_STATE_WAITING;
    free_slot->last_ms = now_ms;
    host->config.random(host->config.random_user, (uint8_t *)&free_slot->number, sizeof free_slot->number);
    host->config.random(host->config.random_user, free_slot->session, sizeof free_slot->session);
    return free_slot;
}

HostState host_state(const Host *host, const HostAddress *address)
{
    int i;

    for (i = 0; i < HOST_MAX_ENTRIES; i++)
        if (host->entries[i].used && same_address(&host->entries[i].address, address))
            return host->entries[i].state;
    return HOST_STATE_NONE;
}

/* ---- the policy ---- */

static int active(const Host *host)
{
    return host->catalog.mod_count > 0 || host->config.policy != NULL;
}

/* Ask the policy for a client and keep the answer in the entry. */
static void decide(Host *host, Entry *entry, int overrosa, const WireAnswer *answer)
{
    HostClient client;
    char reason[HOST_REASON_SIZE] = "";

    memset(&client, 0, sizeof client);
    client.overrosa = overrosa;
    client.address = entry->address;
    if (overrosa) {
        client.api = answer->wire_api < WIRE_API ? answer->wire_api : WIRE_API;
        memcpy(client.version, answer->client, 3);
        client.can_load_maps = (answer->flags & WIRE_ANSWER_CAN_LOAD_MAPS) != 0;
    }
    entry->decision = host->config.policy != NULL
                          ? host->config.policy(host->config.policy_user, &client, reason)
                          : HOST_ACCEPT;
    if (entry->decision != HOST_ACCEPT && entry->decision != HOST_IGNORE && entry->decision != HOST_HOLD &&
        entry->decision != HOST_REFUSE)
        entry->decision = HOST_REFUSE;
    reason[HOST_REASON_SIZE - 1] = 0;
    memcpy(entry->reason, reason, sizeof entry->reason);
}

static int lets_in(HostDecision decision)
{
    return decision == HOST_ACCEPT || decision == HOST_IGNORE;
}

int host_peer_api(const Host *host, const HostAddress *address)
{
    int i;

    for (i = 0; i < HOST_MAX_ENTRIES; i++)
        if (host->entries[i].used && same_address(&host->entries[i].address, address))
            return host->entries[i].state == HOST_STATE_READY && lets_in(host->entries[i].decision)
                       ? host->entries[i].api
                       : 0;
    return 0;
}

uint32_t host_peer_features(const Host *host, const HostAddress *address)
{
    int i;

    for (i = 0; i < HOST_MAX_ENTRIES; i++)
        if (host->entries[i].used && same_address(&host->entries[i].address, address))
            return host->entries[i].state == HOST_STATE_READY && lets_in(host->entries[i].decision) ? host->entries[i].features : 0;
    return 0;
}

/* ---- the UDP packets ---- */

static void ring_make(const Host *host, const Entry *entry, HostReply *reply)
{
    WireRing ring;

    memset(&ring, 0, sizeof ring);
    ring.wire_api = WIRE_API;
    ring.flags = host->catalog.mod_count > 0 ? WIRE_RING_HAS_MODS : 0;
    ring.number = entry->number;
    memcpy(ring.session, entry->session, WIRE_SESSION_SIZE);
    ring.http_port = host->config.http_port;
    reply->length = wire_ring_write(reply->data, sizeof reply->data, &ring);
}

static HostVerdict on_join(Host *host, const HostAddress *from, uint64_t now_ms, HostReply *reply)
{
    Entry *entry = find_entry(host, from, now_ms);

    if (entry == NULL) {
        entry = new_entry(host, from, now_ms);
        if (entry == NULL)
            return HOST_PACKET_HOST;
    }
    entry->last_ms = now_ms;
    switch (entry->state) {
    case HOST_STATE_WAITING:
        if (entry->rings < HOST_MAX_RINGS) {
            entry->rings++;
            ring_make(host, entry, reply);
            return HOST_PACKET_HOST;
        }
        /* The rings are over and no answer came: a vanilla client. */
        decide(host, entry, 0, NULL);
        entry->state = lets_in(entry->decision) ? HOST_STATE_PASSED
                       : entry->decision == HOST_HOLD ? HOST_STATE_HELD
                                                      : HOST_STATE_REFUSED;
        return lets_in(entry->decision) ? HOST_PACKET_GAME : HOST_PACKET_HOST;
    case HOST_STATE_READY:
        return lets_in(entry->decision) ? HOST_PACKET_GAME : HOST_PACKET_HOST;
    case HOST_STATE_PASSED:
        return HOST_PACKET_GAME;
    default:
        return HOST_PACKET_HOST;
    }
}

static void on_answer(Host *host, const HostAddress *from, const uint8_t *packet, size_t length, uint64_t now_ms)
{
    WireAnswer answer;
    Entry *entry;

    if (!wire_answer_read(packet, length, &answer))
        return;
    entry = find_entry(host, from, now_ms);
    if (entry == NULL || entry->state != HOST_STATE_WAITING || entry->rings == 0 || answer.number != entry->number ||
        memcmp(answer.session, entry->session, WIRE_SESSION_SIZE) != 0)
        return;
    entry->last_ms = now_ms;
    entry->answer_flags = answer.flags;
    entry->api = answer.wire_api < WIRE_API ? answer.wire_api : WIRE_API;
    entry->features = answer.features;
    decide(host, entry, 1, &answer);
    entry->state = HOST_STATE_READY;
}

HostVerdict host_on_packet(Host *host, const HostAddress *from, const uint8_t *packet, size_t length,
                           uint64_t now_ms, HostReply *reply)
{
    int type = wire_type(packet, length);
    Entry *entry;

    reply->length = 0;
    if (type < 0 || !active(host))
        return HOST_PACKET_GAME;
    /* These packets go only from a server to a client. The game must not see one that a peer sends. */
    if (type == WIRE_TYPE_RING || WIRE_TYPE_IS_SCENE(type))
        return HOST_PACKET_HOST;
    if (type == WIRE_TYPE_STATE_ACK) {
        entry = find_entry(host, from, now_ms);
        if (entry != NULL)
            on_state_ack(host, entry, packet, length);
        return HOST_PACKET_HOST;
    }
    if (type == WIRE_TYPE_ANSWER) {
        on_answer(host, from, packet, length, now_ms);
        return HOST_PACKET_HOST;
    }
    if (type == WIRE_TYPE_JOIN) {
        if (length != WIRE_JOIN_SIZE)
            return HOST_PACKET_GAME;
        return on_join(host, from, now_ms, reply);
    }
    entry = find_entry(host, from, now_ms);
    if (entry == NULL)
        return HOST_PACKET_GAME;
    entry->last_ms = now_ms;
    return entry->state == HOST_STATE_HELD || entry->state == HOST_STATE_REFUSED ? HOST_PACKET_HOST : HOST_PACKET_GAME;
}

/* ---- the game packets of slice S2 ---- */

/* The registry of a kind for the mods that a client got in its offer, or NULL when the client cannot get a game
 * packet: it did not tell the host that it reads them, it talks a version with no item list, it did not finish the handshake, the policy did not accept
 * it, or its offer is from an older catalog. The numbers come from the offered mods in the order of the offer,
 * as on the client (asset_core_session_order). */
static const AssetRegistry *client_registry(Host *host, const HostAddress *to, int kind, uint64_t now_ms, Entry **found)
{
    Entry *entry = find_entry(host, to, now_ms);
    AssetRegistryMod mods[OFFER_MAX_MODS];
    int m, count = 0, k;

    if (entry == NULL || entry->state != HOST_STATE_READY || entry->decision != HOST_ACCEPT ||
        !(entry->answer_flags & WIRE_ANSWER_GAME_PACKETS) || entry->api < WIRE_API_ITEM_LIST || entry->offered_version != host->catalog_version ||
        kind < 0 || kind >= ASSET_KIND_COUNT)
        return NULL;
    *found = entry;
    if (host->registry_ready && host->registry_version == host->catalog_version &&
        host->registry_mask == entry->offered_mask)
        return &host->registries[kind];
    for (m = 0; m < host->catalog.mod_count && m < OFFER_MAX_MODS; m++) {
        const HostMod *mod = &host->catalog.mods[m];

        if (!(entry->offered_mask & (1u << m)))
            continue;
        mods[count].id = mod->id;
        mods[count].paths = mod->files;
        mods[count].stride = sizeof *mod->files;
        mods[count].count = mod->file_count;
        count++;
    }
    /* A registry that refuses the offer stays empty, as on the client: then no key of its kind resolves. */
    for (k = 0; k < ASSET_KIND_COUNT; k++)
        asset_registry_build(&host->registries[k], k, mods, count);
    host->registry_ready = 1;
    host->registry_version = host->catalog_version;
    host->registry_mask = entry->offered_mask;
    return &host->registries[kind];
}

/* Take one packet of the budget of a client. Return 0 when the bucket of the class is empty. */
typedef enum BudgetClass { BUDGET_SOUND, BUDGET_WIDGET, BUDGET_EFFECT, BUDGET_SCENE, BUDGET_TAG, BUDGET_TEXT } BudgetClass;

static int budget_take(Entry *entry, BudgetClass class, uint64_t now_ms)
{
    unsigned rate, burst;

    switch (class) {
    case BUDGET_SOUND: rate = burst = WIRE_SOUNDS_PER_SECOND; break;
    case BUDGET_WIDGET: rate = burst = WIRE_WIDGETS_PER_SECOND; break;
    case BUDGET_EFFECT: rate = burst = WIRE_EFFECTS_PER_SECOND; break;
    case BUDGET_TAG: rate = burst = WIRE_TAGS_PER_SECOND; break;
    case BUDGET_TEXT: rate = burst = WIRE_TEXTS_PER_SECOND; break;
    default: rate = WIRE_SCENE_PER_SECOND; burst = WIRE_SCENE_BURST; break;
    }
    return budget_bucket_take(&entry->budget[class], now_ms, rate, burst);
}

/* A slot of the pool is alive while its client is the same one that it was made for. */
static int state_alive(const Host *host, const StatePending *p)
{
    const Entry *entry = &host->entries[p->entry];

    return p->used && entry->used && memcmp(entry->session, p->session, WIRE_SESSION_SIZE) == 0;
}

/* Keep a stamped state packet until the client confirms it. */
static void state_keep(Host *host, Entry *entry, const uint8_t *packet, size_t length, const WireStateKey *key, unsigned tenths, uint64_t now_ms)
{
    StatePending *slot = NULL;
    int i, mine = 0;
    const int index = (int)(entry - host->entries);
    /* Two hides of tags can be for other slots, so a new one never takes the place of an old one. */
    const int replaces = key->type != WIRE_TYPE_TAG_SHOW;

    for (i = 0; i < STATE_POOL; i++) {
        StatePending *p = &host->states[i];

        if (p->used && (!state_alive(host, p) || now_ms >= p->give_up_ms))
            p->used = 0;
        if (p->used && p->entry == index) {
            mine++;
            if (replaces && p->key.type == key->type && p->key.entity == key->entity && p->key.index == key->index) {
                slot = p;
                break;
            }
        }
        if (!p->used && slot == NULL)
            slot = p;
    }
    if (slot != NULL && !slot->used) {
        /* A new key: it needs a free slot and a place in the share of the client. */
        if (mine >= STATE_PER_PEER)
            return;
    } else if (slot == NULL) {
        return;
    }
    memset(slot, 0, offsetof(StatePending, packet));
    slot->used = 1;
    slot->entry = index;
    memcpy(slot->session, entry->session, WIRE_SESSION_SIZE);
    slot->key = *key;
    slot->sequence = entry->state_seq;
    slot->delay_ms = STATE_FIRST_RESEND_MS;
    slot->next_ms = now_ms + slot->delay_ms;
    slot->give_up_ms = now_ms + STATE_GIVE_UP_MS;
    /* A state with a time stops when the time is over. */
    if (tenths > 0 && now_ms + (uint64_t)tenths * 100u < slot->give_up_ms)
        slot->give_up_ms = now_ms + (uint64_t)tenths * 100u;
    slot->length = length;
    memcpy(slot->packet, packet, length);
}

/* Say if a packet is about an entity of the game, so its meaning changes when the index of the entity is used again. */
static int names_entity(const uint8_t *packet)
{
    return packet[4] == WIRE_TYPE_APPEARANCE || packet[4] == WIRE_TYPE_ENTITY_STATE || (packet[4] == WIRE_TYPE_EFFECT && packet[7] != 0) ||
           (packet[4] == WIRE_TYPE_TAG && packet[5] >= WIRE_TAG_HUMAN && packet[5] <= WIRE_TAG_OBJECT);
}

/* The last step of every call that makes a packet: take the budget of its class and add the items of the sender. A length of 0 is a packet that
 * the writer refused, and the budget counts only a packet that goes out. */
static size_t send_ready(Host *host, Entry *entry, BudgetClass class, uint8_t out[WIRE_GAME_PACKET_MAX], size_t length, uint64_t now_ms)
{
    WireStamp stamp;
    WireStateKey key;
    unsigned tenths = 0;
    int keep;

    if (length == 0 || !budget_take(entry, class, now_ms))
        return 0;
    memset(&stamp, 0, sizeof stamp);
    stamp.token = wire_session_token(entry->session);
    if (host->has_point && names_entity(out))
        stamp.point = &host->point;
    /* A client that did not name the feature gets the state once, with no sequence. */
    keep = (entry->features & WIRE_FEATURE_STATE_ACK) != 0 && wire_state_info(out, length, &key, &tenths);
    if (keep) {
        if (++entry->state_seq == 0)
            entry->state_seq = 1;
        stamp.sequence = entry->state_seq;
    }
    length = wire_stamp(out, WIRE_GAME_PACKET_MAX, length, &stamp);
    if (keep && length != 0)
        state_keep(host, entry, out, length, &key, tenths, now_ms);
    return length;
}

void host_set_game_point(Host *host, unsigned round, unsigned event)
{
    if (host == NULL)
        return;
    host->has_point = 1;
    host->point.round = (uint16_t)round;
    host->point.event = (uint16_t)event;
}

size_t host_play_sound(Host *host, const HostAddress *to, const char *key, const float place[3], float gain, float pitch,
                       uint64_t now_ms, uint8_t out[WIRE_GAME_PACKET_MAX])
{
    const AssetRegistry *registry;
    Entry *entry = NULL;
    WireSound sound;
    size_t length;
    int number, i;

    if (host == NULL || to == NULL || key == NULL || out == NULL)
        return 0;
    registry = client_registry(host, to, ASSET_KIND_SOUND, now_ms, &entry);
    number = registry != NULL ? asset_registry_find_key(registry, key) : -1;
    if (number < 0)
        return 0;
    memset(&sound, 0, sizeof sound);
    sound.sound = (uint16_t)number;
    sound.at_place = place != NULL;
    for (i = 0; place != NULL && i < 3; i++)
        sound.place[i] = place[i];
    sound.gain = gain;
    sound.pitch = pitch;
    length = wire_sound_write(out, WIRE_GAME_PACKET_MAX, &sound);
    return send_ready(host, entry, BUDGET_SOUND, out, length, now_ms);
}

size_t host_show_widget(Host *host, const HostAddress *to, const HostWidget *widget, uint64_t now_ms,
                        uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireWidget wire;
    Entry *entry = NULL;
    size_t length;

    if (host == NULL || to == NULL || widget == NULL || out == NULL || widget->kind < 0 ||
        widget->kind >= WIRE_WIDGET_KIND_COUNT || widget->slot < 0 || widget->slot >= WIRE_WIDGET_SLOTS ||
        widget->tenths < 0 || widget->tenths > WIRE_WIDGET_TENTHS_MAX || widget->bar < 0 ||
        widget->bar > WIRE_WIDGET_BAR_MAX || (widget->bar_moves && (widget->bar_end < 0 || widget->bar_end > WIRE_WIDGET_BAR_MAX)))
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.kind = (uint8_t)widget->kind;
    wire.slot = (uint8_t)widget->slot;
    wire.tenths = (uint16_t)widget->tenths;
    if (widget->text != NULL) {
        length = strlen(widget->text);
        if (length >= WIRE_WIDGET_TEXT_SIZE)
            return 0;
        memcpy(wire.text, widget->text, length);
    }
    if (widget->kind == WIRE_WIDGET_BAR) {
        wire.value = (uint16_t)widget->bar;
        wire.moves = widget->bar_moves != 0;
        wire.end = (uint16_t)(widget->bar_moves ? widget->bar_end : 0);
    }
    if (widget->kind == WIRE_WIDGET_ICON) {
        const AssetRegistry *registry = client_registry(host, to, ASSET_KIND_TEXTURE, now_ms, &entry);
        int number = registry != NULL && widget->icon != NULL ? asset_registry_find_key(registry, widget->icon) : -1;

        if (number < 0)
            return 0;
        wire.value = (uint16_t)number;
    } else if (client_registry(host, to, ASSET_KIND_TEXTURE, now_ms, &entry) == NULL) {
        return 0;
    }
    length = wire_widget_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_WIDGET, out, length, now_ms);
}

/* ---- the scene packets of slice S2b ---- */

/* Say if each number is a byte value. A number outside 0 to 255 must not be cut to a byte by a cast. */
static int bytes_ok(const int *values, int count)
{
    int i;

    for (i = 0; i < count; i++)
        if (values[i] < 0 || values[i] > 255)
            return 0;
    return 1;
}

size_t host_poll_states(Host *host, uint64_t now_ms, HostAddress *to, uint8_t out[WIRE_GAME_PACKET_MAX])
{
    int i;

    if (host == NULL || to == NULL || out == NULL)
        return 0;
    for (i = 0; i < STATE_POOL; i++) {
        StatePending *p = &host->states[i];

        if (!p->used)
            continue;
        if (!state_alive(host, p) || now_ms >= p->give_up_ms) {
            p->used = 0;
            continue;
        }
        if (now_ms < p->next_ms)
            continue;
        p->delay_ms = p->delay_ms * 2 > STATE_RESEND_MAX_MS ? STATE_RESEND_MAX_MS : p->delay_ms * 2;
        p->next_ms = now_ms + p->delay_ms;
        *to = host->entries[p->entry].address;
        memcpy(out, p->packet, p->length);
        return p->length;
    }
    return 0;
}

/* The ack of a client: drop each state that it confirms, with the same key and the same sequence number. */
static void on_state_ack(Host *host, Entry *entry, const uint8_t *packet, size_t length)
{
    WireStateAcks acks;
    WireItems items;
    const int index = (int)(entry - host->entries);
    int i, a;

    if (!wire_state_ack_read(packet, length, &acks) || !wire_packet_items(packet, length, &items))
        return;
    /* An ack from another sender would stop a state that the client does not have. */
    if (!items.has_token || memcmp(items.token, wire_session_token(entry->session), WIRE_TOKEN_SIZE) != 0)
        return;
    for (i = 0; i < STATE_POOL; i++) {
        StatePending *p = &host->states[i];

        if (!p->used || p->entry != index || !state_alive(host, p))
            continue;
        for (a = 0; a < acks.count; a++)
            if (acks.entry[a].sequence == p->sequence && acks.entry[a].key.type == p->key.type && acks.entry[a].key.entity == p->key.entity &&
                acks.entry[a].key.index == p->key.index) {
                p->used = 0;
                break;
            }
    }
}

/* The client must read the game packets and have an offer from the current catalog. The scene packets with no file
 * only need that. Return the entry, or NULL. */
static Entry *scene_entry(Host *host, const HostAddress *to, uint64_t now_ms)
{
    Entry *entry = NULL;

    return client_registry(host, to, ASSET_KIND_SOUND, now_ms, &entry) != NULL ? entry : NULL;
}

size_t host_show_effect(Host *host, const HostAddress *to, const HostEffect *effect, uint64_t now_ms,
                        uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireEffect wire;
    Entry *entry = NULL;
    size_t length;
    int number, i;

    if (host == NULL || to == NULL || effect == NULL || out == NULL || effect->entity < 0 || effect->entity > 255 || effect->index < 0 ||
        effect->index > 65535 || effect->count < 0 || effect->count > 255)
        return 0;
    number = effect_catalog_to_wire(&host->effects, effect_catalog_resolve(&host->effects, "", effect->effect));
    if (number < 0)
        return 0;
    memset(&wire, 0, sizeof wire);
    /* A key that is NULL or empty keeps the particles of the game. */
    if (effect->texture != NULL && effect->texture[0] != 0) {
        const AssetRegistry *registry = client_registry(host, to, ASSET_KIND_TEXTURE, now_ms, &entry);
        int texture = registry != NULL ? asset_registry_find_key(registry, effect->texture) : -1;

        if (texture < 0)
            return 0;
        wire.texture = (uint16_t)texture;
    }
    if (entry == NULL && (entry = scene_entry(host, to, now_ms)) == NULL)
        return 0;
    wire.effect = (uint16_t)number;
    wire.entity = (uint8_t)effect->entity;
    wire.index = (uint16_t)effect->index;
    wire.count = (uint8_t)effect->count;
    wire.scale = effect->scale;
    for (i = 0; i < 3; i++) {
        wire.place[i] = effect->place[i];
        wire.dir[i] = effect->dir[i];
    }
    length = wire_effect_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_EFFECT, out, length, now_ms);
}

const BodyCatalog *host_bodies(const Host *host)
{
    return host != NULL ? &host->bodies : NULL;
}

/* Turn a text of variants into the mask of the parts. "changed" is 0 when the mask is the default, so the packet needs no mask. */
static int choose_parts(const Host *host, int entity, int body, const char *variants, uint32_t *parts, int *changed, char *why, size_t why_size)
{
    const BodyCatalogEntry *entry;

    *parts = 0;
    *changed = 0;
    if (variants == NULL || variants[0] == 0)
        return 1;
    entry = body_catalog_find(&host->bodies, entity, body);
    if (entry == NULL) {
        if (why != NULL && why_size > 0)
            snprintf(why, why_size, "body %d not found", body);
        return 0;
    }
    if (!body_record_choose(&entry->record, variants, parts, why, why_size))
        return 0;
    *changed = *parts != body_record_default_parts(&entry->record);
    if (!*changed)
        *parts = 0;
    return 1;
}

int host_check_variants(const Host *host, int entity, int body, const char *variants, char *why, size_t why_size)
{
    uint32_t parts;
    int changed;

    return host != NULL && choose_parts(host, entity, body, variants, &parts, &changed, why, why_size);
}

size_t host_set_appearance(Host *host, const HostAddress *to, const HostAppearance *appearance, uint64_t now_ms,
                           uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireAppearance wire;
    Entry *entry;
    const AssetRegistry *registry;
    size_t length;
    int number, changed;

    if (host == NULL || to == NULL || appearance == NULL || out == NULL || appearance->entity < 0 || appearance->entity > 255 ||
        appearance->index < 0 || appearance->index > 65535 || appearance->body < 0 || appearance->body > 255 ||
        appearance->skin < 0 || appearance->skin > 255 || appearance->scale < 0 || appearance->scale > 255)
        return 0;
    entry = scene_entry(host, to, now_ms);
    /* A client that did not name the feature has not told the host that it reads the packet. */
    if (entry == NULL || !(entry->features & WIRE_FEATURE_APPEARANCE))
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.entity = (uint8_t)appearance->entity;
    wire.index = (uint16_t)appearance->index;
    wire.body = (uint8_t)appearance->body;
    wire.skin = (uint8_t)appearance->skin;
    if (!choose_parts(host, appearance->entity, appearance->body, appearance->variants, &wire.parts, &changed, NULL, 0))
        return 0;
    wire.has_parts = (uint8_t)changed;
    wire.scale = (uint8_t)appearance->scale;
    /* A key that is NULL or empty keeps the base file. */
    if (appearance->model != NULL && appearance->model[0] != 0) {
        registry = client_registry(host, to, ASSET_KIND_MODEL, now_ms, &entry);
        number = registry != NULL ? asset_registry_find_key(registry, appearance->model) : -1;
        if (number < 0)
            return 0;
        wire.model = (uint16_t)number;
    }
    if (appearance->texture != NULL && appearance->texture[0] != 0) {
        registry = client_registry(host, to, ASSET_KIND_TEXTURE, now_ms, &entry);
        number = registry != NULL ? asset_registry_find_key(registry, appearance->texture) : -1;
        if (number < 0)
            return 0;
        wire.texture = (uint16_t)number;
    }
    length = wire_appearance_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_SCENE, out, length, now_ms);
}

size_t host_set_camera(Host *host, const HostAddress *to, const HostCamera *camera, uint64_t now_ms,
                       uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireCamera wire;
    Entry *entry;
    size_t length;
    int i;

    if (host == NULL || to == NULL || camera == NULL || out == NULL || camera->kind < 0 || camera->kind > 255 ||
        camera->tenths < 0 || camera->tenths > 65535 || !bytes_ok(camera->color, 3))
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.kind = (uint8_t)camera->kind;
    wire.strength = camera->strength;
    wire.tenths = (uint16_t)camera->tenths;
    for (i = 0; i < 3; i++) {
        wire.color[i] = (uint8_t)camera->color[i];
        wire.pos[i] = camera->pos[i];
        wire.target[i] = camera->target[i];
    }
    length = wire_camera_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_SCENE, out, length, now_ms);
}

size_t host_set_world(Host *host, const HostAddress *to, const HostWorld *world, uint64_t now_ms,
                      uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireWorld wire;
    Entry *entry;
    size_t length;
    int i;

    if (host == NULL || to == NULL || world == NULL || out == NULL || world->part < 0 || world->part > 255 || world->tenths < 0 ||
        world->tenths > 65535 || (world->clear != 0 && world->clear != 1) || !bytes_ok(world->color, 4))
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.part = (uint8_t)world->part;
    wire.has_value = !world->clear;
    if (wire.has_value) {
        wire.tenths = (uint16_t)world->tenths;
        for (i = 0; i < 4; i++)
            wire.color[i] = (uint8_t)world->color[i];
        /* The value is a distance or an hour. A number outside the range of the wire goes to the writer as an error. */
        if (world->part == WIRE_WORLD_FOG) {
            if (!(world->value >= 0.0f && world->value < 65000.0f))
                return 0;
            wire.number = (uint16_t)(world->value + 0.5f);
        } else if (world->part == WIRE_WORLD_HOUR) {
            if (!(world->value >= 0.0f && world->value < WIRE_HOURS_PER_DAY))
                return 0;
            wire.number = (uint16_t)(world->value * 100.0f + 0.5f);
        }
    }
    length = wire_world_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_SCENE, out, length, now_ms);
}

size_t host_set_marker(Host *host, const HostAddress *to, const HostMarker *marker, uint64_t now_ms,
                       uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireMarker wire;
    Entry *entry;
    size_t length;
    int i;

    if (host == NULL || to == NULL || marker == NULL || out == NULL || marker->kind < 0 || marker->kind > 255 ||
        marker->slot < 0 || marker->slot > 255 || marker->tenths < 0 || marker->tenths > 65535 || !bytes_ok(marker->color, 3))
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.kind = (uint8_t)marker->kind;
    wire.slot = (uint8_t)marker->slot;
    wire.tenths = (uint16_t)marker->tenths;
    for (i = 0; i < 3; i++) {
        wire.place[i] = marker->place[i];
        wire.color[i] = (uint8_t)marker->color[i];
    }
    if (marker->text != NULL) {
        length = strlen(marker->text);
        if (length >= WIRE_MARKER_TEXT_SIZE)
            return 0;
        memcpy(wire.text, marker->text, length);
    }
    length = wire_marker_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_SCENE, out, length, now_ms);
}

size_t host_set_status(Host *host, const HostAddress *to, const HostStatus *status, uint64_t now_ms,
                       uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireStatus wire;
    Entry *entry;
    size_t length;

    if (host == NULL || to == NULL || status == NULL || out == NULL || status->slot < 0 || status->slot > 255 || status->status < 0 ||
        status->status > 65535 || status->seconds < 0)
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    wire.slot = (uint8_t)status->slot;
    wire.status = (uint16_t)status->status;
    wire.seconds = (uint32_t)status->seconds;
    length = wire_status_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_SCENE, out, length, now_ms);
}

size_t host_set_shop(Host *host, const HostAddress *to, const HostShop *shop, uint64_t now_ms, uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireShop wire;
    Entry *entry;
    size_t length;

    if (host == NULL || to == NULL || shop == NULL || out == NULL || shop->shop < 1 || shop->shop > 65535 || shop->part < 0 ||
        shop->part >= WIRE_SHOP_PARTS || shop->count < 0 || shop->count > WIRE_SHOP_PART_ROWS || (shop->count > 0 && shop->rows == NULL))
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.shop = (uint16_t)shop->shop;
    wire.part = (uint8_t)shop->part;
    wire.count = shop->count;
    if (shop->count > 0)
        memcpy(wire.rows, shop->rows, (size_t)shop->count * sizeof wire.rows[0]);
    length = wire_shop_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_SCENE, out, length, now_ms);
}

size_t host_set_team(Host *host, const HostAddress *to, const HostTeam *team, uint64_t now_ms, uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireTeam wire;
    Entry *entry;
    size_t length;

    if (host == NULL || to == NULL || team == NULL || out == NULL || team->team < 0 || team->team >= WIRE_TEAMS || team->part < 0 ||
        team->part >= WIRE_TEAM_PARTS || (team->has_value != 0 && team->has_value != 1))
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.team = (uint16_t)team->team;
    wire.part = (uint8_t)team->part;
    wire.has_value = team->has_value;
    if (team->has_value && team->part == WIRE_TEAM_BASE)
        memcpy(wire.base, team->base, sizeof wire.base);
    if (team->has_value && team->part == WIRE_TEAM_PRICE)
        wire.price = team->price;
    length = wire_team_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_SCENE, out, length, now_ms);
}

size_t host_set_entity_state(Host *host, const HostAddress *to, const HostEntityState *state, uint64_t now_ms, uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireEntityState wire;
    Entry *entry;
    size_t length;

    if (host == NULL || to == NULL || state == NULL || out == NULL || (state->entity != WIRE_LOOK_ITEM && state->entity != WIRE_LOOK_OBJECT) ||
        state->index < 0 || state->index >= WIRE_LOOK_INDEX_MAX || (state->game & ~(unsigned)WIRE_ENTITY_STATE_FLAGS) != 0)
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.entity = (uint8_t)state->entity;
    wire.index = (uint16_t)state->index;
    wire.own = state->own;
    wire.game = (uint8_t)state->game;
    length = wire_entity_state_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_SCENE, out, length, now_ms);
}

size_t host_set_mission(Host *host, const HostAddress *to, const HostMission *mission, uint64_t now_ms, uint8_t out[WIRE_GAME_PACKET_MAX])
{
    Entry *entry;
    size_t length;

    if (host == NULL || to == NULL || mission == NULL || out == NULL)
        return 0;
    entry = scene_entry(host, to, now_ms);
    length = entry != NULL ? wire_mission_write(out, WIRE_GAME_PACKET_MAX, mission) : 0;
    return length > 0 ? send_ready(host, entry, BUDGET_SCENE, out, length, now_ms) : 0;
}

static int style_fill(WireStyle *wire, const HostStyle *style)
{
    if (style == NULL) {
        wire->font = 0;
        wire->size = 16;
        wire->flags = 0;
        wire->alpha = 255;
        wire->box_alpha = 0;
        return 1;
    }
    if (style->font < 0 || style->font > 255 || style->size < 0 || style->size > 255 || style->flags < 0 ||
        style->flags > 65535 || style->alpha < 0 || style->alpha > 255 || style->box_alpha < 0 || style->box_alpha > 255)
        return 0;
    wire->font = (uint8_t)style->font;
    wire->size = (uint8_t)(style->size == 0 ? 16 : style->size);
    wire->flags = (uint16_t)style->flags;
    wire->alpha = (uint8_t)(style->alpha == 0 ? 255 : style->alpha);
    wire->box_alpha = (uint8_t)style->box_alpha;
    return 1;
}

size_t host_set_tag(Host *host, const HostAddress *to, const HostTag *tag, uint64_t now_ms,
                    uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireTag wire;
    Entry *entry;
    size_t length;
    int i;

    if (host == NULL || to == NULL || tag == NULL || out == NULL || tag->kind < 0 || tag->kind > 255 || tag->slot < 0 ||
        tag->slot > 65535 || tag->index < 0 || tag->index > 65535 || tag->tenths < 0 || tag->tenths > 65535 ||
        tag->near_units < 0 || tag->near_units > 255 || tag->far_units < 0 || tag->far_units > 255 || tag->cone < 0 ||
        tag->cone > 255 || tag->fade < 0 || tag->fade > 255 || tag->hidden < 0 || tag->hidden > 255 || !bytes_ok(tag->color, 3))
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.kind = (uint8_t)tag->kind;
    wire.slot = (uint16_t)tag->slot;
    wire.index = (uint16_t)tag->index;
    wire.tenths = (uint16_t)tag->tenths;
    wire.near_units = (uint8_t)tag->near_units;
    wire.far_units = (uint8_t)tag->far_units;
    wire.cone = (uint8_t)tag->cone;
    wire.fade = (uint8_t)tag->fade;
    wire.hidden = (uint8_t)tag->hidden;
    for (i = 0; i < 3; i++) {
        wire.place[i] = tag->place[i];
        wire.color[i] = (uint8_t)tag->color[i];
    }
    /* A clear (kind 0) has no style: the style of a tag that is set starts from the defaults. */
    if (tag->kind != WIRE_TAG_CLEAR && !style_fill(&wire.style, tag->style))
        return 0;
    if (tag->text != NULL) {
        length = strlen(tag->text);
        if (length >= WIRE_TAG_TEXT_SIZE)
            return 0;
        memcpy(wire.text, tag->text, length);
    }
    length = wire_tag_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_TAG, out, length, now_ms);
}

size_t host_show_tags(Host *host, const HostAddress *to, int first, int count, int hidden, uint64_t now_ms,
                      uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireTagShow wire;
    Entry *entry;
    size_t length;

    if (host == NULL || to == NULL || out == NULL || first < 0 || first > 65535 || count < 0 || count > 65535 ||
        hidden < 0 || hidden > 255)
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.first = (uint16_t)first;
    wire.count = (uint16_t)count;
    wire.hidden = (uint8_t)hidden;
    length = wire_tag_show_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_TAG, out, length, now_ms);
}

size_t host_set_text(Host *host, const HostAddress *to, const HostText *text, uint64_t now_ms,
                     uint8_t out[WIRE_GAME_PACKET_MAX])
{
    WireText wire;
    Entry *entry;
    size_t length;
    int i;

    if (host == NULL || to == NULL || text == NULL || out == NULL || text->kind < 0 || text->kind > 255 || text->tenths < 0 ||
        text->tenths > 65535 || !bytes_ok(text->color, 3))
        return 0;
    entry = scene_entry(host, to, now_ms);
    if (entry == NULL)
        return 0;
    memset(&wire, 0, sizeof wire);
    wire.kind = (uint8_t)text->kind;
    wire.tenths = (uint16_t)text->tenths;
    for (i = 0; i < 3; i++)
        wire.color[i] = (uint8_t)text->color[i];
    if (text->kind != WIRE_TEXT_CLEAR && !style_fill(&wire.style, text->style))
        return 0;
    if (text->text != NULL) {
        length = strlen(text->text);
        if (length >= WIRE_TEXT_TEXT_SIZE)
            return 0;
        memcpy(wire.text, text->text, length);
    }
    length = wire_text_write(out, WIRE_GAME_PACKET_MAX, &wire);
    return send_ready(host, entry, BUDGET_TEXT, out, length, now_ms);
}

/* ---- HTTP ---- */

static void reply_text(HostHttpReply *reply, int status, const char *text)
{
    size_t length = strlen(text);

    reply->status = status;
    reply->content_type = "text/plain";
    reply->body = malloc(length + 1);
    if (reply->body != NULL) {
        memcpy(reply->body, text, length);
        reply->body_length = length;
    }
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* The entry of a session header from the same IP, in the state READY. */
static Entry *session_entry(Host *host, const HostHttpRequest *request, uint64_t now_ms)
{
    uint8_t session[WIRE_SESSION_SIZE];
    int i;

    if (request->session == NULL || strlen(request->session) != SESSION_HEX)
        return NULL;
    for (i = 0; i < WIRE_SESSION_SIZE; i++) {
        int high = hex_digit(request->session[i * 2]), low = hex_digit(request->session[i * 2 + 1]);

        if (high < 0 || low < 0)
            return NULL;
        session[i] = (uint8_t)(high << 4 | low);
    }
    for (i = 0; i < HOST_MAX_ENTRIES; i++) {
        Entry *entry = &host->entries[i];

        if (entry->used && entry->state == HOST_STATE_READY && !too_old(entry, now_ms) &&
            same_ip(&entry->address, &request->from) && memcmp(entry->session, session, WIRE_SESSION_SIZE) == 0)
            return entry;
    }
    return NULL;
}

/* Choose the mods for a client. A mod that the client cannot take is left out, unless it is
 * required: then the whole offer is "incompatible" and "reason" says why. Return the number of
 * mods, or -1. */
static int select_mods(const Host *host, const HostRequest *request, int *chosen, char reason[HOST_REASON_SIZE])
{
    /* Every client gets the records file, because the mods with records are required. */
    uint64_t total = host->catalog.records != NULL ? host->catalog.records->client.length : 0;
    int count = 0, m, f;

    for (m = 0; m < host->catalog.mod_count; m++) {
        const HostMod *mod = &host->catalog.mods[m];
        const char *why = NULL;

        if (mod->bytes > request->limits.mod)
            why = "is above the size limit of the client";
        else if (total + mod->bytes > request->limits.total)
            why = "does not fit in the total size of the client";
        else if (mod->sim && !request->maps)
            why = "needs a client that loads maps";
        for (f = 0; why == NULL && f < mod->file_count; f++) {
            if (mod->files[f].size > request->limits.file)
                why = "has a file above the limit of the client";
            else if (!(request->kinds & host_kind_of_path(mod->files[f].path)))
                why = "has a file type that the client cannot load";
            else if ((mod->files[f].needs & ~request->features) != 0)
                why = "has a model with bones that the client cannot draw";
        }
        if (why != NULL) {
            if (mod->required) {
                snprintf(reason, HOST_REASON_SIZE, "The mod %s %s.", mod->id, why);
                return -1;
            }
            continue;
        }
        chosen[count++] = m;
        total += mod->bytes;
    }
    return count;
}

static void http_offer(Host *host, const HostHttpRequest *request, Entry *entry, HostHttpReply *reply)
{
    HostRequest asked;
    int chosen[OFFER_MAX_MODS], count = 0, i;
    OfferStatus status = OFFER_STATUS_NONE;
    char reason[HOST_REASON_SIZE] = "";
    char *text;
    size_t length;

    if (request->body_length > HOST_REQUEST_MAX_BYTES) {
        reply_text(reply, 413, "request too big");
        return;
    }
    if (host_request_parse((const char *)request->body, request->body_length, &asked) != OFFER_ERR_NONE ||
        asked.api < 1) {
        reply_text(reply, 400, "bad request");
        return;
    }
    if (entry->decision == HOST_REFUSE) {
        status = OFFER_STATUS_INCOMPATIBLE;
        snprintf(reason, sizeof reason, "%s", entry->reason[0] != 0 ? entry->reason : "This server refuses this client.");
    } else if (entry->decision == HOST_ACCEPT) {
        count = select_mods(host, &asked, chosen, reason);
        if (count < 0) {
            count = 0;
            status = OFFER_STATUS_INCOMPATIBLE;
        } else if (count > 0) {
            int needed = 1;

            for (i = 0; i < count; i++)
                if (host->catalog.mods[chosen[i]].min_api > needed)
                    needed = host->catalog.mods[chosen[i]].min_api;
            /* A client with an older API cannot read the files of a newer one. It gets a clear reason, not a broken offer. */
            if (needed > asked.api) {
                count = 0;
                status = OFFER_STATUS_INCOMPATIBLE;
                snprintf(reason, sizeof reason, "This server needs OverRosa API %d. Update OverRosa to join.", needed);
            } else {
                status = OFFER_STATUS_OK;
            }
        }
    }
    {
        HostInfo info;
        HostDetail details[OFFER_MAX_DETAILS];
        const char *players[OFFER_MAX_PLAYERS];
        int k;

        memset(&info, 0, sizeof info);
        info.motd = host->motd;
        info.icon_sha256 = host->icon_sha256;
        info.icon_size = host->icon_size;
        /* Only text that the client reader takes goes into the offer. */
        for (k = 0; k < host->config.detail_count && k < OFFER_MAX_DETAILS && host->config.details != NULL; k++) {
            const HostDetail *d = &host->config.details[k];

            if (d->name != NULL && d->value != NULL && d->name[0] != 0 && strlen(d->name) < OFFER_DETAIL_NAME &&
                strlen(d->value) < OFFER_DETAIL_VALUE && host_text_ok(d->name) && host_text_ok(d->value))
                details[info.detail_count++] = *d;
        }
        info.details = details;
        for (k = 0; k < host->config.player_count && k < OFFER_MAX_PLAYERS && host->config.players != NULL; k++) {
            const char *name = host->config.players[k];

            if (name != NULL && name[0] != 0 && strlen(name) < OFFER_PLAYER_NAME && host_text_ok(name))
                players[info.player_count++] = name;
        }
        info.players = players;
        text = host_offer_write(&host->catalog, chosen, count, status, reason, host->config.plugins,
                                host->config.hide_plugins ? 0 : host->config.plugin_count, &info, &length);
    }
    if (text == NULL) {
        reply_text(reply, 500, "the offer does not fit");
        return;
    }
    entry->offered_mask = 0;
    for (i = 0; i < count; i++)
        entry->offered_mask |= 1u << chosen[i];
    entry->offered_version = host->catalog_version;
    reply->status = 200;
    reply->content_type = "application/json";
    reply->body = (unsigned char *)text;
    reply->body_length = length;
}

/* Say if a text is a hash: 64 small hex digits. */
static int hash_text_ok(const char *hash)
{
    size_t i;

    for (i = 0; i < 64; i++)
        if (!((hash[i] >= '0' && hash[i] <= '9') || (hash[i] >= 'a' && hash[i] <= 'f')))
            return 0;
    return 1;
}

/* POST /overrosa/v1/assets: the body holds one hash on each line. The answer joins the files: for each hash, in the
 * order of the request, 4 bytes (little endian) with the size of the file and then the bytes. A hash that the client
 * may not have, or too many bytes, fails the whole request. The client then asks for the files one by one. */
static void http_assets(Host *host, const HostHttpRequest *request, const Entry *entry, HostHttpReply *reply)
{
    const char *text = (const char *)request->body;
    size_t length = request->body_length, at = 0, total = 0;
    HostBatchItem *items;
    int count = 0;

    if (length == 0 || length > HOST_REQUEST_MAX_BYTES) {
        reply_text(reply, 400, "bad request");
        return;
    }
    items = calloc(CONTENT_BATCH_FILES, sizeof *items);
    if (items == NULL) {
        reply_text(reply, 500, "no memory");
        return;
    }
    while (at < length) {
        const HostMod *mod = NULL;
        const HostFile *file;
        HostBatchItem *item;
        char hash[65];
        int n;

        if (count >= CONTENT_BATCH_FILES || length - at < 64 || (at + 64 < length && text[at + 64] != '\n') ||
            (memcpy(hash, text + at, 64), hash[64] = 0, !hash_text_ok(hash))) {
            free(items);
            reply_text(reply, 400, "bad request");
            return;
        }
        file = host_catalog_find(&host->catalog, hash, &mod);
        if (file == NULL || entry->offered_version != host->catalog_version ||
            !(entry->offered_mask & (1u << (mod - host->catalog.mods)))) {
            free(items);
            reply_text(reply, 404, "not found");
            return;
        }
        item = &items[count++];
        n = snprintf(item->path, sizeof item->path, "%s/%s/%s", host->catalog.root, mod->folder, file->path);
        if (n < 0 || n >= (int)sizeof item->path) {
            free(items);
            reply_text(reply, 404, "not found");
            return;
        }
        item->max = host->config.limits.file;
        item->size = file->size;
        memcpy(item->sha256, hash, 65);
        total += 4 + (size_t)file->size;
        if (total > CONTENT_BATCH_BYTES) {
            free(items);
            reply_text(reply, 413, "the batch is too big");
            return;
        }
        /* A line break must have a hash after it. */
        if (at + 64 < length && at + 65 >= length) {
            free(items);
            reply_text(reply, 400, "bad request");
            return;
        }
        at += at + 64 < length ? 65 : 64;
    }
    reply->batch = items;
    reply->batch_count = count;
    reply->file_size = total;
    reply->pending = 1;
}

static void http_asset(Host *host, const char *hash, const Entry *entry, HostHttpReply *reply)
{
    const HostMod *mod = NULL;
    const HostFile *file;
    int length;

    if (host->icon_size > 0 && strcmp(hash, host->icon_sha256) == 0) {
        /* The image of the server: any client with a session can ask for it. */
        length = snprintf(reply->file_path, sizeof reply->file_path, "%s", host->icon_path);
        reply->file_max = OFFER_ICON_MAX;
        reply->file_size = host->icon_size;
    } else if (strcmp(hash, host->catalog.records_sha256) == 0 && entry->offered_version == host->catalog_version && entry->offered_mask != 0) {
        const ModBuildText *text = &host->catalog.records->client;

        reply->body = malloc(text->length);
        if (reply->body == NULL) {
            reply_text(reply, 500, "no memory");
            return;
        }
        memcpy(reply->body, text->bytes, text->length);
        reply->body_length = text->length;
        reply->status = 200;
        reply->content_type = "application/octet-stream";
        return;
    } else {
        file = host_catalog_find(&host->catalog, hash, &mod);
        if (file == NULL || entry->offered_version != host->catalog_version ||
            !(entry->offered_mask & (1u << (mod - host->catalog.mods)))) {
            reply_text(reply, 404, "not found");
            return;
        }
        length = snprintf(reply->file_path, sizeof reply->file_path, "%s/%s/%s", host->catalog.root, mod->folder,
                          file->path);
        reply->file_max = host->config.limits.file;
        reply->file_size = file->size;
    }
    if (length < 0 || length >= (int)sizeof reply->file_path) {
        reply_text(reply, 404, "not found");
        return;
    }
    memcpy(reply->file_sha256, hash, 64);
    reply->file_sha256[64] = 0;
    reply->pending = 1;
}

void host_http_finish(const Host *host, HostHttpReply *reply)
{
    unsigned char *data;
    char check[65];
    size_t size = 0;

    if (!reply->pending)
        return;
    reply->pending = 0;
    if (reply->batch != NULL) {
        unsigned char *body = malloc(reply->file_size > 0 ? reply->file_size : 1);
        size_t used = 0;
        int i;

        for (i = 0; body != NULL && i < reply->batch_count; i++) {
            const HostBatchItem *item = &reply->batch[i];
            size_t got = 0;
            unsigned char *bytes = host->config.fs->read_file(host->config.fs->context, item->path, item->max, &got);

            if (bytes != NULL) {
                sha256_buffer(bytes, got, check);
                if (got == item->size && strcmp(check, item->sha256) == 0 && used + 4 + got <= reply->file_size) {
                    body[used] = (unsigned char)got;
                    body[used + 1] = (unsigned char)(got >> 8);
                    body[used + 2] = (unsigned char)(got >> 16);
                    body[used + 3] = (unsigned char)(got >> 24);
                    memcpy(body + used + 4, bytes, got);
                    used += 4 + got;
                    free(bytes);
                    continue;
                }
                free(bytes);
            }
            free(body);
            body = NULL;
        }
        free(reply->batch);
        reply->batch = NULL;
        if (body == NULL || used != reply->file_size) {
            free(body);
            reply_text(reply, 404, "the file changed");
            return;
        }
        reply->status = 200;
        reply->content_type = "application/octet-stream";
        reply->body = body;
        reply->body_length = used;
        return;
    }
    data = host->config.fs->read_file(host->config.fs->context, reply->file_path, reply->file_max, &size);
    if (data == NULL) {
        reply_text(reply, 404, "not found");
        return;
    }
    sha256_buffer(data, size, check);
    if (size != reply->file_size || strcmp(check, reply->file_sha256) != 0) {
        free(data);
        reply_text(reply, 404, "the file changed");
        return;
    }
    reply->status = 200;
    reply->content_type = "application/octet-stream";
    reply->body = data;
    reply->body_length = size;
}

void host_http(Host *host, const HostHttpRequest *request, uint64_t now_ms, HostHttpReply *reply)
{
    host_http_prepare(host, request, now_ms, reply);
    host_http_finish(host, reply);
}

void host_http_prepare(Host *host, const HostHttpRequest *request, uint64_t now_ms, HostHttpReply *reply)
{
    static const char offer_path[] = "/overrosa/v1/offer";
    static const char asset_prefix[] = "/overrosa/v1/asset/";
    static const char assets_path[] = "/overrosa/v1/assets";
    Entry *entry;

    memset(reply, 0, sizeof *reply);
    if (request->method == NULL || request->path == NULL) {
        reply_text(reply, 400, "bad request");
        return;
    }
    if (strcmp(request->path, offer_path) == 0) {
        if (strcmp(request->method, "POST") != 0) {
            reply_text(reply, 405, "method not allowed");
            return;
        }
        entry = session_entry(host, request, now_ms);
        if (entry == NULL) {
            reply_text(reply, 403, "forbidden");
            return;
        }
        entry->last_ms = now_ms;
        http_offer(host, request, entry, reply);
        return;
    }
    if (strcmp(request->path, assets_path) == 0) {
        if (strcmp(request->method, "POST") != 0) {
            reply_text(reply, 405, "method not allowed");
            return;
        }
        entry = session_entry(host, request, now_ms);
        if (entry == NULL) {
            reply_text(reply, 403, "forbidden");
            return;
        }
        entry->last_ms = now_ms;
        http_assets(host, request, entry, reply);
        return;
    }
    if (strncmp(request->path, asset_prefix, sizeof asset_prefix - 1) == 0) {
        const char *hash = request->path + sizeof asset_prefix - 1;
        size_t i;

        if (strcmp(request->method, "GET") != 0) {
            reply_text(reply, 405, "method not allowed");
            return;
        }
        entry = session_entry(host, request, now_ms);
        if (entry == NULL) {
            reply_text(reply, 403, "forbidden");
            return;
        }
        if (strlen(hash) != 64) {
            reply_text(reply, 404, "not found");
            return;
        }
        for (i = 0; i < 64; i++)
            if (!((hash[i] >= '0' && hash[i] <= '9') || (hash[i] >= 'a' && hash[i] <= 'f'))) {
                reply_text(reply, 404, "not found");
                return;
            }
        entry->last_ms = now_ms;
        http_asset(host, hash, entry, reply);
        return;
    }
    reply_text(reply, 404, "not found");
}
