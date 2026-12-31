/* The fuzzer of the readers of the OverRosa game packets (slice S2 and S2b): the sound at a place, the sound to
 * the player, the screen widget, the effect, the appearance, the camera, the world, the marker, the status, the shop and the tag (libFuzzer with AddressSanitizer). The input goes to each reader in a
 * buffer of exactly its size, so a read past the end is an error. A packet that a reader takes is written
 * again and read again: the second read must give the same fields. Build and run it with
 * tools\overfuzz.ps1. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/wire.h"

/* A packet that a reader takes is written again. The second read must match. The new packet can be shorter, because the writer drops an item that
 * the reader does not know. */
#define ROUND_TRIP(type, read, write)                                                        \
    do {                                                                                     \
        type first, second;                                                                  \
                                                                                             \
        if (read(packet, size, &first)) {                                                    \
            length = write(again, sizeof again, &first);                                     \
            if (length == 0 || length > size || !read(again, length, &second) || memcmp(&first, &second, sizeof first) != 0) \
                abort();                                                                     \
        }                                                                                    \
    } while (0)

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
        if (length == 0 || length > size || !wire_sound_read(again, length, &sound_again) ||
            memcmp(&sound, &sound_again, sizeof sound) != 0)
            abort();
    }
    if (wire_widget_read(packet, size, &widget)) {
        length = wire_widget_write(again, sizeof again, &widget);
        if (length == 0 || length > size || !wire_widget_read(again, length, &widget_again) ||
            memcmp(&widget, &widget_again, sizeof widget) != 0)
            abort();
    }
    ROUND_TRIP(WireEffect, wire_effect_read, wire_effect_write);
    ROUND_TRIP(WireCamera, wire_camera_read, wire_camera_write);
    ROUND_TRIP(WireWorld, wire_world_read, wire_world_write);
    ROUND_TRIP(WireMarker, wire_marker_read, wire_marker_write);
    ROUND_TRIP(WireStatus, wire_status_read, wire_status_write);
    ROUND_TRIP(WireShop, wire_shop_read, wire_shop_write);
    ROUND_TRIP(WireTeam, wire_team_read, wire_team_write);
    ROUND_TRIP(WireEntityState, wire_entity_state_read, wire_entity_state_write);
    ROUND_TRIP(WireMission, wire_mission_read, wire_mission_write);
    ROUND_TRIP(WireTag, wire_tag_read, wire_tag_write);
    ROUND_TRIP(WireTagShow, wire_tag_show_read, wire_tag_show_write);
    ROUND_TRIP(WireAppearance, wire_appearance_read, wire_appearance_write);
    ROUND_TRIP(WireText, wire_text_read, wire_text_write);
    ROUND_TRIP(WireStateAcks, wire_state_ack_read, wire_state_ack_write);
    {
        WireStateKey key;
        unsigned tenths;

        (void)wire_state_info(packet, size, &key, &tenths);
    }
    free(packet);
    return 0;
}
