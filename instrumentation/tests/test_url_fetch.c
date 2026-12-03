/* Tests of the download from external HTTPS addresses (src/client/overrosa/url_fetch.c) against a fake web.
 * The fake web is a table of answers by host and path, so redirects, expired signed addresses, a bad hash, a
 * wrong size and hostile addresses all run in a few milliseconds and the same way each time. It links only
 * url_fetch.c and sha256.c. Exit code 0 means that every check passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/overrosa/url_fetch.h"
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

/* ---- the fake web ---- */

enum { MAX_PAGES = 16 };

typedef struct Page {
    char host[64];
    char path[128];
    int status;
    char location[URL_MAX + 1];
    const char *body;
    size_t body_length;
    /* How many times the page was asked, and how many answers it gives with its status before it gives 200. */
    int asked;
    int fail_until;
} Page;

typedef struct Web {
    Page pages[MAX_PAGES];
    int page_count;
    uint64_t clock;
    uint64_t step;
    int calls;
    /* The last request. */
    char last_host[64];
    char last_path[128];
    unsigned last_total_ms;
    int cancel_after;
} Web;

static Web web;

static void web_reset(void)
{
    memset(&web, 0, sizeof web);
    web.cancel_after = -1;
}

static Page *add_page(const char *host, const char *path, int status, const char *location, const char *body, size_t length)
{
    Page *page = &web.pages[web.page_count++];

    snprintf(page->host, sizeof page->host, "%s", host);
    snprintf(page->path, sizeof page->path, "%s", path);
    page->status = status;
    snprintf(page->location, sizeof page->location, "%s", location);
    page->body = body;
    page->body_length = length;
    return page;
}

static uint64_t web_now(void *context)
{
    (void)context;
    web.clock += web.step;
    return web.clock;
}

static FetchError web_get(void *context, const char *host, const char *path, size_t max_body, int64_t expected_size, unsigned total_ms,
                          int (*progress)(void *, size_t, size_t), void *progress_user, UrlReply *reply)
{
    int i;

    (void)context;
    web.calls++;
    snprintf(web.last_host, sizeof web.last_host, "%s", host);
    snprintf(web.last_path, sizeof web.last_path, "%s", path);
    web.last_total_ms = total_ms;
    if (web.cancel_after >= 0 && web.calls > web.cancel_after && progress != NULL && progress(progress_user, 1, 2))
        return FETCH_ERR_CANCELED;
    for (i = 0; i < web.page_count; i++) {
        Page *page = &web.pages[i];
        int status;

        if (strcmp(page->host, host) != 0 || strcmp(page->path, path) != 0)
            continue;
        status = page->asked++ < page->fail_until ? 404 : page->status;
        reply->status = status;
        if (status == 200) {
            if (expected_size >= 0 && (int64_t)page->body_length != expected_size)
                return FETCH_ERR_SIZE;
            if (page->body_length > max_body)
                return FETCH_ERR_SIZE;
            reply->body = malloc(page->body_length + 1);
            if (reply->body == NULL)
                return FETCH_ERR_MEMORY;
            memcpy(reply->body, page->body, page->body_length);
            reply->body[page->body_length] = 0;
            reply->length = page->body_length;
        } else {
            snprintf(reply->location, sizeof reply->location, "%s", page->location);
        }
        return FETCH_OK;
    }
    reply->status = 404;
    return FETCH_OK;
}

static const UrlIo io = {NULL, web_get, web_now};

static int stop_now(void *user, size_t got, size_t total)
{
    (void)user;
    (void)got;
    (void)total;
    return 1;
}

/* ---- the tests ---- */

static const char file_body[] = "hello, the file of a mod";
static char file_hash[65];

static FetchError get(const UrlPolicy *policy, const char *url, FetchResult *result)
{
    return url_fetch_file(&io, policy, url, file_hash, (uint32_t)sizeof file_body - 1, 1024, 0, NULL, NULL, result);
}

static UrlPolicy default_policy(void)
{
    UrlPolicy policy;

    memset(&policy, 0, sizeof policy);
    policy.trusted = url_default_trusted(&policy.trusted_count);
    return policy;
}

static void test_parse(void)
{
    char host[URL_HOST_MAX + 1], path[URL_MAX + 1], long_url[URL_MAX + 100];

    check("parse: a plain address", url_parse("https://github.com/a/b.csm", host, path) && strcmp(host, "github.com") == 0 && strcmp(path, "/a/b.csm") == 0);
    check("parse: upper case scheme and host", url_parse("HTTPS://GitHub.COM/X", host, path) && strcmp(host, "github.com") == 0 && strcmp(path, "/X") == 0);
    check("parse: no path", url_parse("https://github.com", host, path) && strcmp(path, "/") == 0);
    check("parse: a query without a path", url_parse("https://github.com?a=1", host, path) && strcmp(path, "/?a=1") == 0);
    check("parse: a query", url_parse("https://github.com/a?b=c&d=e", host, path) && strcmp(path, "/a?b=c&d=e") == 0);
    check("parse: percent signs stay", url_parse("https://github.com/a%20b", host, path) && strcmp(path, "/a%20b") == 0);
    check("parse: http is refused", !url_parse("http://github.com/a", host, path));
    check("parse: ftp is refused", !url_parse("ftp://github.com/a", host, path));
    check("parse: no scheme", !url_parse("github.com/a", host, path));
    check("parse: empty", !url_parse("", host, path));
    check("parse: only the scheme", !url_parse("https://", host, path));
    check("parse: an IPv4 address", !url_parse("https://1.2.3.4/a", host, path));
    check("parse: an IPv6 address", !url_parse("https://[::1]/a", host, path));
    check("parse: a number host", !url_parse("https://2130706433/a", host, path));
    check("parse: localhost", !url_parse("https://localhost/a", host, path));
    check("parse: a name under localhost", !url_parse("https://x.localhost/a", host, path));
    check("parse: a local name", !url_parse("https://printer.local/a", host, path));
    check("parse: an internal name", !url_parse("https://db.internal/a", host, path));
    check("parse: a name with one label", !url_parse("https://intranet/a", host, path));
    check("parse: a user name", !url_parse("https://user@github.com/a", host, path));
    check("parse: a user and a password", !url_parse("https://user:pw@github.com/a", host, path));
    check("parse: a port", !url_parse("https://github.com:443/a", host, path));
    check("parse: a trick with an at sign", !url_parse("https://github.com@evil.example/a", host, path));
    check("parse: a fragment", !url_parse("https://github.com/a#b", host, path));
    check("parse: a space", !url_parse("https://github.com/a b", host, path));
    check("parse: a control character", !url_parse("https://github.com/a\x01", host, path));
    check("parse: a high byte", !url_parse("https://github.com/a\xc3\xa9", host, path));
    check("parse: a backslash in the host", !url_parse("https://github.com\\@evil.example/a", host, path));
    check("parse: a host with an underscore", !url_parse("https://a_b.example/a", host, path));
    check("parse: a host with a trailing dot", !url_parse("https://github.com./a", host, path));
    check("parse: a host with an empty label", !url_parse("https://a..example/a", host, path));
    check("parse: a host that starts with a dot", !url_parse("https://.example/a", host, path));
    check("parse: a label that starts with a hyphen", !url_parse("https://-a.example/a", host, path));
    check("parse: a label that ends with a hyphen", !url_parse("https://a-.example/a", host, path));
    check("parse: a unicode host", !url_parse("https://g\xc3\xaft.example/a", host, path));
    memset(long_url, 'a', sizeof long_url);
    memcpy(long_url, "https://github.com/", 19);
    long_url[URL_MAX - 1] = 0;
    check("parse: the longest address fits", url_parse(long_url, host, path));
    long_url[URL_MAX] = 0;
    long_url[URL_MAX - 1] = 'a';
    check("parse: one more character does not fit", !url_parse(long_url, host, path));
    {
        char label[128];

        snprintf(label, sizeof label, "https://%s.example.com/a", "a123456789012345678901234567890123456789012345678901234567890123");
        check("parse: a label of 64 characters", !url_parse(label, host, path));
        snprintf(label, sizeof label, "https://%s.example.com/a", "a12345678901234567890123456789012345678901234567890123456789012");
        check("parse: a label of 63 characters", url_parse(label, host, path));
    }
    check("parse: host_of", url_host_of("https://Example.COM/x", host) && strcmp(host, "example.com") == 0);
}

static int ip4(unsigned a, unsigned b, unsigned c, unsigned dd)
{
    unsigned char bytes[4];

    bytes[0] = (unsigned char)a;
    bytes[1] = (unsigned char)b;
    bytes[2] = (unsigned char)c;
    bytes[3] = (unsigned char)dd;
    return url_ip_public(URL_IPV4, bytes);
}

/* An IPv6 address from 16 bytes given as a text of hex pairs. */
static int ip6(const char *hex)
{
    unsigned char bytes[16];
    int i;

    for (i = 0; i < 16; i++) {
        unsigned value;

        sscanf(hex + i * 2, "%2x", &value);
        bytes[i] = (unsigned char)value;
    }
    return url_ip_public(URL_IPV6, bytes);
}

static void test_ip_public(void)
{
    unsigned char four[4] = {8, 8, 8, 8};

    check("ip4: a public address", ip4(8, 8, 8, 8) && ip4(140, 82, 112, 3) && ip4(185, 199, 108, 133));
    check("ip4: this network", !ip4(0, 0, 0, 0) && !ip4(0, 1, 2, 3));
    check("ip4: private 10", !ip4(10, 0, 0, 1) && !ip4(10, 255, 255, 255));
    check("ip4: loopback", !ip4(127, 0, 0, 1) && !ip4(127, 255, 255, 254));
    check("ip4: shared address space", !ip4(100, 64, 0, 1) && !ip4(100, 127, 255, 255) && ip4(100, 63, 255, 255) && ip4(100, 128, 0, 1));
    check("ip4: link local", !ip4(169, 254, 169, 254) && ip4(169, 253, 0, 1) && ip4(169, 255, 0, 1));
    check("ip4: private 172", !ip4(172, 16, 0, 1) && !ip4(172, 31, 255, 255) && ip4(172, 15, 0, 1) && ip4(172, 32, 0, 1));
    check("ip4: private 192.168", !ip4(192, 168, 1, 1) && ip4(192, 167, 1, 1) && ip4(192, 169, 1, 1));
    check("ip4: protocol and documentation 192.0", !ip4(192, 0, 0, 1) && !ip4(192, 0, 2, 1) && ip4(192, 0, 1, 1));
    check("ip4: benchmark", !ip4(198, 18, 0, 1) && !ip4(198, 19, 255, 255) && ip4(198, 17, 0, 1) && ip4(198, 20, 0, 1));
    check("ip4: documentation 198.51.100 and 203.0.113", !ip4(198, 51, 100, 7) && !ip4(203, 0, 113, 7) && ip4(198, 51, 101, 7) && ip4(203, 0, 114, 7));
    check("ip4: multicast and reserved", !ip4(224, 0, 0, 1) && !ip4(239, 255, 255, 255) && !ip4(240, 0, 0, 1) && !ip4(255, 255, 255, 255));
    check("ip4: the last public block", ip4(223, 255, 255, 254));
    check("ip: a null address and a wrong family", !url_ip_public(URL_IPV4, NULL) && !url_ip_public(URL_IPV6, NULL) && !url_ip_public(0, four) &&
                                                      !url_ip_public(5, four));
    check("ip6: a public address", ip6("20014860486000000000000000008888") && ip6("2606470000000000000000006810f1d0") &&
                                      ip6("2a000000000000000000000000000001"));
    check("ip6: unspecified and loopback", !ip6("00000000000000000000000000000000") && !ip6("00000000000000000000000000000001"));
    check("ip6: unique local", !ip6("fc000000000000000000000000000001") && !ip6("fd123456789a00000000000000000001"));
    check("ip6: link local and site local", !ip6("fe800000000000000000000000000001") && !ip6("febf0000000000000000000000000001") &&
                                               !ip6("fec00000000000000000000000000001"));
    check("ip6: multicast", !ip6("ff020000000000000000000000000001"));
    check("ip6: documentation and Teredo", !ip6("20010db8000000000000000000000001") && !ip6("20010000000000000000000000000001"));
    check("ip6: the IPv4 address in a mapped address", !ip6("00000000000000000000ffff7f000001") && !ip6("00000000000000000000ffffc0a80101") &&
                                                          ip6("00000000000000000000ffff08080808"));
    check("ip6: the IPv4 address in a NAT64 address", !ip6("0064ff9b00000000000000007f000001") && !ip6("0064ff9b00000000000000000a000001") &&
                                                         ip6("0064ff9b000000000000000008080808"));
    check("ip6: the IPv4 address in a 6to4 address", !ip6("20027f000001000000000000000000" "01") && !ip6("2002c0a8010100000000000000000001") &&
                                                        ip6("20020808080800000000000000000001"));
    check("ip6: the old IPv4 compatible form", !ip6("00000000000000000000000008080808") && !ip6("0000000000000000000000007f000001"));
    check("ip6: the range below 2000::/3", !ip6("1fffffffffffffffffffffffffffffff") && !ip6("40000000000000000000000000000001") &&
                                              ip6("3fffffffffffffffffffffffffffffff"));
}

static void test_policy(void)
{
    UrlPolicy policy = default_policy();
    static const char *const allowed[1] = {"mods.example.org"};

    check("policy: github is trusted", url_host_allowed(&policy, "github.com"));
    check("policy: the host of the releases is trusted", url_host_allowed(&policy, "release-assets.githubusercontent.com"));
    check("policy: the old host of the releases is trusted", url_host_allowed(&policy, "objects.githubusercontent.com"));
    check("policy: no wildcard", !url_host_allowed(&policy, "evil.github.com"));
    check("policy: no suffix match", !url_host_allowed(&policy, "notgithub.com"));
    check("policy: another host", !url_host_allowed(&policy, "mods.example.org"));
    policy.allowed = allowed;
    policy.allowed_count = 1;
    check("policy: a host that the player allowed", url_host_allowed(&policy, "mods.example.org"));
    check("policy: an allowed host does not allow its parent", !url_host_allowed(&policy, "example.org"));
}

static void test_fetch(void)
{
    UrlPolicy policy = default_policy();
    FetchResult result;
    static const char *const allowed[1] = {"mods.example.org"};
    char url[URL_MAX + 1];
    int i;

    sha256_buffer(file_body, sizeof file_body - 1, file_hash);

    web_reset();
    add_page("github.com", "/a/f.csm", 200, "", file_body, sizeof file_body - 1);
    check("fetch: a direct file", get(&policy, "https://github.com/a/f.csm", &result) == FETCH_OK && result.length == sizeof file_body - 1 &&
                                       memcmp(result.body, file_body, result.length) == 0);
    free(result.body);
    check("fetch: one request", web.calls == 1 && strcmp(web.last_host, "github.com") == 0 && strcmp(web.last_path, "/a/f.csm") == 0);

    /* GitHub: 302 to a signed address on another host. */
    web_reset();
    add_page("github.com", "/o/r/releases/download/v1/f.csm", 302, "https://release-assets.githubusercontent.com/x/sig?a=1&b=2", NULL, 0);
    add_page("release-assets.githubusercontent.com", "/x/sig?a=1&b=2", 200, "", file_body, sizeof file_body - 1);
    check("fetch: a redirect to the host of the releases", get(&policy, "https://github.com/o/r/releases/download/v1/f.csm", &result) == FETCH_OK);
    free(result.body);
    check("fetch: two requests", web.calls == 2 && strcmp(web.last_host, "release-assets.githubusercontent.com") == 0);

    /* The signed address expired: the client asks the first address again, once. */
    web_reset();
    add_page("github.com", "/f", 302, "https://objects.githubusercontent.com/s", NULL, 0);
    add_page("objects.githubusercontent.com", "/s", 200, "", file_body, sizeof file_body - 1)->fail_until = 1;
    check("fetch: an expired signed address is asked again", get(&policy, "https://github.com/f", &result) == FETCH_OK);
    free(result.body);
    check("fetch: four requests for the second try", web.calls == 4);
    web_reset();
    add_page("github.com", "/f", 302, "https://objects.githubusercontent.com/s", NULL, 0);
    add_page("objects.githubusercontent.com", "/s", 200, "", file_body, sizeof file_body - 1)->fail_until = 5;
    check("fetch: the second try ends", get(&policy, "https://github.com/f", &result) == FETCH_ERR_HTTP && result.body == NULL && web.calls == 4);
    /* A 404 of the first address is not asked again. */
    web_reset();
    check("fetch: a 404 of the first address ends", get(&policy, "https://github.com/none", &result) == FETCH_ERR_HTTP && result.status == 404 && web.calls == 1);

    /* Hosts. */
    web_reset();
    add_page("mods.example.org", "/f", 200, "", file_body, sizeof file_body - 1);
    check("fetch: a host that is not trusted is not asked", get(&policy, "https://mods.example.org/f", &result) == FETCH_ERR_REQUEST && web.calls == 0);
    policy.allowed = allowed;
    policy.allowed_count = 1;
    check("fetch: a host that the player allowed", get(&policy, "https://mods.example.org/f", &result) == FETCH_OK);
    free(result.body);
    policy.allowed = NULL;
    policy.allowed_count = 0;

    /* A redirect to a host that is not allowed, to http, to an address with a rule broken. */
    web_reset();
    add_page("github.com", "/f", 302, "https://evil.example/f", NULL, 0);
    add_page("evil.example", "/f", 200, "", file_body, sizeof file_body - 1);
    check("fetch: a redirect to a host that is not allowed", get(&policy, "https://github.com/f", &result) == FETCH_ERR_REQUEST && web.calls == 1);
    web_reset();
    add_page("github.com", "/f", 302, "http://objects.githubusercontent.com/s", NULL, 0);
    check("fetch: a redirect to http", get(&policy, "https://github.com/f", &result) == FETCH_ERR_REQUEST && web.calls == 1);
    web_reset();
    add_page("github.com", "/f", 302, "https://127.0.0.1/s", NULL, 0);
    check("fetch: a redirect to an IP address", get(&policy, "https://github.com/f", &result) == FETCH_ERR_REQUEST && web.calls == 1);
    web_reset();
    add_page("github.com", "/f", 302, "/relative", NULL, 0);
    check("fetch: a relative redirect", get(&policy, "https://github.com/f", &result) == FETCH_ERR_REQUEST && web.calls == 1);
    web_reset();
    add_page("github.com", "/f", 302, "", NULL, 0);
    check("fetch: a redirect with no Location", get(&policy, "https://github.com/f", &result) == FETCH_ERR_HEADER);
    web_reset();
    add_page("github.com", "/f", 302, "https://github.com@evil.example/s", NULL, 0);
    check("fetch: a redirect with a user name", get(&policy, "https://github.com/f", &result) == FETCH_ERR_REQUEST && web.calls == 1);

    /* The number of hops: 3 redirects are allowed and a fourth is not. */
    web_reset();
    add_page("github.com", "/1", 301, "https://github.com/2", NULL, 0);
    add_page("github.com", "/2", 307, "https://github.com/3", NULL, 0);
    add_page("github.com", "/3", 308, "https://github.com/4", NULL, 0);
    add_page("github.com", "/4", 200, "", file_body, sizeof file_body - 1);
    check("fetch: 3 redirects", get(&policy, "https://github.com/1", &result) == FETCH_OK && web.calls == 4);
    free(result.body);
    web_reset();
    add_page("github.com", "/1", 301, "https://github.com/2", NULL, 0);
    add_page("github.com", "/2", 301, "https://github.com/3", NULL, 0);
    add_page("github.com", "/3", 301, "https://github.com/4", NULL, 0);
    add_page("github.com", "/4", 301, "https://github.com/5", NULL, 0);
    add_page("github.com", "/5", 200, "", file_body, sizeof file_body - 1);
    check("fetch: 4 redirects", get(&policy, "https://github.com/1", &result) == FETCH_ERR_REQUEST && result.body == NULL && web.calls == 4);
    web_reset();
    add_page("github.com", "/loop", 302, "https://github.com/loop", NULL, 0);
    check("fetch: a loop", get(&policy, "https://github.com/loop", &result) == FETCH_ERR_REQUEST && web.calls == 4);

    /* The bytes. */
    web_reset();
    add_page("github.com", "/f", 200, "", "hello, the file of a MOD", sizeof file_body - 1);
    check("fetch: a bad hash", get(&policy, "https://github.com/f", &result) == FETCH_ERR_HASH && result.body == NULL);
    web_reset();
    add_page("github.com", "/f", 200, "", "short", 5);
    check("fetch: a wrong size", get(&policy, "https://github.com/f", &result) == FETCH_ERR_SIZE && result.body == NULL);
    web_reset();
    add_page("github.com", "/f", 500, "", NULL, 0);
    check("fetch: a server error", get(&policy, "https://github.com/f", &result) == FETCH_ERR_HTTP && result.status == 500);
    web_reset();
    add_page("github.com", "/f", 204, "", NULL, 0);
    check("fetch: a status that is not a file", get(&policy, "https://github.com/f", &result) == FETCH_ERR_HTTP);

    /* The call of the caller. */
    web_reset();
    add_page("github.com", "/f", 200, "", file_body, sizeof file_body - 1);
    check("fetch: a size above the limit", url_fetch_file(&io, &policy, "https://github.com/f", file_hash, 2048, 1024, 0, NULL, NULL, &result) == FETCH_ERR_REQUEST && web.calls == 0);
    check("fetch: a size of 0", url_fetch_file(&io, &policy, "https://github.com/f", file_hash, 0, 1024, 0, NULL, NULL, &result) == FETCH_ERR_REQUEST);
    check("fetch: no address", url_fetch_file(&io, &policy, NULL, file_hash, 10, 1024, 0, NULL, NULL, &result) == FETCH_ERR_REQUEST);
    check("fetch: no policy", url_fetch_file(&io, NULL, "https://github.com/f", file_hash, 10, 1024, 0, NULL, NULL, &result) == FETCH_ERR_REQUEST);

    /* The time of the whole download. */
    web_reset();
    web.step = 40000;
    add_page("github.com", "/1", 302, "https://github.com/2", NULL, 0);
    add_page("github.com", "/2", 302, "https://github.com/3", NULL, 0);
    add_page("github.com", "/3", 200, "", file_body, sizeof file_body - 1);
    check("fetch: the time covers all hops", url_fetch_file(&io, &policy, "https://github.com/1", file_hash, (uint32_t)sizeof file_body - 1, 1024, 100000, NULL, NULL, &result) == FETCH_ERR_TIMEOUT &&
                                                  web.calls == 2);
    check("fetch: each hop gets the time that is left", web.last_total_ms <= 100000u);

    /* A stop by the player. */
    web_reset();
    web.cancel_after = 0;
    add_page("github.com", "/f", 200, "", file_body, sizeof file_body - 1);
    check("fetch: canceled", url_fetch_file(&io, &policy, "https://github.com/f", file_hash, (uint32_t)sizeof file_body - 1, 1024, 0, stop_now, NULL, &result) == FETCH_ERR_CANCELED);

    /* Addresses that the host of the offer may send: none of them reaches the fake web. */
    web_reset();
    add_page("github.com", "/f", 200, "", file_body, sizeof file_body - 1);
    {
        static const char *const bad[] = {"http://github.com/f", "https://github.com:8080/f", "https://127.0.0.1/f", "https://user@github.com/f",
                                          "https://github.com/f#x", "gopher://github.com/f", "file:///c:/windows/win.ini", "https://localhost/f"};

        for (i = 0; i < (int)(sizeof bad / sizeof bad[0]); i++) {
            snprintf(url, sizeof url, "%s", bad[i]);
            check(bad[i], get(&policy, url, &result) == FETCH_ERR_REQUEST);
        }
        check("fetch: no bad address was asked", web.calls == 0);
    }
}

int main(void)
{
    test_parse();
    test_ip_public();
    test_policy();
    test_fetch();
    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
