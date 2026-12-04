/* The join of the client to a server, seen from the OverRosa side. See join_flow.h. */
#include "join_flow.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_cache.h"

#define OFFER_MAX_TEXT (256 * 1024)

int join_flow_start(JoinFlow *flow, const JoinHooks *hooks, const char *server_host, int enabled)
{
    memset(flow, 0, sizeof *flow);
    flow->failed_mod = flow->failed_file = -1;
    if (hooks == NULL || hooks->send_udp == NULL || hooks->sleep_ms == NULL || hooks->fetch_io == NULL ||
        hooks->client_name == NULL || server_host == NULL || strlen(server_host) >= JOIN_HOST_SIZE)
        return 0;
    flow->hooks = *hooks;
    if (flow->hooks.url_io != NULL && flow->hooks.url_policy.trusted == NULL)
        flow->hooks.url_policy.trusted = url_default_trusted(&flow->hooks.url_policy.trusted_count);
    strcpy(flow->server_host, server_host);
    flow->state = enabled ? JOIN_WAITING : JOIN_OFF;
    return 1;
}

void join_flow_end(JoinFlow *flow)
{
    if (flow->have_offer) {
        session_leave();
        offer_free(&flow->offer);
        flow->have_offer = 0;
    }
    flow->state = JOIN_OFF;
}

static void fail(JoinFlow *flow, JoinState state, const char *text)
{
    flow->state = state;
    snprintf(flow->error, sizeof flow->error, "%s", text);
}

static void hex_text(const uint8_t *bytes, size_t count, char *out)
{
    static const char digits[] = "0123456789abcdef";
    size_t i;

    for (i = 0; i < count; i++) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 15];
    }
    out[count * 2] = 0;
}

int join_flow_packet(JoinFlow *flow, int from_server, const uint8_t *packet, size_t length)
{
    int type = wire_type(packet, length);
    WireRing ring;
    WireAnswer answer;

    if (type == WIRE_TYPE_ANSWER)
        return 1;
    if (type != WIRE_TYPE_RING)
        return 0;
    if (!from_server || !wire_ring_read(packet, length, &ring) || ring.http_port == 0)
        return 1;
    if (flow->state == JOIN_ANSWERED && ring.number == flow->ring.number &&
        memcmp(ring.session, flow->ring.session, WIRE_SESSION_SIZE) == 0) {
        /* The host rings again: the answer may have been lost. */
        flow->hooks.send_udp(flow->hooks.context, flow->answer, WIRE_ANSWER_SIZE);
        return 1;
    }
    if (flow->state != JOIN_WAITING)
        return 1;
    flow->ring = ring;
    memset(&answer, 0, sizeof answer);
    answer.api = ring.api < WIRE_API ? ring.api : WIRE_API;
    memcpy(answer.client, flow->hooks.client_version, 3);
    answer.flags = (uint8_t)((flow->hooks.can_load_maps ? WIRE_ANSWER_CAN_LOAD_MAPS : 0) |
                             (flow->hooks.reads_game_packets ? WIRE_ANSWER_GAME_PACKETS : 0));
    answer.number = ring.number;
    memcpy(answer.session, ring.session, WIRE_SESSION_SIZE);
    wire_answer_write(flow->answer, &answer);
    hex_text(ring.session, WIRE_SESSION_SIZE, flow->session);
    flow->state = JOIN_ANSWERED;
    flow->hooks.send_udp(flow->hooks.context, flow->answer, WIRE_ANSWER_SIZE);
    return 1;
}

void join_flow_game_reply(JoinFlow *flow)
{
    if (flow->state == JOIN_WAITING)
        flow->state = JOIN_VANILLA;
}

int join_flow_join_allowed(const JoinFlow *flow)
{
    switch (flow->state) {
    case JOIN_OFF:
    case JOIN_WAITING:
    case JOIN_NONE:
    case JOIN_READY:
    case JOIN_VANILLA:
        return 1;
    default:
        return 0;
    }
}

int join_flow_request_text(const JoinFlow *flow, char *out, size_t size)
{
    int n = snprintf(out, size,
                     "{\"api\":1,\"client\":\"%s\",\"limits\":{\"file\":%u,\"mod\":%u,\"total\":%llu,"
                     "\"texture_pixels\":4096,\"sound_seconds\":30},\"kinds\":{\"texture\":[\"png\"],"
                     "\"sound\":[\"wav\"],\"model\":[\"csm\"],\"map\":[\"sbc\",\"sbb\",\"sbl\"]},\"maps\":%s}",
                     flow->hooks.client_name, (unsigned)flow->hooks.limits.file, (unsigned)flow->hooks.limits.mod,
                     (unsigned long long)flow->hooks.limits.total, flow->hooks.can_load_maps ? "true" : "false");

    return n > 0 && (size_t)n < size ? n : 0;
}

/* The name of the client goes into JSON, so it must have only plain characters. */
static int name_ok(const char *name)
{
    size_t i, length = strlen(name);

    if (length == 0 || length > 32)
        return 0;
    for (i = 0; i < length; i++)
        if ((unsigned char)name[i] < 0x20 || (unsigned char)name[i] > 0x7e || name[i] == '"' || name[i] == '\\')
            return 0;
    return 1;
}

/* Get the image of the server, so the consent screen can show it. The server image is not needed to join:
 * a failure only means that the screen shows no image. */
static void fetch_icon(JoinFlow *flow)
{
    FetchResult result;

    flow->icon_ready = 0;
    if (!flow->offer.has_icon)
        return;
    if (cache_verify(flow->offer.icon_sha256, flow->offer.icon_size)) {
        flow->icon_ready = 1;
        return;
    }
    if (fetch_asset(flow->hooks.fetch_io, flow->server_host, flow->ring.http_port, flow->session, flow->offer.icon_sha256,
                    flow->offer.icon_size, OFFER_ICON_MAX, FETCH_OFFER_MS, flow->hooks.cancel, flow->hooks.cancel_user,
                    &result) != FETCH_OK)
        return;
    flow->icon_ready = cache_store(flow->offer.icon_sha256, result.body, result.length);
    fetch_result_free(&result);
}

static int is_busy(FetchError error, const FetchResult *result)
{
    return error == FETCH_ERR_HTTP && result->status == 503;
}

/* The player stopped while the client waited for a busy host. */
static int busy_cancel(JoinFlow *flow)
{
    return flow->hooks.cancel != NULL && flow->hooks.cancel(flow->hooks.cancel_user, 0, 0) != 0;
}

JoinState join_flow_get_offer(JoinFlow *flow)
{
    char request[1024];
    FetchResult result;
    FetchError error = FETCH_ERR_REQUEST;
    int attempt, busy = 0;
    OfferError parsed;

    if (flow->state != JOIN_ANSWERED)
        return flow->state;
    if (!name_ok(flow->hooks.client_name) || !join_flow_request_text(flow, request, sizeof request)) {
        fail(flow, JOIN_FAILED, "The client cannot make the request for the offer.");
        return flow->state;
    }
    for (attempt = 0; attempt < JOIN_OFFER_RETRIES; attempt++) {
        error = fetch_offer(flow->hooks.fetch_io, flow->server_host, flow->ring.http_port, flow->session, request,
                            OFFER_MAX_TEXT, flow->hooks.cancel, flow->hooks.cancel_user, &result);
        if (error == FETCH_OK)
            break;
        /* 403: the host does not know the session. The answer may be lost. Send it again and ask again. */
        if (error == FETCH_ERR_HTTP && result.status == 403) {
            flow->hooks.send_udp(flow->hooks.context, flow->answer, WIRE_ANSWER_SIZE);
            flow->hooks.sleep_ms(flow->hooks.context, 150);
            continue;
        }
        /* 503: the host has too many connections now. The tries for it are counted apart. */
        if (is_busy(error, &result) && busy < JOIN_BUSY_RETRIES && !busy_cancel(flow)) {
            busy++;
            attempt--;
            flow->hooks.sleep_ms(flow->hooks.context, JOIN_BUSY_WAIT_MS);
            continue;
        }
        break;
    }
    if (error == FETCH_ERR_CANCELED) {
        fail(flow, JOIN_FAILED, "Canceled.");
        return flow->state;
    }
    if (error != FETCH_OK) {
        char text[JOIN_ERROR_SIZE];

        snprintf(text, sizeof text, "Cannot get the list of files from the server: %s.", fetch_error_text(error));
        fail(flow, JOIN_FAILED, text);
        return flow->state;
    }
    parsed = offer_parse((const char *)result.body, result.length, &flow->hooks.limits, &flow->offer);
    fetch_result_free(&result);
    if (parsed != OFFER_ERR_NONE) {
        char text[JOIN_ERROR_SIZE];

        snprintf(text, sizeof text, "The list of files from the server is not valid: %s.", offer_error_text(parsed));
        fail(flow, JOIN_FAILED, text);
        return flow->state;
    }
    flow->have_offer = 1;
    fetch_icon(flow);
    if (flow->offer.status == OFFER_STATUS_NONE) {
        flow->state = JOIN_NONE;
    } else if (flow->offer.status == OFFER_STATUS_INCOMPATIBLE) {
        fail(flow, JOIN_INCOMPATIBLE, flow->offer.reason);
    } else {
        flow->state = JOIN_CONSENT;
    }
    return flow->state;
}

typedef struct Progress {
    JoinFlow *flow;
    uint64_t before;
    uint64_t total;
    int file;
    int (*user)(void *, uint64_t, uint64_t, int);
    void *user_data;
} Progress;

static int on_progress(void *context, size_t got, size_t total)
{
    Progress *p = context;

    (void)total;
    if (p->user == NULL)
        return 0;
    return p->user(p->user_data, p->before + got, p->total, p->file);
}

#define MAX_NEEDS (OFFER_MAX_MODS * OFFER_MAX_FILES)

int join_flow_allow_host(JoinFlow *flow, const char *host)
{
    char url[URL_HOST_MAX + 16], plain[URL_HOST_MAX + 1];
    int i;

    if (host == NULL || strlen(host) > URL_HOST_MAX)
        return 0;
    snprintf(url, sizeof url, "https://%s/", host);
    if (!url_host_of(url, plain) || strcmp(plain, host) != 0)
        return 0;
    for (i = 0; i < flow->allowed_count; i++)
        if (strcmp(flow->allowed[i], host) == 0)
            return 1;
    if (flow->allowed_count >= JOIN_MAX_ALLOWED)
        return 0;
    strcpy(flow->allowed[flow->allowed_count++], host);
    return 1;
}

/* The policy of this join: the default hosts and the hosts that the player allowed. */
static void make_policy(const JoinFlow *flow, UrlPolicy *policy, const char **names)
{
    int i;

    *policy = flow->hooks.url_policy;
    for (i = 0; i < flow->allowed_count; i++)
        names[i] = flow->allowed[i];
    policy->allowed = names;
    policy->allowed_count = flow->allowed_count;
}

int join_flow_sources(const JoinFlow *flow, const SessionChoice *choice, JoinSource *out, int max)
{
    const char *names[JOIN_MAX_ALLOWED];
    SessionNeed *needs;
    UrlPolicy policy;
    int last[JOIN_MAX_SOURCES];
    int count, found = 0, i, u, k;

    if (flow->hooks.url_io == NULL || !flow->have_offer || choice == NULL || max < 1 || max > JOIN_MAX_SOURCES)
        return 0;
    needs = malloc(sizeof *needs * MAX_NEEDS);
    if (needs == NULL)
        return 0;
    count = session_missing(&flow->offer, choice, needs, MAX_NEEDS, NULL);
    make_policy(flow, &policy, names);
    for (i = 0; i < count && i < MAX_NEEDS; i++) {
        const OfferFile *file = &flow->offer.mods[needs[i].mod].files[needs[i].file];

        for (u = 0; u < file->url_count; u++) {
            char host[URL_HOST_MAX + 1];

            if (!url_host_of(file->urls[u], host) || url_host_allowed(&policy, host))
                continue;
            for (k = 0; k < found && strcmp(out[k].host, host) != 0; k++)
                ;
            if (k == found) {
                if (found == max)
                    continue;
                memset(&out[found], 0, sizeof out[found]);
                strcpy(out[found].host, host);
                last[found] = -1;
                found++;
            }
            if (last[k] != i) {
                last[k] = i;
                out[k].files++;
                out[k].bytes += file->size;
            }
        }
    }
    free(needs);
    return found;
}

/* Try the addresses of a file one after the other. An address that the rules do not allow, or that fails,
 * is skipped: the caller then asks the server itself. Only the stop of the player ends the tries. The
 * session token never goes to these addresses (the UrlIo has no way to send it). */
static FetchError fetch_from_urls(JoinFlow *flow, const OfferFile *file, Progress *p, FetchResult *result)
{
    const char *names[JOIN_MAX_ALLOWED];
    UrlPolicy policy;
    int u;

    if (flow->hooks.url_io == NULL)
        return FETCH_ERR_REQUEST;
    make_policy(flow, &policy, names);
    for (u = 0; u < file->url_count; u++) {
        FetchError error = url_fetch_file(flow->hooks.url_io, &policy, file->urls[u], file->sha256, file->size,
                                          flow->hooks.limits.file, FETCH_FILE_MS, on_progress, p, result);

        if (error == FETCH_OK || error == FETCH_ERR_CANCELED)
            return error;
    }
    return FETCH_ERR_REQUEST;
}

static JoinState download_files(JoinFlow *flow, const SessionChoice *choice, SessionNeed *needs,
                                int (*progress)(void *user, uint64_t done, uint64_t total, int file), void *progress_user)
{
    /* The work of this function ends when every file is in the cache. The session starts in join_flow_activate. */
    uint64_t total = 0, done = 0;
    int count, i;
    Progress p;

    if (flow->state != JOIN_CONSENT || !flow->have_offer)
        return flow->state;
    flow->failed_mod = flow->failed_file = -1;
    flow->error[0] = 0;
    flow->files_ready = 0;
    if (choice == NULL || !session_choice_ok(&flow->offer, choice)) {
        snprintf(flow->error, sizeof flow->error, "A mod that the server requires is not chosen.");
        return flow->state;
    }
    flow->choice = *choice;
    count = session_missing(&flow->offer, &flow->choice, needs, MAX_NEEDS, &total);
    if (count < 0 || count > MAX_NEEDS) {
        snprintf(flow->error, sizeof flow->error, "The list of files is too long.");
        return flow->state;
    }
    if (total > 0 && !cache_has_room(total)) {
        snprintf(flow->error, sizeof flow->error, "There is not enough free space on the disk for the files of this server.");
        return flow->state;
    }
    p.flow = flow;
    p.total = total;
    p.user = progress;
    p.user_data = progress_user;
    for (i = 0; i < count; i++) {
        const OfferFile *file = &flow->offer.mods[needs[i].mod].files[needs[i].file];
        FetchResult result;
        FetchError error;

        p.before = done;
        p.file = i;
        error = fetch_from_urls(flow, file, &p, &result);
        if (error != FETCH_OK && error != FETCH_ERR_CANCELED) {
            int busy = 0;

            for (;;) {
                error = fetch_asset(flow->hooks.fetch_io, flow->server_host, flow->ring.http_port, flow->session,
                                    file->sha256, file->size, flow->hooks.limits.file, FETCH_FILE_MS, on_progress, &p,
                                    &result);
                if (!is_busy(error, &result) || busy >= JOIN_BUSY_RETRIES)
                    break;
                if (busy_cancel(flow)) {
                    error = FETCH_ERR_CANCELED;
                    break;
                }
                busy++;
                flow->hooks.sleep_ms(flow->hooks.context, JOIN_BUSY_WAIT_MS);
            }
        }
        if (error == FETCH_OK) {
            int stored = cache_store(file->sha256, result.body, result.length);

            fetch_result_free(&result);
            if (!stored) {
                snprintf(flow->error, sizeof flow->error, "Cannot save %s in the cache.", file->path);
                flow->failed_mod = needs[i].mod;
                flow->failed_file = needs[i].file;
                return flow->state;
            }
        } else {
            if (error == FETCH_ERR_CANCELED)
                snprintf(flow->error, sizeof flow->error, "Canceled.");
            else
                snprintf(flow->error, sizeof flow->error, "A file from this server failed (%s): %s.", file->path,
                         fetch_error_text(error));
            flow->failed_mod = needs[i].mod;
            flow->failed_file = needs[i].file;
            return flow->state;
        }
        done += file->size;
    }
    flow->files_ready = 1;
    return flow->state;
}

JoinState join_flow_download_files(JoinFlow *flow, const SessionChoice *choice,
                                   int (*progress)(void *user, uint64_t done, uint64_t total, int file),
                                   void *progress_user)
{
    /* The list of missing files is big (the limits of the offer), so it is not on the stack. */
    SessionNeed *needs = malloc(sizeof *needs * MAX_NEEDS);
    JoinState state;

    if (needs == NULL) {
        snprintf(flow->error, sizeof flow->error, "No memory.");
        return flow->state;
    }
    state = download_files(flow, choice, needs, progress, progress_user);
    free(needs);
    return state;
}

JoinState join_flow_activate(JoinFlow *flow)
{
    if (flow->state != JOIN_CONSENT || !flow->have_offer || !flow->files_ready)
        return flow->state;
    if (session_activate(&flow->offer, &flow->choice) < 0) {
        snprintf(flow->error, sizeof flow->error, "The files of the server could not be put in use.");
        flow->files_ready = 0;
        return flow->state;
    }
    session_trim_cache(&flow->offer, &flow->choice);
    flow->state = JOIN_READY;
    return flow->state;
}

JoinState join_flow_download(JoinFlow *flow, const SessionChoice *choice,
                             int (*progress)(void *user, uint64_t done, uint64_t total, int file), void *progress_user)
{
    join_flow_download_files(flow, choice, progress, progress_user);
    return join_flow_activate(flow);
}

int join_flow_continue_without_files(JoinFlow *flow)
{
    int m;

    if (flow->state != JOIN_CONSENT || !flow->have_offer)
        return 0;
    for (m = 0; m < flow->offer.mod_count; m++)
        if (flow->offer.mods[m].required)
            return 0;
    session_leave();
    flow->files_ready = 0;
    flow->error[0] = 0;
    flow->state = JOIN_NONE;
    return 1;
}

void join_flow_abort(JoinFlow *flow, const char *text)
{
    session_leave();
    flow->files_ready = 0;
    fail(flow, JOIN_FAILED, text);
}

int join_flow_icon_path(const JoinFlow *flow, char *out, size_t size)
{
    if (!flow->have_offer || !flow->offer.has_icon || !flow->icon_ready)
        return 0;
    return cache_path(flow->offer.icon_sha256, out, size);
}
