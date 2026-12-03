/* Download of a file from an external HTTPS address (the field "urls" of the offer). The rules are in
 * docs/protocol.md, "Downloads from urls". The code makes no connection of its own: it uses a UrlIo, so a test
 * gives it a fake web and the game gives it WinHTTP (url_winhttp.c).
 *
 * Every address of a server is hostile text. An address is used only when it is a plain HTTPS address
 * with a host name from the trusted list (or one that the player allowed), and every redirect passes the
 * same rules. The call sends no session token, no name and no cookie: the UrlIo has no way to send them.
 * The SHA-256 of the offer decides, so a file from any address is used only when its hash is right. */
#ifndef SR_URL_FETCH_H
#define SR_URL_FETCH_H

#include <stddef.h>
#include <stdint.h>

#include "fetch.h"

/* The longest address that the code reads. The offer allows 512 characters, but the redirect of a file server
 * to a signed address is longer (the one of a GitHub release has about 1000). */
#define URL_MAX 2048
#define URL_HOST_MAX 253
#define URL_MAX_REDIRECTS 3

/* The answer of one request. The UrlIo does not follow a redirect: it gives the status and the Location. */
typedef struct UrlReply {
    int status;
    /* The text of the header Location (empty when there is none), cut to URL_MAX characters. */
    char location[URL_MAX + 1];
    /* The body of a 200 answer, allocated with malloc, with a 0 byte after it. NULL otherwise. */
    unsigned char *body;
    size_t length;
} UrlReply;

typedef struct UrlIo {
    void *context;
    /* One GET of "https://<host><path>" on the port 443, with no redirect, no cookie, no credentials and no
     * header of the game. For a 200 answer, the I/O must not read more than "max_body" bytes of the body, and
     * must refuse a Content-Length that is not "expected_size" (when it is not -1). It reads no body for another
     * status. "total_ms" limits the whole call. The progress function is the one of FetchRequest. Return
     * FETCH_OK when it read an answer (the status is in the reply, any status), or another FetchError. */
    FetchError (*get)(void *context, const char *host, const char *path, size_t max_body, int64_t expected_size,
                      unsigned total_ms, int (*progress)(void *, size_t, size_t), void *progress_user, UrlReply *reply);
    /* A clock in milliseconds that never goes back. One time limit covers all the hops of a download. */
    uint64_t (*now_ms)(void *context);
} UrlIo;

/* The names of the hosts that the client may use. The match is exact, in lower case: no wildcard. */
typedef struct UrlPolicy {
    const char *const *trusted;
    int trusted_count;
    /* Hosts that the player allowed for this join. */
    const char *const *allowed;
    int allowed_count;
} UrlPolicy;

/* The default trusted hosts (GitHub and the host that its releases redirect to). */
const char *const *url_default_trusted(int *count);

/* Split an address into its host and its path (with the query). The host is turned into lower case. Return 1
 * when the address is a plain HTTPS address that the rules allow. "host" has URL_HOST_MAX + 1 bytes and "path"
 * has URL_MAX bytes. */
int url_parse(const char *url, char *host, char *path);

/* The families for url_ip_public. The address has 4 bytes (IPv4) or 16 bytes (IPv6), in network order. */
#define URL_IPV4 4
#define URL_IPV6 6

/* Say if an address that a host name gives is a public one. It is not when it is a private, a loopback, a link
 * local, a shared (carrier), a multicast, a reserved or a documentation address. An IPv4 address inside an IPv6
 * address (mapped, NAT64 or 6to4) follows the rules of the IPv4 address. The WinHTTP backend refuses a host that
 * has any address that is not public. */
int url_ip_public(int family, const unsigned char *address);

/* Say if the policy lets the client use this host. */
int url_host_allowed(const UrlPolicy *policy, const char *host);

/* The host of an address, when the address passes url_parse, else 0. For the screen that asks the player. */
int url_host_of(const char *url, char *host);

/* Get the file of an address. The size and the hash come from the offer. On an error the result has no body.
 * FETCH_ERR_REQUEST means that an address or a redirect broke a rule or that the host is not allowed. */
FetchError url_fetch_file(const UrlIo *io, const UrlPolicy *policy, const char *url, const char *sha256, uint32_t size,
                          uint32_t max_file, unsigned total_ms, int (*progress)(void *, size_t, size_t),
                          void *progress_user, FetchResult *out);

#endif /* SR_URL_FETCH_H */
