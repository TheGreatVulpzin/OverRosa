/* Golden bytes of the OverRosa packets (wire.c). The projects that take the host (SubVulpes) and the clients that read
 * these packets depend on the exact bytes, so a byte that changes must be a decision: change WIRE_API or a type number,
 * write the change in docs/changes-for-hosts.md, and regenerate wire_golden.inc with "test_wire_golden --print".
 * Each packet is also read back and written again, and the two byte strings must match. */
#include <stdio.h>
#include <string.h>

#include "wire.h"

typedef struct Golden {
    const char *name;
    const char *hex;
} Golden;

#include "wire_golden.inc"

static int failures, checks, print_mode;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        fprintf(print_mode ? stderr : stdout, "FAIL %s\n", name);
    }
}

static void hex_of(const uint8_t *bytes, size_t length, char *out)
{
    size_t i;

    for (i = 0; i < length; i++)
        sprintf(out + i * 2, "%02x", bytes[i]);
    out[length * 2] = 0;
}

/* Compare the packet with the golden line of its name, or print the line in the mode that makes the .inc file. */
static void golden(const char *name, const uint8_t *packet, size_t length)
{
    char hex[1024];
    size_t i;

    hex_of(packet, length, hex);
    if (print_mode) {
        printf("    {\"%s\", \"%s\"},\n", name, hex);
        return;
    }
    for (i = 0; i < sizeof wire_golden / sizeof wire_golden[0]; i++)
        if (strcmp(wire_golden[i].name, name) == 0) {
            check(name, strcmp(wire_golden[i].hex, hex) == 0);
            if (strcmp(wire_golden[i].hex, hex) != 0)
                printf("  expected %s\n  got      %s\n", wire_golden[i].hex, hex);
            return;
        }
    check(name, 0);
    printf("  no golden line for %s\n", name);
}

int main(int argc, char **argv)
{
    uint8_t out[512], again[512];
    size_t n, m;
    int type;

    print_mode = argc > 1 && strcmp(argv[1], "--print") == 0;
    if (print_mode)
        printf("static const Golden wire_golden[] = {\n");
    {
        WireRing ring = {WIRE_API, 1, 0x01020304u, {1, 2, 3, 4, 5, 6, 7, 8}, 8080, 0}, back;
        uint8_t packet[WIRE_RING_SIZE + 6];
        size_t length = wire_ring_write(packet, sizeof packet, &ring);

        check("ring has the core size without features", length == WIRE_RING_SIZE);
        golden("ring", packet, length);
        ring.features = WIRE_FEATURE_APPEARANCE;
        length = wire_ring_write(packet, sizeof packet, &ring);
        check("ring with features has one item", length == WIRE_RING_SIZE + 6);
        golden("ring_features", packet, length);
        check("ring features read back", wire_ring_read(packet, length, &back) && back.features == WIRE_FEATURE_APPEARANCE);
        ring.features = 0;
        length = wire_ring_write(packet, sizeof packet, &ring);
        check("ring reads back", wire_ring_read(packet, length, &back) && back.wire_api == ring.wire_api && back.flags == ring.flags &&
                                  back.number == ring.number && back.http_port == ring.http_port && memcmp(back.session, ring.session, sizeof ring.session) == 0);
    }
    {
        WireAnswer answer = {WIRE_API, {0, 3, 2}, 1, 0x01020304u, {1, 2, 3, 4, 5, 6, 7, 8}, 0}, back;
        uint8_t packet[WIRE_ANSWER_SIZE + 6];
        size_t length = wire_answer_write(packet, sizeof packet, &answer);

        check("answer has the core size without features", length == WIRE_ANSWER_SIZE);
        golden("answer", packet, length);
        answer.features = WIRE_FEATURE_APPEARANCE;
        length = wire_answer_write(packet, sizeof packet, &answer);
        check("answer with features has one item", length == WIRE_ANSWER_SIZE + 6);
        golden("answer_features", packet, length);
        check("answer features read back", wire_answer_read(packet, length, &back) && back.features == WIRE_FEATURE_APPEARANCE);
        answer.features = 0;
        length = wire_answer_write(packet, sizeof packet, &answer);
        check("answer reads back", wire_answer_read(packet, length, &back) && back.wire_api == answer.wire_api && back.flags == answer.flags &&
                                    back.number == answer.number && memcmp(back.client, answer.client, 3) == 0 &&
                                    memcmp(back.session, answer.session, sizeof answer.session) == 0);
    }
#define ROUND(NAME, TYPE, WRITE, READ, ...)                                                                                      \
    do {                                                                                                                         \
        TYPE value = __VA_ARGS__, back;                                                                                          \
        n = WRITE(out, sizeof out, &value);                                                                                      \
        check(NAME " writes", n > 0);                                                                                            \
        golden(NAME, out, n);                                                                                                    \
        memset(&back, 0, sizeof back);                                                                                           \
        type = wire_type(out, n);                                                                                                \
        check(NAME " has a type", type >= 0);                                                                                    \
        check(NAME " reads back", READ(out, n, &back) != 0);                                                                     \
        m = WRITE(again, sizeof again, &back);                                                                                   \
        check(NAME " writes the same bytes", m == n && memcmp(out, again, n) == 0);                                              \
    } while (0)
    ROUND("sound", WireSound, wire_sound_write, wire_sound_read, {47, 1, {1.0f, 2.0f, 3.0f}, 0.5f, 1.0f});
    ROUND("sound_here", WireSound, wire_sound_write, wire_sound_read, {47, 0, {0.0f, 0.0f, 0.0f}, 1.0f, 1.0f});
    ROUND("widget", WireWidget, wire_widget_write, wire_widget_read, {WIRE_WIDGET_MESSAGE, 1, 50, 0, 0, 0, "Hello"});
    ROUND("widget_moving_bar", WireWidget, wire_widget_write, wire_widget_read, {WIRE_WIDGET_BAR, 3, 50, 0, 1, 1000, "Healing"});
    ROUND("effect", WireEffect, wire_effect_write, wire_effect_read, {14, 0, 0, {1.0f, 2.0f, 3.0f}, {0.0f, 1.0f, 0.0f}, 3, 1.5f, 0});
    ROUND("effect_of_item", WireEffect, wire_effect_write, wire_effect_read, {258, WIRE_LOOK_ITEM, 7, {1.0f, 2.0f, 3.0f}, {0}, 0, 0.0f, 0});
    ROUND("appearance_look", WireAppearance, wire_appearance_write, wire_appearance_read, {WIRE_LOOK_HUMAN, 5, 0, 0, 0, 0, 0, 0, 1030});
    ROUND("camera", WireCamera, wire_camera_write, wire_camera_read, {WIRE_CAMERA_HOLD, 0.0f, 30, {0, 0, 0}, {1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}});
    ROUND("world_tint", WireWorld, wire_world_write, wire_world_read, {WIRE_WORLD_TINT, 1, 20, 0, {10, 20, 30, 100}});
    ROUND("world_fog", WireWorld, wire_world_write, wire_world_read, {WIRE_WORLD_FOG, 1, 100, 500, {40, 50, 60, 0}});
    ROUND("world_hour_forever", WireWorld, wire_world_write, wire_world_read, {WIRE_WORLD_HOUR, 1, 0, 1830, {0, 0, 0, 0}});
    ROUND("world_clear", WireWorld, wire_world_write, wire_world_read, {WIRE_WORLD_AMBIENT, 0, 0, 0, {0, 0, 0, 0}});
    ROUND("marker", WireMarker, wire_marker_write, wire_marker_read, {WIRE_MARKER_PLACE, 2, 100, {1.0f, 2.0f, 3.0f}, {255, 0, 0}, "Goal"});
    ROUND("status", WireStatus, wire_status_write, wire_status_read, {2, 258, 200});
    ROUND("status_clear", WireStatus, wire_status_write, wire_status_read, {15, 0, 0});
    ROUND("shop", WireShop, wire_shop_write, wire_shop_read, {258, 3, 2, {{1, WIRE_SHOP_LIMIT, 5, 1500}, {15, 0, WIRE_SHOP_NO_STOCK, 70000}}});
    ROUND("shop_clear", WireShop, wire_shop_write, wire_shop_read, {258, 3, 0, {{0, 0, 0, 0}}});
    ROUND("team_base", WireTeam, wire_team_write, wire_team_read, {255, WIRE_TEAM_BASE, 1, {1600.0f, 1064.0f}, 0});
    ROUND("team_price", WireTeam, wire_team_write, wire_team_read, {8, WIRE_TEAM_PRICE, 1, {0.0f, 0.0f}, 70000});
    ROUND("team_clear", WireTeam, wire_team_write, wire_team_read, {8, WIRE_TEAM_PRICE, 0, {0.0f, 0.0f}, 0});
    ROUND("entity_state", WireEntityState, wire_entity_state_write, wire_entity_state_read, {WIRE_LOOK_OBJECT, 258, 0x80000005u, WIRE_ENTITY_STATE_FLAGS});
    ROUND("entity_state_off", WireEntityState, wire_entity_state_write, wire_entity_state_read, {WIRE_LOOK_ITEM, 4095, 0, 0});
    ROUND("mission", WireMission, wire_mission_write, wire_mission_read,
          {47, 258, 2, WIRE_MISSION_FLAGS, 3, 17, 70000, 1500, 600, 2, {{WIRE_OBJECTIVE_COMPLETE, 1, 1}, {0, 2, 300}}, "7th Street", "Base", "Go"});
    ROUND("mission_clear", WireMission, wire_mission_write, wire_mission_read, {63, WIRE_NO_MISSION});
    ROUND("tag", WireTag, wire_tag_write, wire_tag_read,
          {WIRE_TAG_PLACE, 3, 0, 100, {1.0f, 2.0f, 3.0f}, {255, 255, 0}, {0, 16, WIRE_STYLE_SHADOW, 255, 0}, 4, 48, 0, 0, 0, "Shop"});
    ROUND("tag_accents", WireTag, wire_tag_write, wire_tag_read,
          {WIRE_TAG_HUMAN, 3, 9, 100, {0.0f, 0.0f, 0.0f}, {255, 255, 0}, {0, 16, 0, 255, 0}, 0, 0, 0, 0, 0, "Capit\xc3\xa3o"});
    ROUND("text", WireText, wire_text_write, wire_text_read, {WIRE_TEXT_TITLE, 50, {255, 255, 255}, {0, 24, WIRE_STYLE_SHADOW, 255, 0}, "Welcome"});
    ROUND("tag_show", WireTagShow, wire_tag_show_write, wire_tag_show_read, {0, 4, 1});
    ROUND("appearance", WireAppearance, wire_appearance_write, wire_appearance_read, {WIRE_LOOK_HUMAN, 5, 2, 1, 1, 0x8000000fu, 64});
    ROUND("appearance_game", WireAppearance, wire_appearance_write, wire_appearance_read, {WIRE_LOOK_HUMAN, 7, WIRE_APPEARANCE_BODY_GAME, 0, 0, 0, 0});
    ROUND("state_ack", WireStateAcks, wire_state_ack_write, wire_state_ack_read, {2, {{{WIRE_TYPE_APPEARANCE, WIRE_LOOK_HUMAN, 5}, 7}, {{WIRE_TYPE_WORLD, 0, 0}, 9}}});
    {
        /* The appearance with no item takes the default of the record: the core only. */
        WireAppearance bare = {WIRE_LOOK_HUMAN, 5, 2, 1, 0, 0, 0, 0, 0}, back;

        n = wire_appearance_write(out, sizeof out, &bare);
        check("appearance without items is the core", n == WIRE_APPEARANCE_SIZE);
        golden("appearance_bare", out, n);
        check("appearance bare reads back", wire_appearance_read(out, n, &back) && back.has_parts == 0 && back.scale == 0);
    }
    {
        /* The rules of the item list, on an appearance packet (core 10 bytes). */
        WireAppearance look = {WIRE_LOOK_ITEM, 7, 3}, back;
        uint8_t packet[WIRE_PACKET_MAX];
        uint8_t one = 1, token[4] = {9, 8, 7, 6};
        size_t core, length;
        WireItems items;
        const WireGamePoint point = {3, 0x0405};
        const WireStamp stamp = {0x0102, token, &point};

        core = wire_appearance_write(packet, sizeof packet, &look);
        check("appearance core", core == WIRE_APPEARANCE_SIZE);
        length = wire_item_add(packet, sizeof packet, core, core, 50, &one, 1);
        check("an unknown optional item is skipped", length == core + 3 && wire_appearance_read(packet, length, &back) && back.body == 3);
        length = wire_item_add(packet, sizeof packet, core, core, WIRE_ITEM_GREASE_FIRST, &one, 0);
        check("a grease item is skipped", length == core + 2 && wire_appearance_read(packet, length, &back));
        length = wire_item_add(packet, sizeof packet, core, core, 200, &one, 1);
        check("an unknown critical item makes the packet bad", length == core + 3 && !wire_appearance_read(packet, length, &back) &&
                                                                  back.body == 0);
        check("id 0 is refused by the writer", wire_item_add(packet, sizeof packet, core, core, 0, &one, 1) == 0);
        length = wire_item_add(packet, sizeof packet, core, core, 50, &one, 1);
        check("an id twice is refused by the writer", wire_item_add(packet, sizeof packet, length, core, 50, &one, 1) == 0);
        memcpy(out, packet, length);
        out[length] = 50;
        out[length + 1] = 0;
        check("an id twice makes the packet bad", !wire_appearance_read(out, length + 2, &back));
        out[core] = 0;
        check("id 0 makes the packet bad", !wire_appearance_read(out, length, &back));
        length = core;
        out[length] = 50;
        out[length + 1] = 5;
        check("an item longer than the packet makes it bad", !wire_appearance_read(out, length + 3, &back));
        out[length] = 50;
        check("half an item makes the packet bad", !wire_appearance_read(out, length + 1, &back));
        length = wire_stamp(packet, sizeof packet, core, &stamp);
        check("stamp adds sequence, token and point", length == core + 4 + 6 + 6 && wire_packet_items(packet, length, &items) && items.has_sequence &&
                                                items.sequence == 0x0102 && items.has_token && memcmp(items.token, token, 4) == 0 && items.has_point &&
                                                items.point.round == 3 && items.point.event == 0x0405);
        check("the packet with a stamp still reads", wire_appearance_read(packet, length, &back));
        golden("appearance_stamped", packet, length);
        packet[core] = WIRE_ITEM_SEQUENCE;
        packet[core + 1] = 3;
        check("a known item with a wrong length makes the packet bad", !wire_appearance_read(packet, length, &back));
        length = core + 2;
        packet[core] = 60;
        packet[core + 1] = 0;
        check("an item with no value is good", wire_appearance_read(packet, length, &back));
        memset(out, 0, sizeof out);
        memcpy(out, packet, core);
        check("a packet past WIRE_PACKET_MAX is refused", !wire_items_read(out, WIRE_PACKET_MAX + 1, core, NULL));
    }
    if (print_mode) {
        printf("};\n");
        return 0;
    }
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
