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
        WireRing ring = {WIRE_API, 1, 0x01020304u, {1, 2, 3, 4, 5, 6, 7, 8}, 8080}, back;
        uint8_t packet[WIRE_RING_SIZE];

        wire_ring_write(packet, &ring);
        golden("ring", packet, sizeof packet);
        check("ring reads back", wire_ring_read(packet, sizeof packet, &back) && back.api == ring.api && back.flags == ring.flags &&
                                  back.number == ring.number && back.http_port == ring.http_port && memcmp(back.session, ring.session, sizeof ring.session) == 0);
    }
    {
        WireAnswer answer = {WIRE_API, {0, 3, 2}, 1, 0x01020304u, {1, 2, 3, 4, 5, 6, 7, 8}}, back;
        uint8_t packet[WIRE_ANSWER_SIZE];

        wire_answer_write(packet, &answer);
        golden("answer", packet, sizeof packet);
        check("answer reads back", wire_answer_read(packet, sizeof packet, &back) && back.api == answer.api && back.flags == answer.flags &&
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
    ROUND("widget", WireWidget, wire_widget_write, wire_widget_read, {WIRE_WIDGET_MESSAGE, 1, 50, 0, "Hello"});
    ROUND("effect", WireEffect, wire_effect_write, wire_effect_read, {WIRE_EFFECT_SPARKS, 3, 0, 1.5f, {1.0f, 2.0f, 3.0f}, {0.0f, 1.0f, 0.0f}});
    ROUND("look", WireLook, wire_look_write, wire_look_read, {WIRE_LOOK_HUMAN, 5, 0, 1030});
    ROUND("camera", WireCamera, wire_camera_write, wire_camera_read, {WIRE_CAMERA_HOLD, 0.0f, 30, {0, 0, 0}, {1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}});
    ROUND("tint", WireTint, wire_tint_write, wire_tint_read, {{10, 20, 30, 100}, 20});
    ROUND("sky", WireSky, wire_sky_write, wire_sky_read, {WIRE_SKY_FOG, 500.0f, {40, 50, 60}, 100});
    ROUND("marker", WireMarker, wire_marker_write, wire_marker_read, {WIRE_MARKER_PLACE, 2, 100, {1.0f, 2.0f, 3.0f}, {255, 0, 0}, "Goal"});
    ROUND("tag", WireTag, wire_tag_write, wire_tag_read,
          {WIRE_TAG_PLACE, 3, 0, 100, {1.0f, 2.0f, 3.0f}, {255, 255, 0}, {0, 16, WIRE_STYLE_SHADOW, 255, 0}, 4, 48, 0, 0, 0, "Shop"});
    ROUND("text", WireText, wire_text_write, wire_text_read, {WIRE_TEXT_TITLE, 50, {255, 255, 255}, {0, 24, WIRE_STYLE_SHADOW, 255, 0}, "Welcome"});
    ROUND("tag_show", WireTagShow, wire_tag_show_write, wire_tag_show_read, {0, 4, 1});
    if (print_mode) {
        printf("};\n");
        return 0;
    }
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
