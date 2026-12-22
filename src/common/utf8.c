/* The rule of a text that a peer sends. See utf8.h. */
#include "utf8.h"

size_t utf8_read(const char *text, size_t length, unsigned *code)
{
    const unsigned char *s = (const unsigned char *)text;
    unsigned value, least;
    size_t size, i;

    if (length == 0)
        return 0;
    if (s[0] < 0x80) {
        *code = s[0];
        return 1;
    }
    if (s[0] >= 0xc2 && s[0] <= 0xdf) {
        size = 2;
        least = 0x80;
        value = s[0] & 0x1fu;
    } else if (s[0] >= 0xe0 && s[0] <= 0xef) {
        size = 3;
        least = 0x800;
        value = s[0] & 0x0fu;
    } else if (s[0] >= 0xf0 && s[0] <= 0xf4) {
        size = 4;
        least = 0x10000;
        value = s[0] & 0x07u;
    } else {
        return 0;
    }
    if (length < size)
        return 0;
    for (i = 1; i < size; i++) {
        if ((s[i] & 0xc0) != 0x80)
            return 0;
        value = value << 6 | (s[i] & 0x3fu);
    }
    if (value < least || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
        return 0;
    *code = value;
    return size;
}

int utf8_text_ok(const char *text, size_t length)
{
    size_t at = 0;

    while (at < length) {
        unsigned code;
        const size_t size = utf8_read(text + at, length - at, &code);

        if (size == 0 || code < 0x20 || (code >= 0x7f && code <= 0x9f) || (code >= 0x2028 && code <= 0x202e) ||
            (code >= 0x2066 && code <= 0x2069))
            return 0;
        at += size;
    }
    return 1;
}
