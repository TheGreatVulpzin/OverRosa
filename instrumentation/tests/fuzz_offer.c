/* The fuzzer of the reader of an offer (libFuzzer with AddressSanitizer, both from MSVC).
 * Build and run it with tools\fuzz_offer.bat. The first byte of an input picks the limits: the
 * default limits, or small limits that make the size checks happen with short inputs. */
#include <stddef.h>
#include <stdint.h>

#include "../../src/common/offer.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OfferLimits limits = offer_default_limits();
    Offer offer;

    if (size == 0)
        return 0;
    if (data[0] & 1) {
        limits.file = 100;
        limits.mod = 150;
        limits.total = 200;
    }
    if (offer_parse((const char *)data + 1, size - 1, &limits, &offer) == OFFER_ERR_NONE)
        offer_free(&offer);
    return 0;
}
