/* Download one file from an HTTPS address with WinHTTP and the rules of the client, for a manual test against
 * a real web server. Usage: url_probe <address> <size> <sha256> [allowed host]. It prints what happened and
 * keeps the bytes in memory only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/client/overrosa/url_fetch.h"
#include "../../src/client/overrosa/url_winhttp.h"

int main(int argc, char **argv)
{
    UrlPolicy policy;
    const char *allowed[1];
    FetchResult result;
    FetchError error;
    char host[URL_HOST_MAX + 1];

    if (argc < 4) {
        printf("usage: url_probe <address> <size> <sha256> [allowed host]\n");
        return 2;
    }
    memset(&policy, 0, sizeof policy);
    policy.trusted = url_default_trusted(&policy.trusted_count);
    if (argc > 4) {
        allowed[0] = argv[4];
        policy.allowed = allowed;
        policy.allowed_count = 1;
    }
    if (url_host_of(argv[1], host))
        printf("host: %s, %s\n", host, url_host_allowed(&policy, host) ? "allowed" : "NOT allowed");
    else
        printf("the address breaks a rule\n");
    error = url_fetch_file(url_winhttp_io(), &policy, argv[1], argv[3], (uint32_t)strtoul(argv[2], NULL, 10), 64u * 1024 * 1024, 120000, NULL, NULL, &result);
    printf("result: %s, last status %d, %u bytes\n", fetch_error_text(error), result.status, (unsigned)result.length);
    free(result.body);
    return error == FETCH_OK ? 0 : 1;
}
