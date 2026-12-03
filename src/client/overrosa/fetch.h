/* The HTTP client of the OverRosa client: it asks the host for the offer and for the files. It
 * talks to a server that can be hostile, so it is strict. It sends one request on one connection
 * (Connection: close), follows no redirect, accepts only a response with a plain Content-Length,
 * and never reads more than the size that the caller allows. A time limit covers each wait and the
 * whole call.
 *
 * The code has no socket of its own. It uses a FetchIo, so a test gives it a fake server, and the
 * game gives it the sockets of the system (fetch_winsock.c). See docs/protocol.md and
 * docs/client-fetch.md.
 */
#ifndef SR_FETCH_H
#define SR_FETCH_H

#include <stddef.h>
#include <stdint.h>

#define FETCH_HEAD_MAX 8192
#define FETCH_PATH_MAX 255
#define FETCH_BODY_MAX_SEND 65536
/* Start values from docs/protocol.md: 5 seconds for the offer, 120 seconds for a file. */
#define FETCH_OFFER_MS 5000u
#define FETCH_FILE_MS 120000u
#define FETCH_IDLE_MS 10000u
/* A wait is cut in slices of this length. The progress function runs after each slice without data. */
#define FETCH_SLICE_MS 200u
/* The wait for a connection is at most this long. */
#define FETCH_CONNECT_MS 5000u

/* The connection and the clock. A connection is a pointer that the I/O makes. */
typedef struct FetchIo {
    void *context;
    /* Open a connection to an address and a port. Return NULL when it fails. "timeout_ms" limits the wait. */
    void *(*open)(void *context, const char *host, unsigned port, unsigned timeout_ms);
    /* Send bytes. Return how many went out (at least 1), or a number below 1 for an error. */
    int (*send)(void *connection, const void *data, size_t length);
    /* Read up to "length" bytes. Return the number read (at least 1), 0 when the peer closed the
     * connection, -1 when nothing came in "timeout_ms", or -2 for another error. */
    int (*recv)(void *connection, void *data, size_t length, unsigned timeout_ms);
    void (*close)(void *connection);
    /* A clock in milliseconds that never goes back. */
    uint64_t (*now_ms)(void *context);
} FetchIo;

typedef enum FetchError {
    FETCH_OK,
    FETCH_ERR_REQUEST,  /* the request of the caller breaks a rule (method, path, session, body) */
    FETCH_ERR_CONNECT,  /* no connection */
    FETCH_ERR_SEND,     /* the request did not go out */
    FETCH_ERR_TIMEOUT,  /* a wait or the whole call took too long */
    FETCH_ERR_CLOSED,   /* the peer closed the connection before the end of the response */
    FETCH_ERR_HEADER,   /* the head of the response is wrong, too big or not plain */
    FETCH_ERR_HTTP,     /* the status is not 200 (the status is in the result) */
    FETCH_ERR_SIZE,     /* the Content-Length is not the size that the caller expects, or is above the limit */
    FETCH_ERR_HASH,     /* the bytes do not have the hash that the offer gave */
    FETCH_ERR_CANCELED, /* the progress function asked to stop */
    FETCH_ERR_MEMORY,
    FETCH_ERR_COUNT
} FetchError;

typedef struct FetchRequest {
    /* "GET" or "POST". */
    const char *method;
    /* The path of the request, from the slash, with printable characters only and no space. */
    const char *path;
    /* The session token (hex digits), or NULL. It goes in the header X-OverRosa-Session. */
    const char *session;
    /* The body of a POST (sent as application/json), or NULL. */
    const void *body;
    size_t body_length;
    /* The most bytes of the response body. A Content-Length above it is refused. */
    size_t max_body;
    /* The exact size that the body must have, or -1 when it is not known. */
    int64_t expected_size;
    /* The time for the whole call, and for each wait. 0 takes the default (FETCH_FILE_MS, FETCH_IDLE_MS). */
    unsigned total_ms;
    unsigned idle_ms;
    /* Called after each read, and after each slice of a wait with no data (FETCH_SLICE_MS), with the bytes of
     * the body so far and the whole size (0 and 0 while the head is not read). Return nonzero to stop the
     * call. It runs in the thread of the caller. Can be NULL. */
    int (*progress)(void *user, size_t got, size_t total);
    void *progress_user;
} FetchRequest;

typedef struct FetchResult {
    /* The HTTP status when the head was read, else 0. */
    int status;
    /* The body, allocated with malloc. A 0 byte is added after it. NULL after an error. */
    unsigned char *body;
    size_t length;
} FetchResult;

/* Do one request. "host" is an IP address as text, and "port" is the TCP port. On an error the result
 * has no body. */
FetchError fetch(const FetchIo *io, const char *host, unsigned port, const FetchRequest *request, FetchResult *out);

/* Get a file of the host by its hash: GET /overrosa/v1/asset/<sha256>. The size and the hash come from
 * the offer. The call fails with FETCH_ERR_SIZE or FETCH_ERR_HASH when the bytes are not those. */
FetchError fetch_asset(const FetchIo *io, const char *host, unsigned port, const char *session,
                       const char *sha256, uint32_t size, uint32_t max_file, unsigned total_ms,
                       int (*progress)(void *, size_t, size_t), void *progress_user, FetchResult *out);

/* Ask for the offer: POST /overrosa/v1/offer with the JSON of the request. The body of the result is
 * the text of the offer, at most "max_offer" bytes. */
FetchError fetch_offer(const FetchIo *io, const char *host, unsigned port, const char *session, const char *request_json,
                       size_t max_offer, int (*progress)(void *, size_t, size_t), void *progress_user, FetchResult *out);

void fetch_result_free(FetchResult *result);

const char *fetch_error_text(FetchError error);

#endif /* SR_FETCH_H */
