#include "url_fetch.h"

#include <stdlib.h>
#include <string.h>

#include "sha256.h"

/* ---- the default trusted hosts ---- */

/* The same list as github_hosts in src/common/offer.c: a test compares the two. */
static const char *const default_trusted[] = {"github.com", "raw.githubusercontent.com", "release-assets.githubusercontent.com",
                                              "objects.githubusercontent.com"};

const char *const *url_default_trusted(int *count)
{
    *count = (int)(sizeof default_trusted / sizeof default_trusted[0]);
    return default_trusted;
}

/* ---- the address ---- */

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int ends_with(const char *text, const char *tail)
{
    size_t length = strlen(text), tail_length = strlen(tail);

    return length >= tail_length && strcmp(text + length - tail_length, tail) == 0;
}

/* A name of letters, digits, dots and hyphens. Each label has 1 to 63 characters and does not start or end
 * with a hyphen. A name with only digits and dots (an IPv4 address) is refused, and so is a name with one
 * label (it covers "localhost") and a name of the local machine. */
static int host_ok(const char *host)
{
    size_t length = strlen(host), label = 0, i;
    int dots = 0, letter = 0;

    if (length == 0 || length > URL_HOST_MAX)
        return 0;
    for (i = 0; i < length; i++) {
        char c = host[i];

        if (c == '.') {
            if (label == 0 || host[i - 1] == '-')
                return 0;
            label = 0;
            dots++;
            continue;
        }
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
            return 0;
        if (c == '-' && label == 0)
            return 0;
        if (c >= 'a' && c <= 'z')
            letter = 1;
        if (++label > 63)
            return 0;
    }
    if (label == 0 || host[length - 1] == '-' || dots == 0 || !letter)
        return 0;
    if (ends_with(host, ".localhost") || ends_with(host, ".local") || ends_with(host, ".internal") || ends_with(host, ".lan"))
        return 0;
    return 1;
}

int url_parse(const char *url, char *host, char *path)
{
    size_t length = strlen(url), at = 8, start, i;

    if (length < 9 || length >= URL_MAX)
        return 0;
    for (i = 0; i < 8; i++)
        if (lower((unsigned char)url[i]) != "https://"[i])
            return 0;
    for (i = 0; i < length; i++)
        if ((unsigned char)url[i] <= 0x20 || (unsigned char)url[i] >= 0x7f || url[i] == '#')
            return 0;
    start = at;
    while (at < length && url[at] != '/' && url[at] != '?')
        at++;
    /* No user name, no port and no IPv6 address. */
    for (i = start; i < at; i++)
        if (url[i] == '@' || url[i] == ':' || url[i] == '[' || url[i] == ']' || url[i] == '\\')
            return 0;
    if (at - start == 0 || at - start > URL_HOST_MAX)
        return 0;
    for (i = 0; i < at - start; i++)
        host[i] = (char)lower((unsigned char)url[start + i]);
    host[at - start] = 0;
    if (!host_ok(host))
        return 0;
    if (at == length || url[at] == '?') {
        path[0] = '/';
        memcpy(path + 1, url + at, length - at + 1);
    } else {
        memcpy(path, url + at, length - at + 1);
    }
    return 1;
}

int url_host_of(const char *url, char *host)
{
    char path[URL_MAX + 1];

    return url_parse(url, host, path);
}

/* ---- the address that a name gives ---- */

static int v4_public(const unsigned char *a)
{
    if (a[0] == 0 || a[0] == 10 || a[0] == 127)
        return 0;
    if (a[0] == 100 && a[1] >= 64 && a[1] <= 127)
        return 0;
    if (a[0] == 169 && a[1] == 254)
        return 0;
    if (a[0] == 172 && a[1] >= 16 && a[1] <= 31)
        return 0;
    if (a[0] == 192 && a[1] == 168)
        return 0;
    if (a[0] == 192 && a[1] == 0 && (a[2] == 0 || a[2] == 2))
        return 0;
    if (a[0] == 198 && (a[1] == 18 || a[1] == 19))
        return 0;
    if (a[0] == 198 && a[1] == 51 && a[2] == 100)
        return 0;
    if (a[0] == 203 && a[1] == 0 && a[2] == 113)
        return 0;
    /* Multicast, reserved and the broadcast address. */
    return a[0] < 224;
}

static int v6_public(const unsigned char *a)
{
    static const unsigned char mapped[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
    static const unsigned char nat64[12] = {0, 0x64, 0xff, 0x9b, 0, 0, 0, 0, 0, 0, 0, 0};

    if (memcmp(a, mapped, 12) == 0 || memcmp(a, nat64, 12) == 0)
        return v4_public(a + 12);
    /* 6to4 holds an IPv4 address in bytes 2 to 5. */
    if (a[0] == 0x20 && a[1] == 0x02)
        return v4_public(a + 2);
    /* Only the global unicast range 2000::/3 is public. This also refuses ::, ::1, the unique local range
     * (fc00::/7), the link local range (fe80::/10) and multicast (ff00::/8). */
    if ((a[0] & 0xe0) != 0x20)
        return 0;
    if (a[0] == 0x20 && a[1] == 0x01) {
        /* Documentation (2001:db8::/32) and Teredo (2001::/32). */
        if (a[2] == 0x0d && a[3] == 0xb8)
            return 0;
        if (a[2] == 0 && a[3] == 0)
            return 0;
    }
    return 1;
}

int url_ip_public(int family, const unsigned char *address)
{
    if (address == NULL)
        return 0;
    if (family == URL_IPV4)
        return v4_public(address);
    if (family == URL_IPV6)
        return v6_public(address);
    return 0;
}

static int in_list(const char *const *list, int count, const char *host)
{
    int i;

    for (i = 0; list != NULL && i < count; i++)
        if (list[i] != NULL && strcmp(list[i], host) == 0)
            return 1;
    return 0;
}

int url_host_allowed(const UrlPolicy *policy, const char *host)
{
    return in_list(policy->trusted, policy->trusted_count, host);
}

/* ---- the download ---- */

typedef enum Hop { HOP_DONE, HOP_RETRY, HOP_FAIL } Hop;

static int redirect_status(int status)
{
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

/* Follow one chain of addresses from "url". HOP_RETRY: an answer 403 or 404 after a redirect (a signed address
 * that expired), so the caller may ask the first address again. */
static Hop follow(const UrlIo *io, const UrlPolicy *policy, const char *url, const char *sha256, uint32_t size, uint64_t deadline,
                  int (*progress)(void *, size_t, size_t), void *progress_user, FetchResult *out, FetchError *error)
{
    char current[URL_MAX + 1];
    int hop;

    if (strlen(url) >= sizeof current) {
        *error = FETCH_ERR_REQUEST;
        return HOP_FAIL;
    }
    strcpy(current, url);
    for (hop = 0; hop <= URL_MAX_REDIRECTS; hop++) {
        char host[URL_HOST_MAX + 1], path[URL_MAX + 1];
        UrlReply reply;
        uint64_t now = io->now_ms(io->context);
        unsigned left;
        FetchError got;

        if (!url_parse(current, host, path) || !url_host_allowed(policy, host)) {
            *error = FETCH_ERR_REQUEST;
            return HOP_FAIL;
        }
        if (now >= deadline) {
            *error = FETCH_ERR_TIMEOUT;
            return HOP_FAIL;
        }
        left = (unsigned)(deadline - now);
        memset(&reply, 0, sizeof reply);
        got = io->get(io->context, host, path, size, (int64_t)size, left, progress, progress_user, &reply);
        out->status = reply.status;
        if (got != FETCH_OK) {
            free(reply.body);
            *error = got;
            return HOP_FAIL;
        }
        if (reply.status == 200) {
            char digest[65];

            if (reply.body == NULL || reply.length != size) {
                free(reply.body);
                *error = FETCH_ERR_SIZE;
                return HOP_FAIL;
            }
            sha256_buffer(reply.body, reply.length, digest);
            if (strcmp(digest, sha256) != 0) {
                free(reply.body);
                *error = FETCH_ERR_HASH;
                return HOP_FAIL;
            }
            out->body = reply.body;
            out->length = reply.length;
            *error = FETCH_OK;
            return HOP_DONE;
        }
        free(reply.body);
        if (redirect_status(reply.status)) {
            if (reply.location[0] == 0 || strlen(reply.location) >= sizeof current) {
                *error = FETCH_ERR_HEADER;
                return HOP_FAIL;
            }
            strcpy(current, reply.location);
            continue;
        }
        *error = FETCH_ERR_HTTP;
        return hop > 0 && (reply.status == 403 || reply.status == 404) ? HOP_RETRY : HOP_FAIL;
    }
    /* More redirects than the rule allows. */
    *error = FETCH_ERR_REQUEST;
    return HOP_FAIL;
}

FetchError url_fetch_file(const UrlIo *io, const UrlPolicy *policy, const char *url, const char *sha256, uint32_t size,
                          uint32_t max_file, unsigned total_ms, int (*progress)(void *, size_t, size_t),
                          void *progress_user, FetchResult *out)
{
    uint64_t deadline;
    FetchError error = FETCH_ERR_REQUEST;
    int attempt;

    memset(out, 0, sizeof *out);
    if (io == NULL || io->get == NULL || io->now_ms == NULL || policy == NULL || url == NULL || sha256 == NULL || size == 0 ||
        size > max_file)
        return FETCH_ERR_REQUEST;
    deadline = io->now_ms(io->context) + (total_ms != 0 ? total_ms : FETCH_FILE_MS);
    for (attempt = 0; attempt < 2; attempt++) {
        Hop result = follow(io, policy, url, sha256, size, deadline, progress, progress_user, out, &error);

        if (result != HOP_RETRY)
            return error;
    }
    return error;
}
