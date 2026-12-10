/* Tests of the HTTP client (src/client/overrosa/fetch.c) against fake servers. The fake server is a script of
 * chunks with delays, so a slow host, a host that sends too much, a bad hash, a wrong size and a host
 * that closes in the middle all run in a few milliseconds and the same way each time. It links only
 * fetch.c and sha256.c. Exit code 0 means that every check passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/overrosa/fetch.h"
#include "../../src/common/sha256.h"

static int checks, failures;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", name);
    }
}

/* ---- the fake server ---- */

enum { MAX_STEPS = 4096 };

typedef struct Step {
    unsigned delay;
    unsigned char *data;
    size_t length;
} Step;

typedef struct Fake {
    uint64_t clock;
    int connect_fails;
    Step steps[MAX_STEPS];
    int step_count;
    int step_pos;
    size_t step_offset;
    /* After the last step: 1 = the peer is silent, 0 = the peer closes the connection. */
    int silent_end;
    char sent[8192];
    size_t sent_length;
    size_t received;
    int opened, closed;
    int send_fails;
} Fake;

static Fake fake;

static void fake_reset(void)
{
    int i;

    for (i = 0; i < fake.step_count; i++)
        free(fake.steps[i].data);
    memset(&fake, 0, sizeof fake);
}

static void script_add(unsigned delay, const void *data, size_t length)
{
    Step *step;

    if (fake.step_count >= MAX_STEPS) {
        puts("the test script is too long");
        exit(2);
    }
    step = &fake.steps[fake.step_count++];

    step->delay = delay;
    step->data = malloc(length + 1);
    memcpy(step->data, data, length);
    step->length = length;
}

/* Put a whole response in the script, in chunks of "chunk" bytes with "delay" ms before each. */
static void script_response(const char *head, const void *body, size_t body_length, size_t chunk, unsigned delay)
{
    size_t head_length = strlen(head), total = head_length + body_length, at = 0;
    unsigned char *all = malloc(total + 1);

    memcpy(all, head, head_length);
    if (body_length > 0)
        memcpy(all + head_length, body, body_length);
    while (at < total) {
        size_t n = total - at < chunk ? total - at : chunk;

        script_add(delay, all + at, n);
        at += n;
    }
    free(all);
}

/* The head of an answer with a Content-Length. */
static void head_text(char *out, size_t size, int status, const char *extra, size_t length)
{
    snprintf(out, size, "HTTP/1.1 %d X\r\nContent-Type: application/octet-stream\r\n%sContent-Length: %u\r\nConnection: close\r\n\r\n",
             status, extra, (unsigned)length);
}

static void *io_open(void *context, const char *host, unsigned port, unsigned timeout_ms)
{
    (void)context;
    (void)host;
    (void)port;
    (void)timeout_ms;
    if (fake.connect_fails)
        return NULL;
    fake.opened++;
    return &fake;
}

static int io_send(void *connection, const void *data, size_t length)
{
    (void)connection;
    if (fake.send_fails)
        return -1;
    if (fake.sent_length + length < sizeof fake.sent) {
        memcpy(fake.sent + fake.sent_length, data, length);
        fake.sent_length += length;
        fake.sent[fake.sent_length] = 0;
    }
    return (int)length;
}

static int io_recv(void *connection, void *data, size_t length, unsigned timeout_ms)
{
    Step *step;
    size_t n;

    (void)connection;
    if (fake.step_pos >= fake.step_count) {
        if (fake.silent_end) {
            fake.clock += timeout_ms;
            return -1;
        }
        return 0;
    }
    step = &fake.steps[fake.step_pos];
    if (step->delay > timeout_ms) {
        fake.clock += timeout_ms;
        step->delay -= timeout_ms;
        return -1;
    }
    fake.clock += step->delay;
    step->delay = 0;
    n = step->length - fake.step_offset;
    if (n > length)
        n = length;
    memcpy(data, step->data + fake.step_offset, n);
    fake.step_offset += n;
    fake.received += n;
    if (fake.step_offset >= step->length) {
        fake.step_pos++;
        fake.step_offset = 0;
    }
    return (int)n;
}

static void io_close(void *connection)
{
    (void)connection;
    fake.closed++;
}

static uint64_t io_now(void *context)
{
    (void)context;
    return fake.clock;
}

static const FetchIo io = {NULL, io_open, io_send, io_recv, io_close, io_now};

/* ---- helpers ---- */

static const char session[] = "0123456789abcdef";

static FetchError get_file(const unsigned char *file, size_t file_length, FetchResult *result)
{
    char hash[65];

    sha256_buffer(file, file_length, hash);
    return fetch_asset(&io, "127.0.0.1", 4242, session, hash, (uint32_t)file_length, 1000000, 0, NULL, NULL, result);
}

static unsigned char sample[3000];

static void make_sample(void)
{
    size_t i;

    for (i = 0; i < sizeof sample; i++)
        sample[i] = (unsigned char)(i * 7 + 3);
}

/* ---- the tests ---- */

static void test_good(void)
{
    FetchResult result;
    char head[300], hash[65], path[100];
    FetchError error;
    size_t i;

    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample);
    script_response(head, sample, sizeof sample, 4096, 0);
    error = get_file(sample, sizeof sample, &result);
    check("good: ok", error == FETCH_OK);
    check("good: bytes", result.length == sizeof sample && memcmp(result.body, sample, sizeof sample) == 0);
    check("good: status", result.status == 200);
    check("good: a 0 byte after the body", result.body != NULL && result.body[sizeof sample] == 0);
    check("good: the connection closed", fake.opened == 1 && fake.closed == 1);
    sha256_buffer(sample, sizeof sample, hash);
    snprintf(path, sizeof path, "GET /overrosa/v1/asset/%s HTTP/1.1\r\n", hash);
    check("good: request line", strncmp(fake.sent, path, strlen(path)) == 0);
    check("good: session header", strstr(fake.sent, "X-OverRosa-Session: 0123456789abcdef\r\n") != NULL);
    check("good: host header", strstr(fake.sent, "Host: 127.0.0.1:4242\r\n") != NULL);
    check("good: close header", strstr(fake.sent, "Connection: close\r\n") != NULL);
    check("good: the request ends with a blank line", strstr(fake.sent, "\r\n\r\n") != NULL);
    fetch_result_free(&result);
    check("good: free clears", result.body == NULL && result.length == 0);

    /* one byte at a time: the head and the body come in pieces */
    fake_reset();
    script_response(head, sample, sizeof sample, 1, 0);
    check("pieces: ok", get_file(sample, sizeof sample, &result) == FETCH_OK && result.length == sizeof sample &&
                            memcmp(result.body, sample, sizeof sample) == 0);
    fetch_result_free(&result);

    /* an empty file */
    fake_reset();
    head_text(head, sizeof head, 200, "", 0);
    script_response(head, NULL, 0, 4096, 0);
    {
        char empty_hash[65];

        sha256_buffer("", 0, empty_hash);
        check("empty: ok", fetch_asset(&io, "127.0.0.1", 1, session, empty_hash, 0, 100, 0, NULL, NULL, &result) == FETCH_OK &&
                               result.length == 0 && result.body != NULL);
        fetch_result_free(&result);
    }

    /* header names with other case, extra headers */
    fake_reset();
    snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nX-Other: 1\r\ncontent-LENGTH:  %u \r\nServer: a\r\n\r\n", (unsigned)sizeof sample);
    script_response(head, sample, sizeof sample, 700, 0);
    check("headers: case and spaces", get_file(sample, sizeof sample, &result) == FETCH_OK);
    fetch_result_free(&result);
    fake_reset();
    snprintf(head, sizeof head, "HTTP/1.0 200 OK\r\nContent-Length: %u\r\n\r\n", (unsigned)sizeof sample);
    script_response(head, sample, sizeof sample, 700, 0);
    check("headers: HTTP/1.0", get_file(sample, sizeof sample, &result) == FETCH_OK);
    fetch_result_free(&result);
    (void)i;
}

static void test_head_errors(void)
{
    FetchResult result;
    char head[400];
    static const struct {
        const char *name;
        const char *text;
    } bad[] = {
        {"no length", "HTTP/1.1 200 OK\r\nServer: a\r\n\r\n"},
        {"chunked", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Length: 3000\r\n\r\n"},
        {"compressed", "HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\nContent-Length: 3000\r\n\r\n"},
        {"length twice", "HTTP/1.1 200 OK\r\nContent-Length: 3000\r\nContent-Length: 3000\r\n\r\n"},
        {"length negative", "HTTP/1.1 200 OK\r\nContent-Length: -1\r\n\r\n"},
        {"length with text", "HTTP/1.1 200 OK\r\nContent-Length: 30x0\r\n\r\n"},
        {"length with a plus", "HTTP/1.1 200 OK\r\nContent-Length: +3000\r\n\r\n"},
        {"length with a comma", "HTTP/1.1 200 OK\r\nContent-Length: 3000, 3000\r\n\r\n"},
        {"length empty", "HTTP/1.1 200 OK\r\nContent-Length:\r\n\r\n"},
        {"length too many digits", "HTTP/1.1 200 OK\r\nContent-Length: 99999999999999999999\r\n\r\n"},
        {"not HTTP", "ICY 200 OK\r\nContent-Length: 3000\r\n\r\n"},
        {"status short", "HTTP/1.1 20\r\nContent-Length: 3000\r\n\r\n"},
        {"status letters", "HTTP/1.1 2x0 OK\r\nContent-Length: 3000\r\n\r\n"},
        {"status 600", "HTTP/1.1 600 OK\r\nContent-Length: 3000\r\n\r\n"},
        {"header with no colon", "HTTP/1.1 200 OK\r\nBroken line\r\nContent-Length: 3000\r\n\r\n"},
        {"header starts with a colon", "HTTP/1.1 200 OK\r\n: x\r\nContent-Length: 3000\r\n\r\n"},
    };
    size_t i;
    FetchError error;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        char label[100];

        fake_reset();
        script_response(bad[i].text, sample, sizeof sample, 4096, 0);
        error = get_file(sample, sizeof sample, &result);
        snprintf(label, sizeof label, "head: %s is refused", bad[i].name);
        check(label, error == FETCH_ERR_HEADER && result.body == NULL);
        check("head: the connection is closed after a bad head", fake.closed == 1);
    }

    /* a head that never ends: 8 KB of headers */
    {
        char *big = malloc(FETCH_HEAD_MAX * 2);
        size_t n = (size_t)snprintf(big, FETCH_HEAD_MAX * 2, "HTTP/1.1 200 OK\r\n");

        while (n < FETCH_HEAD_MAX + 100)
            n += (size_t)snprintf(big + n, FETCH_HEAD_MAX * 2 - n, "X-Fill: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\r\n");
        fake_reset();
        script_add(0, big, n);
        error = get_file(sample, sizeof sample, &result);
        check("head: above 8 KB is refused", error == FETCH_ERR_HEADER);
        check("head: it did not read much more than the limit", fake.received <= FETCH_HEAD_MAX);
        free(big);
    }

    /* a status that is not 200 */
    {
        static const int statuses[] = {301, 302, 400, 403, 404, 405, 413, 500, 503};
        char label[100];

        for (i = 0; i < sizeof statuses / sizeof statuses[0]; i++) {
            fake_reset();
            head_text(head, sizeof head, statuses[i], "Location: http://evil.example/x\r\n", 9);
            script_response(head, "not found", 9, 4096, 0);
            error = get_file(sample, sizeof sample, &result);
            snprintf(label, sizeof label, "status %d is an error with the status in the result", statuses[i]);
            check(label, error == FETCH_ERR_HTTP && result.status == statuses[i] && result.body == NULL);
            check("status: no redirect is followed", fake.opened == 1);
        }
    }
}

static void test_size_errors(void)
{
    FetchResult result;
    char head[300];
    FetchError error;

    /* the host says more than the offer: refused before the body is read */
    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample + 1);
    script_response(head, sample, sizeof sample, 4096, 0);
    script_add(0, sample, 1);
    error = get_file(sample, sizeof sample, &result);
    check("size: longer than the offer", error == FETCH_ERR_SIZE && result.body == NULL);
    check("size: the body was not read", fake.received <= strlen(head) + sizeof sample);

    /* a host that says a huge size */
    fake_reset();
    head_text(head, sizeof head, 200, "", 2000000000u);
    script_response(head, "x", 1, 4096, 0);
    error = get_file(sample, sizeof sample, &result);
    check("size: huge Content-Length", error == FETCH_ERR_SIZE);

    /* the host says less than the offer */
    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample - 1);
    script_response(head, sample, sizeof sample - 1, 4096, 0);
    error = get_file(sample, sizeof sample, &result);
    check("size: shorter than the offer", error == FETCH_ERR_SIZE);

    /* more bytes than the Content-Length: the extra bytes are not part of the body */
    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample);
    {
        unsigned char *long_body = malloc(sizeof sample + 500);

        memcpy(long_body, sample, sizeof sample);
        memset(long_body + sizeof sample, 'Z', 500);
        script_response(head, long_body, sizeof sample + 500, 4096, 0);
        free(long_body);
    }
    error = get_file(sample, sizeof sample, &result);
    check("size: extra bytes after the body are ignored", error == FETCH_OK && result.length == sizeof sample &&
                                                              memcmp(result.body, sample, sizeof sample) == 0);
    fetch_result_free(&result);

    /* a limit of the caller above the size of the offer */
    fake_reset();
    {
        char hash[65];

        sha256_buffer(sample, sizeof sample, hash);
        check("size: an offer above the file limit is not asked", fetch_asset(&io, "127.0.0.1", 1, session, hash, 5000, 4000, 0, NULL, NULL, &result) ==
                                                                       FETCH_ERR_REQUEST && fake.opened == 0);
    }

    /* the offer has its own limit */
    fake_reset();
    head_text(head, sizeof head, 200, "", 300000);
    script_response(head, "{}", 2, 4096, 0);
    error = fetch_offer(&io, "127.0.0.1", 1, session, "{}", 256 * 1024, NULL, NULL, &result);
    check("size: an offer above 256 KB", error == FETCH_ERR_SIZE);
}

static void test_hash(void)
{
    FetchResult result;
    char head[300], hash[65];
    unsigned char changed[sizeof sample];
    FetchError error;

    memcpy(changed, sample, sizeof sample);
    changed[1500] ^= 1;
    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample);
    script_response(head, changed, sizeof changed, 4096, 0);
    error = get_file(sample, sizeof sample, &result);
    check("hash: one byte different is refused", error == FETCH_ERR_HASH && result.body == NULL && result.length == 0);

    /* a bad hash text is not even sent */
    fake_reset();
    sha256_buffer(sample, sizeof sample, hash);
    hash[10] = 'G';
    check("hash: not hex", fetch_asset(&io, "127.0.0.1", 1, session, hash, 3000, 100000, 0, NULL, NULL, &result) == FETCH_ERR_REQUEST &&
                               fake.opened == 0);
    sha256_buffer(sample, sizeof sample, hash);
    hash[10] = 'A';
    check("hash: upper case", fetch_asset(&io, "127.0.0.1", 1, session, hash, 3000, 100000, 0, NULL, NULL, &result) == FETCH_ERR_REQUEST);
    check("hash: short", fetch_asset(&io, "127.0.0.1", 1, session, "abcd", 3000, 100000, 0, NULL, NULL, &result) == FETCH_ERR_REQUEST);
    check("hash: none", fetch_asset(&io, "127.0.0.1", 1, session, NULL, 3000, 100000, 0, NULL, NULL, &result) == FETCH_ERR_REQUEST);
}

static void test_time(void)
{
    FetchResult result;
    char head[300];
    FetchError error;
    char hash[65];

    sha256_buffer(sample, sizeof sample, hash);

    /* nothing comes: the idle time ends the call */
    fake_reset();
    fake.silent_end = 1;
    error = fetch_asset(&io, "127.0.0.1", 1, session, hash, sizeof sample, 100000, 60000, NULL, NULL, &result);
    check("time: a silent host ends in a timeout", error == FETCH_ERR_TIMEOUT);
    check("time: after about the idle time, not more than the total", fake.clock <= 60000);
    check("time: closed", fake.closed == 1);

    /* a drip: one byte each 900 ms with an idle limit of 1000 ms never goes idle, but the total ends it */
    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample);
    script_response(head, sample, sizeof sample, 1, 900);
    {
        FetchRequest request;
        char path[100];

        memset(&request, 0, sizeof request);
        snprintf(path, sizeof path, "/overrosa/v1/asset/%s", hash);
        request.method = "GET";
        request.path = path;
        request.session = session;
        request.max_body = 100000;
        request.expected_size = sizeof sample;
        request.total_ms = 5000;
        request.idle_ms = 1000;
        error = fetch(&io, "127.0.0.1", 1, &request, &result);
    }
    check("time: a slow drip ends at the total time", error == FETCH_ERR_TIMEOUT && fake.clock <= 5000 + 1);
    check("time: the drip was cut short", fake.received < 200);

    /* a pause in the head */
    fake_reset();
    script_add(0, "HTTP/1.1 200 OK\r\n", 17);
    script_add(30000, "Content-Length: 3\r\n\r\nabc", 24);
    error = fetch_asset(&io, "127.0.0.1", 1, session, hash, 3, 100000, 120000, NULL, NULL, &result);
    check("time: a long pause in the head is a timeout", error == FETCH_ERR_TIMEOUT);

    /* the connect fails */
    fake_reset();
    fake.connect_fails = 1;
    check("connect: fails", get_file(sample, sizeof sample, &result) == FETCH_ERR_CONNECT && fake.closed == 0);

    /* the send fails */
    fake_reset();
    fake.send_fails = 1;
    check("send: fails", get_file(sample, sizeof sample, &result) == FETCH_ERR_SEND && fake.closed == 1);
}

static void test_close(void)
{
    FetchResult result;
    char head[300];

    /* the host closes in the middle of the body */
    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample);
    script_response(head, sample, sizeof sample / 2, 4096, 0);
    check("close: in the middle of the body", get_file(sample, sizeof sample, &result) == FETCH_ERR_CLOSED && result.body == NULL);
    check("close: the connection was closed by the client too", fake.closed == 1);

    /* the host closes in the middle of the head */
    fake_reset();
    script_add(0, "HTTP/1.1 200 OK\r\nContent-Le", 27);
    check("close: in the middle of the head", get_file(sample, sizeof sample, &result) == FETCH_ERR_CLOSED);

    /* the host closes at once */
    fake_reset();
    check("close: at once", get_file(sample, sizeof sample, &result) == FETCH_ERR_CLOSED);
}

typedef struct Progress {
    int calls;
    size_t last;
    size_t total;
    int stop_at;
} Progress;

static int on_progress(void *user, size_t got, size_t total)
{
    Progress *p = user;

    p->calls++;
    p->last = got;
    p->total = total;
    return p->stop_at > 0 && p->calls >= p->stop_at;
}

static void test_progress(void)
{
    FetchResult result;
    char head[300], hash[65];
    Progress p = {0, 0, 0, 0};
    FetchError error;

    sha256_buffer(sample, sizeof sample, hash);
    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample);
    script_response(head, sample, sizeof sample, 500, 0);
    error = fetch_asset(&io, "127.0.0.1", 1, session, hash, sizeof sample, 100000, 0, on_progress, &p, &result);
    check("progress: ok", error == FETCH_OK);
    check("progress: called more than once, ends at the full size", p.calls > 2 && p.last == sizeof sample && p.total == sizeof sample);
    fetch_result_free(&result);

    p.calls = 0;
    p.stop_at = 3;
    fake_reset();
    script_response(head, sample, sizeof sample, 500, 0);
    error = fetch_asset(&io, "127.0.0.1", 1, session, hash, sizeof sample, 100000, 0, on_progress, &p, &result);
    check("progress: the player can cancel", error == FETCH_ERR_CANCELED && result.body == NULL && fake.closed == 1);
}

static void test_request_rules(void)
{
    FetchResult result;
    FetchRequest request;
    static const char *const bad_paths[] = {"", "no-slash", "/a b", "/a\r\nX: 1", "/a\tb", "/a\x7f", "/\xc3\xa9"};
    size_t i;
    char long_path[400];

    memset(&request, 0, sizeof request);
    request.method = "GET";
    request.path = "/ok";
    request.max_body = 100;
    request.expected_size = -1;
    fake_reset();
    head_text(long_path, sizeof long_path, 200, "", 2);
    script_response(long_path, "ok", 2, 100, 0);
    check("rules: a simple request works", fetch(&io, "127.0.0.1", 1, &request, &result) == FETCH_OK);
    fetch_result_free(&result);

    for (i = 0; i < sizeof bad_paths / sizeof bad_paths[0]; i++) {
        fake_reset();
        request.path = bad_paths[i];
        check("rules: a bad path is not sent", fetch(&io, "127.0.0.1", 1, &request, &result) == FETCH_ERR_REQUEST && fake.opened == 0);
    }
    memset(long_path, 'a', sizeof long_path);
    long_path[0] = '/';
    long_path[300] = 0;
    request.path = long_path;
    check("rules: a long path", fetch(&io, "127.0.0.1", 1, &request, &result) == FETCH_ERR_REQUEST);
    request.path = "/ok";
    request.method = "DELETE";
    check("rules: a method that is not GET or POST", fetch(&io, "127.0.0.1", 1, &request, &result) == FETCH_ERR_REQUEST);
    request.method = "GET";
    request.session = "xyz\r\nX: 1";
    check("rules: a session with other characters", fetch(&io, "127.0.0.1", 1, &request, &result) == FETCH_ERR_REQUEST);
    request.session = NULL;
    request.body = "x";
    request.body_length = 1;
    check("rules: a body on a GET", fetch(&io, "127.0.0.1", 1, &request, &result) == FETCH_ERR_REQUEST);
    request.body = NULL;
    request.body_length = 0;
    check("rules: no request", fetch(&io, "127.0.0.1", 1, NULL, &result) == FETCH_ERR_REQUEST);
    {
        char long_host[600];

        memset(long_host, '1', sizeof long_host);
        long_host[sizeof long_host - 1] = 0;
        fake_reset();
        check("rules: a host name that does not fit in the request", fetch(&io, long_host, 1, &request, &result) == FETCH_ERR_REQUEST);
    }

    /* a POST sends its body and its type */
    fake_reset();
    head_text(long_path, sizeof long_path, 200, "", 2);
    script_response(long_path, "{}", 2, 100, 0);
    check("post: the offer call works", fetch_offer(&io, "127.0.0.1", 1, session, "{\"api\":1}", 1000, NULL, NULL, &result) == FETCH_OK);
    check("post: the request line", strncmp(fake.sent, "POST /overrosa/v1/offer HTTP/1.1\r\n", 34) == 0);
    check("post: type and length", strstr(fake.sent, "Content-Type: application/json\r\n") != NULL &&
                                       strstr(fake.sent, "Content-Length: 9\r\n") != NULL);
    check("post: the body is after the head", strstr(fake.sent, "\r\n\r\n{\"api\":1}") != NULL);
    fetch_result_free(&result);
}

/* Garbage in place of a good response: no crash and no leak (run it under AddressSanitizer too). */
static void test_mutations(void)
{
    FetchResult result;
    char head[300];
    unsigned char good[600];
    size_t good_length, i;
    unsigned seed = 4242;
    int ok = 0;
    char hash[65];

    memset(good, 'q', 300);
    sha256_buffer(good, 300, hash);
    head_text(head, sizeof head, 200, "", 300);
    good_length = strlen(head) + 300;
    memcpy(good, head, strlen(head));
    memset(good + strlen(head), 'q', 300);
    sha256_buffer(good + strlen(head), 300, hash);
    for (i = 0; i < 30000; i++) {
        unsigned char mutated[600];
        size_t k, cut = good_length;

        memcpy(mutated, good, good_length);
        for (k = 0; k < 1 + i % 4; k++) {
            seed = seed * 1103515245u + 12345u;
            mutated[(seed >> 8) % good_length] = (unsigned char)(seed >> 16);
        }
        if (i % 5 == 0) {
            seed = seed * 1103515245u + 12345u;
            cut = (seed >> 8) % good_length;
        }
        fake_reset();
        if (cut > 0)
            script_add(0, mutated, cut);
        if (fetch_asset(&io, "127.0.0.1", 1, session, hash, 300, 1000, 5000, NULL, NULL, &result) == FETCH_OK) {
            ok++;
            fetch_result_free(&result);
        }
    }
    printf("fetch mutations: %d accepted of 30000\n", ok);
    check("mutations: only a few pass", ok < 15000);
}

typedef struct Slices {
    int calls;
    size_t last_got;
    size_t last_total;
    int stop_at;
    int zero_total_calls;
} Slices;

static int on_slice(void *user, size_t got, size_t total)
{
    Slices *p = user;

    p->calls++;
    p->last_got = got;
    p->last_total = total;
    if (total == 0)
        p->zero_total_calls++;
    return p->stop_at > 0 && p->calls >= p->stop_at;
}

/* A wait is cut in slices, and the progress function runs after each one: a screen stays alive and Cancel
 * works at once, even when the host sends nothing. */
static void test_slices(void)
{
    FetchResult result;
    char head[300], hash[65];
    Slices p;
    FetchError error;

    sha256_buffer(sample, sizeof sample, hash);

    /* a host that sends nothing at all: the call can be stopped after a few slices */
    memset(&p, 0, sizeof p);
    p.stop_at = 3;
    fake_reset();
    fake.silent_end = 1;
    error = fetch_asset(&io, "127.0.0.1", 1, session, hash, sizeof sample, 100000, 60000, on_slice, &p, &result);
    check("slices: Cancel stops a silent host", error == FETCH_ERR_CANCELED && result.body == NULL);
    check("slices: after 3 slices, not after the idle time", p.calls == 3 && fake.clock <= 3 * FETCH_SLICE_MS + 1);
    check("slices: the head phase reports 0 of 0", p.zero_total_calls == 3 && p.last_got == 0);
    check("slices: the connection is closed", fake.closed == 1);

    /* the progress function is called often while the host is silent */
    memset(&p, 0, sizeof p);
    fake_reset();
    fake.silent_end = 1;
    error = fetch_asset(&io, "127.0.0.1", 1, session, hash, sizeof sample, 100000, 60000, on_slice, &p, &result);
    check("slices: a silent host still ends with a timeout", error == FETCH_ERR_TIMEOUT);
    check("slices: the progress function ran about 50 times in 10 seconds", p.calls >= 45 && p.calls <= 55);

    /* a stall in the middle of the body: the progress shows the bytes so far */
    memset(&p, 0, sizeof p);
    p.stop_at = 100;
    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample);
    script_response(head, sample, 1000, 4096, 0);
    fake.silent_end = 1;
    error = fetch_asset(&io, "127.0.0.1", 1, session, hash, sizeof sample, 100000, 5000, on_slice, &p, &result);
    check("slices: a stalled body times out", error == FETCH_ERR_TIMEOUT || error == FETCH_ERR_CANCELED);
    check("slices: the progress shows the bytes so far and the whole size", p.last_got == 1000 && p.last_total == sizeof sample);

    /* the offer call can be canceled too */
    memset(&p, 0, sizeof p);
    p.stop_at = 2;
    fake_reset();
    fake.silent_end = 1;
    error = fetch_offer(&io, "127.0.0.1", 1, session, "{}", 1000, on_slice, &p, &result);
    check("slices: the offer call can be canceled", error == FETCH_ERR_CANCELED && p.calls == 2);

    /* a slow drip with a progress function still ends at the total time */
    memset(&p, 0, sizeof p);
    fake_reset();
    head_text(head, sizeof head, 200, "", sizeof sample);
    script_response(head, sample, sizeof sample, 1, 900);
    {
        FetchRequest request;
        char path[100];

        memset(&request, 0, sizeof request);
        snprintf(path, sizeof path, "/overrosa/v1/asset/%s", hash);
        request.method = "GET";
        request.path = path;
        request.session = session;
        request.max_body = 100000;
        request.expected_size = sizeof sample;
        request.total_ms = 5000;
        request.idle_ms = 1000;
        request.progress = on_slice;
        request.progress_user = &p;
        error = fetch(&io, "127.0.0.1", 1, &request, &result);
    }
    check("slices: a drip with progress ends at the total time", error == FETCH_ERR_TIMEOUT && fake.clock <= 5000 + 1);
}

static void test_text(void)
{
    int i, all = 1;

    for (i = 0; i < FETCH_ERR_COUNT; i++)
        if (fetch_error_text((FetchError)i) == NULL || fetch_error_text((FetchError)i)[0] == 0)
            all = 0;
    check("error texts: every error has one", all);
    check("error texts: unknown", strcmp(fetch_error_text((FetchError)99), "unknown error") == 0);
}

/* ---- the batch and the open connection ---- */

static void put_u32(unsigned char *out, uint32_t value)
{
    out[0] = (unsigned char)value;
    out[1] = (unsigned char)(value >> 8);
    out[2] = (unsigned char)(value >> 16);
    out[3] = (unsigned char)(value >> 24);
}

static void keep_head(char *out, size_t size, size_t length)
{
    snprintf(out, size, "HTTP/1.1 200 OK\r\nContent-Length: %u\r\nConnection: keep-alive\r\n\r\n", (unsigned)length);
}

static void test_batch(void)
{
    unsigned char body[4 + 100 + 4 + 50];
    uint32_t sizes[2] = {100, 50};
    char hash_a[65], hash_b[65], head[160];
    const char *hashes[2];
    FetchResult result;
    FetchLink link;
    const unsigned char *data = NULL;
    FetchError error;

    sha256_buffer(sample, 100, hash_a);
    sha256_buffer(sample + 100, 50, hash_b);
    hashes[0] = hash_a;
    hashes[1] = hash_b;
    put_u32(body, 100);
    memcpy(body + 4, sample, 100);
    put_u32(body + 104, 50);
    memcpy(body + 108, sample + 100, 50);

    fake_reset();
    memset(&link, 0, sizeof link);
    keep_head(head, sizeof head, sizeof body);
    script_response(head, body, sizeof body, 4096, 0);
    error = fetch_assets(&io, &link, "127.0.0.1", 4242, session, hashes, sizes, 2, 100000, 0, NULL, NULL, &result);
    check("batch: good answer", error == FETCH_OK && result.length == sizeof body);
    check("batch: the request is a POST of the hashes", strstr(fake.sent, "POST /overrosa/v1/assets HTTP/1.1") != NULL &&
          strstr(fake.sent, hash_a) != NULL && strstr(fake.sent, hash_b) != NULL && strstr(fake.sent, "Connection: keep-alive") != NULL);
    check("batch: the connection stays open", fake.opened == 1 && fake.closed == 0 && link.connection != NULL);
    check("batch: first file", split_assets(&result, sizes, 2, 0, &data) && memcmp(data, sample, 100) == 0);
    check("batch: second file", split_assets(&result, sizes, 2, 1, &data) && memcmp(data, sample + 100, 50) == 0);
    check("batch: an index out of the list", !split_assets(&result, sizes, 2, 2, &data) && !split_assets(&result, sizes, 2, -1, &data));
    sizes[1] = 51;
    check("batch: a size that is not the size of the offer", !split_assets(&result, sizes, 2, 1, &data));
    sizes[1] = 50;
    result.length -= 1;
    check("batch: a body that is too short", !split_assets(&result, sizes, 2, 1, &data));
    fetch_result_free(&result);

    /* A second call uses the same connection. */
    keep_head(head, sizeof head, sizeof body);
    script_response(head, body, sizeof body, 4096, 0);
    error = fetch_assets(&io, &link, "127.0.0.1", 4242, session, hashes, sizes, 2, 100000, 0, NULL, NULL, &result);
    check("batch: second call on the same connection", error == FETCH_OK && fake.opened == 1);
    fetch_result_free(&result);
    fetch_link_close(&io, &link);
    check("batch: the link closes the connection", fake.closed == 1 && link.connection == NULL);

    /* A host that says close ends the connection. */
    fake_reset();
    memset(&link, 0, sizeof link);
    head_text(head, sizeof head, 200, "", sizeof body);
    script_response(head, body, sizeof body, 4096, 0);
    error = fetch_assets(&io, &link, "127.0.0.1", 4242, session, hashes, sizes, 2, 100000, 0, NULL, NULL, &result);
    check("batch: Connection: close ends the connection", error == FETCH_OK && link.connection == NULL && fake.closed == 1);
    fetch_result_free(&result);

    /* The size of the answer must be the sum of the offer. */
    fake_reset();
    memset(&link, 0, sizeof link);
    keep_head(head, sizeof head, sizeof body - 1);
    script_response(head, body, sizeof body - 1, 4096, 0);
    error = fetch_assets(&io, &link, "127.0.0.1", 4242, session, hashes, sizes, 2, 100000, 0, NULL, NULL, &result);
    check("batch: a wrong total is refused", error == FETCH_ERR_SIZE && link.connection == NULL);

    /* A call that is bigger than the limit never goes out. */
    fake_reset();
    memset(&link, 0, sizeof link);
    error = fetch_assets(&io, &link, "127.0.0.1", 4242, session, hashes, sizes, 2, 100, 0, NULL, NULL, &result);
    check("batch: more than the limit is not asked", error == FETCH_ERR_SIZE && fake.opened == 0);
    error = fetch_assets(&io, &link, "127.0.0.1", 4242, session, hashes, sizes, 0, 100000, 0, NULL, NULL, &result);
    check("batch: an empty list is refused", error == FETCH_ERR_REQUEST);
    hashes[1] = "not a hash";
    error = fetch_assets(&io, &link, "127.0.0.1", 4242, session, hashes, sizes, 2, 100000, 0, NULL, NULL, &result);
    check("batch: a bad hash is refused", error == FETCH_ERR_REQUEST && fake.opened == 0);
    hashes[1] = hash_b;

    /* A connection that the host closed while it was idle: the call opens a new one. */
    fake_reset();
    memset(&link, 0, sizeof link);
    keep_head(head, sizeof head, sizeof body);
    script_response(head, body, sizeof body, 4096, 0);
    error = fetch_assets(&io, &link, "127.0.0.1", 4242, session, hashes, sizes, 2, 100000, 0, NULL, NULL, &result);
    fetch_result_free(&result);
    fake.send_fails = 1;
    error = fetch_assets(&io, &link, "127.0.0.1", 4242, session, hashes, sizes, 2, 100000, 0, NULL, NULL, &result);
    check("batch: a dead connection is tried again once", error == FETCH_ERR_SEND && fake.opened == 2);
    fetch_link_close(&io, &link);
}

int main(void)
{
    make_sample();
    test_good();
    test_head_errors();
    test_size_errors();
    test_hash();
    test_time();
    test_close();
    test_progress();
    test_request_rules();
    test_mutations();
    test_slices();
    test_text();
    test_batch();
    fake_reset();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
