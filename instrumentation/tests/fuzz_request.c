/* The fuzzer of the offer request and of the handshake packets (libFuzzer with AddressSanitizer).
 * Build and run it with tools\overfuzz.ps1. The first byte of an input picks what the rest feeds:
 * the reader of the offer request, or the readers of the ring and of the answer. */
#include <stddef.h>
#include <stdint.h>

#include "../../src/common/wire.h"
#include "../../src/host/host_request.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size == 0)
        return 0;
    if (data[0] & 1) {
        HostRequest request;

        host_request_parse((const char *)data + 1, size - 1, &request);
    } else {
        WireRing ring;
        WireAnswer answer;
        uint8_t again[WIRE_ANSWER_SIZE];

        (void)wire_type(data + 1, size - 1);
        if (wire_ring_read(data + 1, size - 1, &ring))
            wire_ring_write(again, sizeof again, &ring);
        if (wire_answer_read(data + 1, size - 1, &answer))
            wire_answer_write(again, sizeof again, &answer);
    }
    return 0;
}
