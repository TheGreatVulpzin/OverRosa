/* The join of the client to a server, seen from the OverRosa side. See join_flow.h. */
#include "join_flow.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_cache.h"
#include "asset_core.h"
#include "media_check.h"

#define OFFER_MAX_TEXT CONTENT_OFFER_MAX_BYTES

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
        flow->hooks.send_udp(flow->hooks.context, flow->answer, flow->answer_size);
        return 1;
    }
    if (flow->state != JOIN_WAITING)
        return 1;
    flow->ring = ring;
    memset(&answer, 0, sizeof answer);
    answer.wire_api = ring.wire_api < WIRE_API ? ring.wire_api : WIRE_API;
    flow->api = answer.wire_api;
    memcpy(answer.client, flow->hooks.client_version, 3);
    answer.flags = (uint8_t)((flow->hooks.can_load_maps ? WIRE_ANSWER_CAN_LOAD_MAPS : 0) |
                             (flow->hooks.reads_game_packets ? WIRE_ANSWER_GAME_PACKETS : 0));
    answer.number = ring.number;
    memcpy(answer.session, ring.session, WIRE_SESSION_SIZE);
    /* The features that this client reads. */
    answer.features = flow->hooks.reads_game_packets ? (WIRE_FEATURE_APPEARANCE | WIRE_FEATURE_STATE_ACK) : 0;
    flow->answer_size = wire_answer_write(flow->answer, sizeof flow->answer, &answer);
    hex_text(ring.session, WIRE_SESSION_SIZE, flow->session);
    flow->state = JOIN_ANSWERED;
    flow->hooks.send_udp(flow->hooks.context, flow->answer, flow->answer_size);
    return 1;
}

void join_flow_game_reply(JoinFlow *flow)
{
    if (flow->state == JOIN_WAITING)
        flow->state = JOIN_VANILLA;
}

int join_flow_api(const JoinFlow *flow)
{
    return (flow->state == JOIN_READY || flow->state == JOIN_NONE) ? flow->api : 0;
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
                     "{\"api\":%d,\"client\":\"%s\",\"limits\":{\"file\":%u,\"mod\":%u,\"total\":%llu,"
                     "\"texture_pixels\":4096,\"sound_seconds\":%d},\"kinds\":{\"texture\":[\"png\",\"dds\"],"
                     "\"sound\":[\"wav\",\"ogg\"],\"model\":[\"csm\"],\"map\":[\"sbc\",\"sbb\",\"sbl\"]},"
                     "\"features\":[\"skin\",\"clip\",\"spring\"],\"maps\":%s}",
                     ASSET_API, flow->hooks.client_name, (unsigned)flow->hooks.limits.file, (unsigned)flow->hooks.limits.mod,
                     (unsigned long long)flow->hooks.limits.total, MEDIA_SOUND_MAX_SECONDS, flow->hooks.can_load_maps ? "true" : "false");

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
            flow->hooks.send_udp(flow->hooks.context, flow->answer, flow->answer_size);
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

/* The progress of all the workers. A worker adds its finished bytes to its own slot, so no slot has two writers. */
typedef struct Shared {
    JoinFlow *flow;
    const SessionNeed *needs;
    uint64_t total;
    int (*user)(void *, uint64_t, uint64_t, int);
    void *user_data;
    int job_count;
    int worker_count;
    /* Set by the first worker that fails. The others stop at their next job. */
    volatile int stop;
    unsigned long done[CONTENT_DOWNLOAD_THREADS];
    unsigned long partial[CONTENT_DOWNLOAD_THREADS];
    /* The first failure of each worker: the index in "needs" (-1: none), and the text. */
    int failed[CONTENT_DOWNLOAD_THREADS];
    char error[CONTENT_DOWNLOAD_THREADS][JOIN_ERROR_SIZE];
} Shared;

typedef struct Progress {
    Shared *shared;
    int worker;
    int file;
} Progress;

static int on_progress(void *context, size_t got, size_t total)
{
    Progress *p = context;
    Shared *sh = p->shared;
    uint64_t sum = 0;
    int w;

    (void)total;
    sh->partial[p->worker] = (unsigned long)got;
    if (sh->user == NULL)
        return 0;
    for (w = 0; w < sh->worker_count; w++)
        sum += (uint64_t)sh->done[w] + sh->partial[w];
    return sh->user(sh->user_data, sum, sh->total, p->file);
}

#define MAX_NEEDS (OFFER_MAX_MODS * OFFER_MAX_FILES + 1)

/* Try the addresses of a file one after the other. An address that the rules do not allow (a host that is not
 * a trusted one), or that fails, is skipped: the caller then asks the server itself. Only the stop of the player
 * ends the tries. The session token never goes to these addresses (the UrlIo has no way to send it). */
static FetchError fetch_from_urls(JoinFlow *flow, const OfferFile *file, Progress *p, FetchResult *result)
{
    const UrlPolicy *policy = &flow->hooks.url_policy;
    int u;

    if (flow->hooks.url_io == NULL)
        return FETCH_ERR_REQUEST;
    for (u = 0; u < file->url_count; u++) {
        FetchError error = url_fetch_file(flow->hooks.url_io, policy, file->urls[u], file->sha256, file->size,
                                          flow->hooks.limits.file, FETCH_FILE_MS, on_progress, p, result);

        if (error == FETCH_OK || error == FETCH_ERR_CANCELED)
            return error;
    }
    return FETCH_ERR_REQUEST;
}

/* A job is a run of files of "needs": one big file, one file with addresses, or many small files that one batch
 * request brings. */
typedef struct Job {
    int first;
    int count;
} Job;

/* The records file has its own request: a batch holds only files of the mods. */
static int batchable(const Offer *offer, const OfferFile *file)
{
    return file != &offer->records && file->url_count == 0 && file->size <= CONTENT_BATCH_SMALL_BYTES;
}

static int make_jobs(const Offer *offer, const SessionNeed *needs, int count, Job *jobs)
{
    int n = 0, i = 0;

    while (i < count) {
        const OfferFile *file = session_file(offer, needs[i]);
        Job *job = &jobs[n++];
        uint64_t bytes = 0;

        job->first = i;
        job->count = 1;
        if (batchable(offer, file)) {
            bytes = file->size + 4u;
            for (i++; i < count && job->count < CONTENT_BATCH_FILES; i++) {
                const OfferFile *next = session_file(offer, needs[i]);

                if (!batchable(offer, next) || bytes + next->size + 4u > CONTENT_BATCH_BYTES)
                    break;
                bytes += next->size + 4u;
                job->count++;
            }
        } else {
            i++;
        }
    }
    return n;
}

typedef struct Work {
    Shared *shared;
    const Job *jobs;
} Work;

static void note_failure(Shared *sh, int worker, int need, const char *text)
{
    if (sh->failed[worker] < 0) {
        sh->failed[worker] = need;
        snprintf(sh->error[worker], sizeof sh->error[worker], "%s", text);
    }
    sh->stop = 1;
}

static const char *store_failure(const OfferFile *file, char *text, size_t size)
{
    snprintf(text, size, "Cannot save %s in the cache.", file->path);
    return text;
}

/* Get one file: the addresses of the offer first, then the host (with the busy retries). */
static FetchError get_one(JoinFlow *flow, FetchLink *link, const OfferFile *file, Progress *p, FetchResult *result)
{
    FetchError error = fetch_from_urls(flow, file, p, result);
    int busy = 0;

    if (error == FETCH_OK || error == FETCH_ERR_CANCELED)
        return error;
    for (;;) {
        error = fetch_asset_on(flow->hooks.fetch_io, link, flow->server_host, flow->ring.http_port, flow->session,
                               file->sha256, file->size, flow->hooks.limits.file, FETCH_FILE_MS, on_progress, p, result);
        if (!is_busy(error, result) || busy >= JOIN_BUSY_RETRIES)
            return error;
        if (busy_cancel(flow))
            return FETCH_ERR_CANCELED;
        busy++;
        flow->hooks.sleep_ms(flow->hooks.context, JOIN_BUSY_WAIT_MS);
    }
}

static void fail_file(Shared *sh, int worker, int need, FetchError error)
{
    const OfferFile *file = session_file(&sh->flow->offer, sh->needs[need]);
    char text[JOIN_ERROR_SIZE];

    if (error == FETCH_ERR_CANCELED)
        snprintf(text, sizeof text, "Canceled.");
    else
        snprintf(text, sizeof text, "A file from this server failed (%s): %s.", file->path, fetch_error_text(error));
    note_failure(sh, worker, need, text);
}

/* Try one batch. Return 1 when every file of it is in the cache. On 0 the caller asks for the files one by one: an
 * old host has no batch call, and a host that is busy or that changed a file answers the single call better. */
static int get_batch(JoinFlow *flow, FetchLink *link, Shared *sh, int worker, const Job *job)
{
    const char *hashes[CONTENT_BATCH_FILES];
    uint32_t sizes[CONTENT_BATCH_FILES];
    FetchResult result;
    Progress p;
    int i;

    p.shared = sh;
    p.worker = worker;
    p.file = job->first;
    for (i = 0; i < job->count; i++) {
        const OfferFile *file = session_file(&flow->offer, sh->needs[job->first + i]);

        hashes[i] = file->sha256;
        sizes[i] = file->size;
    }
    if (fetch_assets(flow->hooks.fetch_io, link, flow->server_host, flow->ring.http_port, flow->session, hashes, sizes,
                     job->count, CONTENT_BATCH_BYTES + CONTENT_BATCH_FILES * 4u, FETCH_FILE_MS, on_progress, &p,
                     &result) != FETCH_OK)
        return 0;
    sh->partial[worker] = 0;
    for (i = 0; i < job->count; i++) {
        const OfferFile *file = session_file(&flow->offer, sh->needs[job->first + i]);
        const unsigned char *data;

        /* cache_store checks the hash, so a host that sends other bytes is not believed. */
        if (!split_assets(&result, sizes, job->count, i, &data) || !cache_store(file->sha256, data, file->size)) {
            /* The files before this one are stored. The caller repeats the rest one by one. */
            fetch_result_free(&result);
            return -(i + 1);
        }
        sh->done[worker] += file->size;
    }
    fetch_result_free(&result);
    return 1;
}

static void run_worker(void *argument, int worker)
{
    Work *work = argument;
    Shared *sh = work->shared;
    JoinFlow *flow = sh->flow;
    FetchLink link;
    int j;

    memset(&link, 0, sizeof link);
    sh->failed[worker] = -1;
    for (j = worker; j < sh->job_count && !sh->stop; j += sh->worker_count) {
        const Job *job = &work->jobs[j];
        int start = 0, i, batch = 0;

        if (job->count > 1) {
            batch = get_batch(flow, &link, sh, worker, job);
            if (batch == 1)
                continue;
            /* A part of the batch is stored: skip it. */
            start = batch < 0 ? -batch - 1 : 0;
        }
        for (i = start; i < job->count && !sh->stop; i++) {
            int need = job->first + i;
            const OfferFile *file = session_file(&flow->offer, sh->needs[need]);
            FetchResult result;
            FetchError error;
            Progress p;

            p.shared = sh;
            p.worker = worker;
            p.file = need;
            sh->partial[worker] = 0;
            error = get_one(flow, &link, file, &p, &result);
            sh->partial[worker] = 0;
            if (error != FETCH_OK) {
                fail_file(sh, worker, need, error);
                break;
            }
            if (!cache_store(file->sha256, result.body, result.length)) {
                char text[JOIN_ERROR_SIZE];

                note_failure(sh, worker, need, store_failure(file, text, sizeof text));
                fetch_result_free(&result);
                break;
            }
            fetch_result_free(&result);
            sh->done[worker] += file->size;
        }
    }
    fetch_link_close(flow->hooks.fetch_io, &link);
}

static JoinState download_files(JoinFlow *flow, const SessionChoice *choice, SessionNeed *needs, Job *jobs,
                                int (*progress)(void *user, uint64_t done, uint64_t total, int file), void *progress_user)
{
    /* The work of this function ends when every file is in the cache. The session starts in join_flow_activate. */
    uint64_t total = 0;
    int count, w, first_failed = -1, first_worker = -1;
    Shared *shared;
    Work work;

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
    shared = calloc(1, sizeof *shared);
    if (shared == NULL) {
        snprintf(flow->error, sizeof flow->error, "No memory.");
        return flow->state;
    }
    shared->flow = flow;
    shared->needs = needs;
    shared->total = total;
    shared->user = progress;
    shared->user_data = progress_user;
    shared->job_count = make_jobs(&flow->offer, needs, count, jobs);
    shared->worker_count = shared->job_count < CONTENT_DOWNLOAD_THREADS ? shared->job_count : CONTENT_DOWNLOAD_THREADS;
    if (shared->worker_count < 1)
        shared->worker_count = 1;
    for (w = 0; w < CONTENT_DOWNLOAD_THREADS; w++)
        shared->failed[w] = -1;
    work.shared = shared;
    work.jobs = jobs;
    if (shared->worker_count > 1 && flow->hooks.run_workers != NULL) {
        if (!flow->hooks.run_workers(flow->hooks.context, shared->worker_count, run_worker, &work)) {
            /* No thread started. One worker does all the jobs. */
            shared->worker_count = 1;
            run_worker(&work, 0);
        }
    } else {
        shared->worker_count = 1;
        run_worker(&work, 0);
    }
    for (w = 0; w < shared->worker_count; w++)
        if (shared->failed[w] >= 0 && (first_failed < 0 || shared->failed[w] < first_failed)) {
            first_failed = shared->failed[w];
            first_worker = w;
        }
    if (first_failed >= 0) {
        snprintf(flow->error, sizeof flow->error, "%s", shared->error[first_worker]);
        flow->failed_mod = needs[first_failed].mod;
        flow->failed_file = needs[first_failed].file;
        free(shared);
        return flow->state;
    }
    free(shared);
    flow->files_ready = 1;
    return flow->state;
}

JoinState join_flow_download_files(JoinFlow *flow, const SessionChoice *choice,
                                   int (*progress)(void *user, uint64_t done, uint64_t total, int file),
                                   void *progress_user)
{
    /* The list of missing files is big (the limits of the offer), so it is not on the stack. */
    SessionNeed *needs = malloc(sizeof *needs * MAX_NEEDS);
    Job *jobs = malloc(sizeof *jobs * MAX_NEEDS);
    JoinState state;

    if (needs == NULL || jobs == NULL) {
        free(needs);
        free(jobs);
        snprintf(flow->error, sizeof flow->error, "No memory.");
        return flow->state;
    }
    state = download_files(flow, choice, needs, jobs, progress, progress_user);
    free(needs);
    free(jobs);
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
