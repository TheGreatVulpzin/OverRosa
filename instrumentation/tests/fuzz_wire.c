/* The fuzzer of the readers of the OverRosa game packets (slice S2): the sound at a place, the sound to
 * the player and the screen widget (libFuzzer with AddressSanitizer). The input goes to each reader in a
 * buffer of exactly its size, so a read past the end is an error. A packet that a reader takes is written
 * again and read again: the second read must give the same fields. Build and run it with
 * tools\overfuzz.ps1. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/wire.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t *packet = malloc(size == 0 ? 1 : size);
    uint8_t again[WIRE_GAME_PACKET_MAX];
    WireSound sound, sound_again;
    WireWidget widget, widget_again;
    size_t length;

    if (packet == NULL)
        return 0;
    memcpy(packet, data, size);
    if (wire_sound_read(packet, size, &sound)) {
        length = wire_sound_write(again, sizeof again, &sound);
        if (length != size || !wire_sound_read(again, length, &sound_again) ||
            memcmp(&sound, &sound_again, sizeof sound) != 0)
            abort();
    }
    if (wire_widget_read(packet, size, &widget)) {
        length = wire_widget_write(again, sizeof again, &widget);
        if (length != size || !wire_widget_read(again, length, &widget_again) ||
            memcmp(&widget, &widget_again, sizeof widget) != 0)
            abort();
    }
    free(packet);
    return 0;
}
