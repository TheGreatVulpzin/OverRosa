/* The HTTP client of the OverRosa client. See fetch.h. */
#include "fetch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sha256.h"

/* ---- the request ---- */

static int hex_text(const char *text, size_t max)
{
    size_t i, length = strlen(text);

    if (length == 0 || length > max)
        return 0;
    for (i = 0; i < length; i++) {
        char c = text[i];

        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
            return 0;
    }
    return 1;
}

static int request_ok(const FetchRequest *request)
{
    size_t i, length;

    if (request == NULL || request->method == NULL || request->path == NULL)
        return 0;
    if (strcmp(request->method, "GET") != 0 && strcmp(request->method, "POST") != 0)
        return 0;
    length = strlen(request->path);
    if (length == 0 || length > FETCH_PATH_MAX || request->path[0] != '/')
        return 0;
    /* Only printable characters, and no space: a space, a CR or an LF would break the request line. */
    for (i = 0; i < length; i++)
        if ((unsigned char)request->path[i] <= 0x20 || (unsigned char)request->path[i] >= 0x7f)
            return 0;
    if (request->session != NULL && !hex_text(request->session, 32))
        return 0;
    if (request->body_length > FETCH_BODY_MAX_SEND || (request->body_length > 0 && request->body == NULL))
        return 0;
    if (request->body_length > 0 && strcmp(request->method, "POST") != 0)
        return 0;
    return 1;
}

/* Send all the bytes. */
static int send_all(const FetchIo *io, void *connection, const unsigned char *data, size_t length)
{
    while (length > 0) {
        int sent = io->send(connection, data, length);

        if (sent < 1 || (size_t)sent > length)
            return 0;
        data += sent;
        length -= (size_t)sent;
    }
    return 1;
}

/* ---- the response ---- */

typedef struct Clock {
    const FetchIo *io;
    uint64_t end;
    unsigned idle;
} Clock;

/* The time that is left for the whole call. 0 means that the call is out of time. */
static uint64_t time_left(const Clock *clock)
{
    uint64_t now = clock->io->now_ms(clock->io->context);

    return now >= clock->end ? 0 : clock->end - now;
}

/* Read some bytes with the time limits. The wait goes in short slices, and after each slice without data
 * the progress function is called, so the caller can stop the call (a Cancel button) and a screen can
 * stay alive. "got_body" and "total_body" are what the progress function gets (0 and 0 while the head
 * is not read). Return the number read, or a negative FetchError. */
static int read_some(const FetchIo *io, void *connection, const Clock *clock, const FetchRequest *request, size_t got_body,
                     size_t total_body, void *data, size_t length)
{
    uint64_t start = io->now_ms(io->context);

    for (;;) {
        uint64_t now = io->now_ms(io->context), left = time_left(clock), idle_used = now - start, slice;
        int got;

        if (left == 0 || idle_used >= clock->idle)
            return -FETCH_ERR_TIMEOUT;
        slice = clock->idle - idle_used;
        if (slice > left)
            slice = left;
        if (slice > FETCH_SLICE_MS)
            slice = FETCH_SLICE_MS;
        got = io->recv(connection, data, length, (unsigned)slice);
        if (got > 0)
            return got > (int)length ? -FETCH_ERR_HEADER : got;
        if (got == 0 || got < -1)
            return -FETCH_ERR_CLOSED;
        if (request->progress != NULL && request->progress(request->progress_user, got_body, total_body) != 0)
            return -FETCH_ERR_CANCELED;
    }
}

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

static int name_is(const char *line, size_t name_length, const char *name)
{
    size_t i;

    if (strlen(name) != name_length)
        return 0;
    for (i = 0; i < name_length; i++)
        if (lower(line[i]) != name[i])
            return 0;
    return 1;
}

/* Read the number of a Content-Length: digits only, at most 10, no space inside. */
static int length_number(const char *text, uint64_t *out)
{
    uint64_t value = 0;
    int digits = 0;

    while (*text == ' ' || *text == '\t')
        text++;
    while (*text >= '0' && *text <= '9') {
        if (++digits > 10)
            return 0;
        value = value * 10 + (uint64_t)(*text - '0');
        text++;
    }
    while (*text == ' ' || *text == '\t')
        text++;
    if (digits == 0 || *text != 0)
        return 0;
    *out = value;
    return 1;
}

/* Read the head: the status line and the headers. "head" holds the bytes and its end is at "end"
 * (the first byte after the blank line is "body_start"). Return FETCH_OK and the numbers, or an error. */
static FetchError parse_head(char *head, int *status, uint64_t *content_length, int *have_length, int *server_close)
{
    char *line = head, *next;
    int first = 1;

    *status = 0;
    *have_length = 0;
    *server_close = 0;
    for (; line != NULL && (first || *line != 0); line = next != NULL ? next + 2 : NULL) {
        next = strstr(line, "\r\n");
        if (next != NULL)
            *next = 0;
        if (first) {
            first = 0;
            if ((strncmp(line, "HTTP/1.1 ", 9) != 0 && strncmp(line, "HTTP/1.0 ", 9) != 0) || line[9] < '1' || line[9] > '5' ||
                line[10] < '0' || line[10] > '9' || line[11] < '0' || line[11] > '9' || (line[12] != 0 && line[12] != ' '))
                return FETCH_ERR_HEADER;
            *status = (line[9] - '0') * 100 + (line[10] - '0') * 10 + (line[11] - '0');
        } else {
            char *colon = strchr(line, ':');

            if (colon == NULL || colon == line)
                return FETCH_ERR_HEADER;
            if (name_is(line, (size_t)(colon - line), "content-length")) {
                uint64_t value;

                if (*have_length || !length_number(colon + 1, &value))
                    return FETCH_ERR_HEADER;
                *content_length = value;
                *have_length = 1;
            } else if (name_is(line, (size_t)(colon - line), "connection")) {
                /* Any value but keep-alive means that the connection ends after this answer. */
                const char *value = colon + 1;

                while (*value == ' ' || *value == '\t')
                    value++;
                if (!(lower(value[0]) == 'k' && lower(value[1]) == 'e' && lower(value[2]) == 'e' && lower(value[3]) == 'p'))
                    *server_close = 1;
            } else if (name_is(line, (size_t)(colon - line), "transfer-encoding") ||
                       name_is(line, (size_t)(colon - line), "content-encoding")) {
                /* A chunked or a compressed body is not the plain size that the protocol uses. */
                return FETCH_ERR_HEADER;
            }
        }
        if (next == NULL)
            break;
    }
    return FETCH_OK;
}

/* End a call. With a link and a good answer the connection stays open for the next call (HTTP keep-alive). */
static void release(const FetchIo *io, FetchLink *link, void *connection, int keep)
{
    if (link != NULL && keep) {
        link->connection = connection;
        return;
    }
    io->close(connection);
}

static FetchError fetch_once(const FetchIo *io, FetchLink *link, const char *host, unsigned port, const FetchRequest *request,
                             FetchResult *out)
{
    char head[FETCH_HEAD_MAX + 1], line[512];
    size_t head_length = 0, got_body = 0, leftover;
    char *blank = NULL;
    void *connection;
    Clock clock;
    uint64_t content_length = 0;
    int have_length = 0, status = 0, n, server_close = 0, reused = link != NULL && link->connection != NULL;
    FetchError error;
    unsigned total = request != NULL && request->total_ms != 0 ? request->total_ms : FETCH_FILE_MS;

    memset(out, 0, sizeof *out);
    if (io == NULL || host == NULL || !request_ok(request))
        return FETCH_ERR_REQUEST;
    clock.io = io;
    clock.idle = request->idle_ms != 0 ? request->idle_ms : FETCH_IDLE_MS;
    clock.end = io->now_ms(io->context) + total;

    {
        unsigned connect_ms = total < clock.idle ? total : clock.idle;

        if (connect_ms > FETCH_CONNECT_MS)
            connect_ms = FETCH_CONNECT_MS;
        connection = reused ? link->connection : io->open(io->context, host, port, connect_ms);
        if (reused)
            link->connection = NULL;
    }
    if (connection == NULL)
        return FETCH_ERR_CONNECT;

    /* The host text is the only part with no fixed size, so each step checks that the line still fits. */
    n = snprintf(line, sizeof line, "%s %s HTTP/1.1\r\nHost: %s:%u\r\nConnection: %s\r\n", request->method, request->path,
                 host, port, link != NULL ? "keep-alive" : "close");
    if (n > 0 && (size_t)n < sizeof line && request->session != NULL)
        n += snprintf(line + n, sizeof line - (size_t)n, "X-OverRosa-Session: %s\r\n", request->session);
    if (n > 0 && (size_t)n < sizeof line && strcmp(request->method, "POST") == 0)
        n += snprintf(line + n, sizeof line - (size_t)n, "Content-Type: application/json\r\n");
    if (n > 0 && (size_t)n < sizeof line)
        n += snprintf(line + n, sizeof line - (size_t)n, "Content-Length: %u\r\n\r\n", (unsigned)request->body_length);
    if (n <= 0 || (size_t)n >= sizeof line) {
        release(io, link, connection, 0);
        return FETCH_ERR_REQUEST;
    }
    if (!send_all(io, connection, (const unsigned char *)line, (size_t)n) ||
        (request->body_length > 0 && !send_all(io, connection, request->body, request->body_length))) {
        release(io, link, connection, 0);
        return FETCH_ERR_SEND;
    }

    /* The head. */
    while (blank == NULL) {
        int got;

        if (head_length >= FETCH_HEAD_MAX) {
            release(io, link, connection, 0);
            return FETCH_ERR_HEADER;
        }
        got = read_some(io, connection, &clock, request, 0, 0, head + head_length, FETCH_HEAD_MAX - head_length);
        if (got < 0) {
            release(io, link, connection, 0);
            return (FetchError)-got;
        }
        head_length += (size_t)got;
        head[head_length] = 0;
        blank = strstr(head, "\r\n\r\n");
    }
    leftover = head_length - (size_t)(blank + 4 - head);
    {
        /* The bytes after the blank line are the start of the body. */
        char *body_start = blank + 4;

        *blank = 0;
        error = parse_head(head, &status, &content_length, &have_length, &server_close);
        out->status = status;
        if (error != FETCH_OK) {
            release(io, link, connection, 0);
            return error;
        }
        if (status != 200) {
            release(io, link, connection, 0);
            return FETCH_ERR_HTTP;
        }
        if (!have_length) {
            release(io, link, connection, 0);
            return FETCH_ERR_HEADER;
        }
        if (content_length > request->max_body || content_length >= (uint64_t)(SIZE_MAX - 1) ||
            (request->expected_size >= 0 && content_length != (uint64_t)request->expected_size)) {
            release(io, link, connection, 0);
            return FETCH_ERR_SIZE;
        }
        out->body = malloc((size_t)content_length + 1);
        if (out->body == NULL) {
            release(io, link, connection, 0);
            return FETCH_ERR_MEMORY;
        }
        /* The host must not send more than it said. Extra bytes after the body are left unread, and the connection
         * ends: a later answer would start in the middle of them. */
        if (leftover > content_length) {
            leftover = (size_t)content_length;
            server_close = 1;
        }
        memcpy(out->body, body_start, leftover);
        got_body = leftover;
    }
    while (got_body < content_length) {
        int got;

        if (request->progress != NULL && request->progress(request->progress_user, got_body, (size_t)content_length) != 0) {
            error = FETCH_ERR_CANCELED;
            goto fail;
        }
        got = read_some(io, connection, &clock, request, got_body, (size_t)content_length, out->body + got_body,
                        (size_t)content_length - got_body);
        if (got < 0) {
            error = (FetchError)-got;
            goto fail;
        }
        got_body += (size_t)got;
    }
    if (request->progress != NULL && request->progress(request->progress_user, got_body, (size_t)content_length) != 0) {
        error = FETCH_ERR_CANCELED;
        goto fail;
    }
    release(io, link, connection, !server_close);
    out->body[got_body] = 0;
    out->length = got_body;
    return FETCH_OK;

fail:
    release(io, link, connection, 0);
    free(out->body);
    out->body = NULL;
    out->length = 0;
    return error;
}

FetchError fetch_on(const FetchIo *io, FetchLink *link, const char *host, unsigned port, const FetchRequest *request,
                    FetchResult *out)
{
    int reused = io != NULL && link != NULL && link->connection != NULL;
    FetchError error = fetch_once(io, link, host, port, request, out);

    /* A host closes a connection that waited too long. The first call on such a connection fails, and the same call
     * on a new connection is safe: every call of the protocol can be done again. */
    if (reused && (error == FETCH_ERR_SEND || error == FETCH_ERR_CLOSED))
        error = fetch_once(io, link, host, port, request, out);
    return error;
}

FetchError fetch(const FetchIo *io, const char *host, unsigned port, const FetchRequest *request, FetchResult *out)
{
    return fetch_once(io, NULL, host, port, request, out);
}

void fetch_link_close(const FetchIo *io, FetchLink *link)
{
    if (io != NULL && link != NULL && link->connection != NULL)
        io->close(link->connection);
    if (link != NULL)
        link->connection = NULL;
}

/* ---- the calls of the protocol ---- */

static int hash_ok(const char *hash)
{
    size_t i;

    if (hash == NULL || strlen(hash) != 64)
        return 0;
    for (i = 0; i < 64; i++)
        if (!((hash[i] >= '0' && hash[i] <= '9') || (hash[i] >= 'a' && hash[i] <= 'f')))
            return 0;
    return 1;
}

FetchError fetch_asset_on(const FetchIo *io, FetchLink *link, const char *host, unsigned port, const char *session,
                          const char *sha256, uint32_t size, uint32_t max_file, unsigned total_ms,
                          int (*progress)(void *, size_t, size_t), void *progress_user, FetchResult *out)
{
    FetchRequest request;
    char path[FETCH_PATH_MAX + 1], digest[65];
    FetchError error;

    memset(out, 0, sizeof *out);
    if (!hash_ok(sha256) || size > max_file)
        return FETCH_ERR_REQUEST;
    memset(&request, 0, sizeof request);
    snprintf(path, sizeof path, "/overrosa/v1/asset/%s", sha256);
    request.method = "GET";
    request.path = path;
    request.session = session;
    request.max_body = max_file;
    request.expected_size = size;
    request.total_ms = total_ms != 0 ? total_ms : FETCH_FILE_MS;
    request.progress = progress;
    request.progress_user = progress_user;
    error = fetch_on(io, link, host, port, &request, out);
    if (error != FETCH_OK)
        return error;
    sha256_buffer(out->body, out->length, digest);
    if (strcmp(digest, sha256) != 0) {
        fetch_result_free(out);
        return FETCH_ERR_HASH;
    }
    return FETCH_OK;
}

FetchError fetch_asset(const FetchIo *io, const char *host, unsigned port, const char *session, const char *sha256,
                       uint32_t size, uint32_t max_file, unsigned total_ms, int (*progress)(void *, size_t, size_t),
                       void *progress_user, FetchResult *out)
{
    return fetch_asset_on(io, NULL, host, port, session, sha256, size, max_file, total_ms, progress, progress_user, out);
}

FetchError fetch_assets(const FetchIo *io, FetchLink *link, const char *host, unsigned port, const char *session,
                        const char *const *sha256, const uint32_t *sizes, int count, size_t max_body, unsigned total_ms,
                        int (*progress)(void *, size_t, size_t), void *progress_user, FetchResult *out)
{
    FetchRequest request;
    char *text;
    uint64_t expected = 0;
    FetchError error;
    int i;

    memset(out, 0, sizeof *out);
    if (count < 1 || count > FETCH_BATCH_MAX || sha256 == NULL || sizes == NULL)
        return FETCH_ERR_REQUEST;
    text = malloc((size_t)count * 65 + 1);
    if (text == NULL)
        return FETCH_ERR_MEMORY;
    for (i = 0; i < count; i++) {
        if (!hash_ok(sha256[i])) {
            free(text);
            return FETCH_ERR_REQUEST;
        }
        memcpy(text + (size_t)i * 65, sha256[i], 64);
        text[(size_t)i * 65 + 64] = i + 1 < count ? '\n' : 0;
        expected += 4 + (uint64_t)sizes[i];
    }
    if (expected > max_body) {
        free(text);
        return FETCH_ERR_SIZE;
    }
    memset(&request, 0, sizeof request);
    request.method = "POST";
    request.path = "/overrosa/v1/assets";
    request.session = session;
    request.body = text;
    request.body_length = (size_t)count * 65 - 1;
    request.max_body = max_body;
    request.expected_size = (int64_t)expected;
    request.total_ms = total_ms != 0 ? total_ms : FETCH_FILE_MS;
    request.progress = progress;
    request.progress_user = progress_user;
    error = fetch_on(io, link, host, port, &request, out);
    free(text);
    return error;
}

int split_assets(const FetchResult *result, const uint32_t *sizes, int count, int index, const unsigned char **data)
{
    size_t at = 0;
    int i;

    if (result == NULL || result->body == NULL || sizes == NULL || data == NULL || index < 0 || index >= count)
        return 0;
    for (i = 0; i <= index; i++) {
        uint32_t size;

        if (result->length - at < 4 || at > result->length)
            return 0;
        size = (uint32_t)result->body[at] | (uint32_t)result->body[at + 1] << 8 | (uint32_t)result->body[at + 2] << 16 |
               (uint32_t)result->body[at + 3] << 24;
        at += 4;
        if (size != sizes[i] || result->length - at < size)
            return 0;
        if (i == index) {
            *data = result->body + at;
            return 1;
        }
        at += size;
    }
    return 0;
}

FetchError fetch_offer(const FetchIo *io, const char *host, unsigned port, const char *session, const char *request_json,
                       size_t max_offer, int (*progress)(void *, size_t, size_t), void *progress_user, FetchResult *out)
{
    FetchRequest request;

    memset(&request, 0, sizeof request);
    request.method = "POST";
    request.path = "/overrosa/v1/offer";
    request.session = session;
    request.body = request_json;
    request.body_length = request_json != NULL ? strlen(request_json) : 0;
    request.max_body = max_offer;
    request.expected_size = -1;
    request.total_ms = FETCH_OFFER_MS;
    request.progress = progress;
    request.progress_user = progress_user;
    return fetch(io, host, port, &request, out);
}

void fetch_result_free(FetchResult *result)
{
    free(result->body);
    memset(result, 0, sizeof *result);
}

const char *fetch_error_text(FetchError error)
{
    static const char *const text[FETCH_ERR_COUNT] = {
        "ok",
        "the request breaks a rule",
        "cannot connect to the server",
        "cannot send the request",
        "the server took too long",
        "the server closed the connection",
        "the answer of the server is wrong",
        "the server answered with an error",
        "the size of the file is not the size in the offer",
        "the file does not have the hash in the offer",
        "canceled",
        "no memory",
    };

    return error >= 0 && error < FETCH_ERR_COUNT ? text[error] : "unknown error";
}
