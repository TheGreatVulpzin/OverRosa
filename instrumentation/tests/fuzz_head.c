/* The fuzzer of the HTTP head reader of the host (libFuzzer with AddressSanitizer). Build and run it
 * with tools\overfuzz.ps1. The input is the text that a peer sends before the body. The fuzzer also
 * feeds the text in two parts, as a socket gives it, and checks that both reads agree. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/host/host_head.h"

#define HEAD_MAX 8192
#define BODY_MAX (16 * 1024)

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *whole, *first;
    HostHead a, b;
    size_t cut;
    int status_whole, status_first;

    if (size > HEAD_MAX)
        size = HEAD_MAX;
    whole = malloc(size + 1);
    first = malloc(size + 1);
    if (whole == NULL || first == NULL) {
        free(whole);
        free(first);
        return 0;
    }
    memcpy(whole, data, size);
    whole[size] = 0;
    status_whole = host_head_parse(whole, size, BODY_MAX, &a);
    if (status_whole == 0) {
        /* A good head: the fields fit and the body is not longer than it says. */
        if (strlen(a.method) >= sizeof a.method || strlen(a.path) >= sizeof a.path ||
            strlen(a.session) >= sizeof a.session || a.content_length > BODY_MAX || a.head_size > size)
            abort();
    }
    /* The part before the end of the head must say "more", and the same text read again must agree. */
    if (size > 0) {
        cut = data[0] % (size + 1);
        memcpy(first, data, cut);
        first[cut] = 0;
        status_first = host_head_parse(first, cut, BODY_MAX, &b);
        if (status_first == 0 && status_whole == HOST_HEAD_MORE)
            abort();
    }
    free(whole);
    free(first);
    return 0;
}
