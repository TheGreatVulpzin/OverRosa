/* The letters of the fonts of the game. See font_letters.h. */
#include "render/font_letters.h"

#include <string.h>

#include "utf8.h"

/* The characters of the letters 0x80 to 0x9f of the font. The value 0 is a letter that the font does not have. */
static const unsigned short high_letters[32] = {
    0x20ac, 0x221e, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
    0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017d, 0,
    0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
    0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0, 0x017e, 0x0178,
};

/* The letter without its accent for U+0100 to U+024F and for U+1E00 to U+1EFF. */
static const char latin_plain[] =
    "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlL"
    "lLlNnNnNnnNnOoOoOo\?\?RrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs"
    "b\?\?\?\?\?\?\?\?\?\?\?\?\?\?\?\?\?f\?\?\?\?I\?\?\?\?\?\?\?OOo\?\?\?\?\?\?\?\?\?\?\?\?\?Uu\?\?\?\?Zz\?\?\?\?\?\?\?\?\?"
    "\?\?\?\?DDdLLlNNnAaIiOoUuUuUuUuUu\?AaAa\?\?\?\?GgKkOoOo\?\?jDDdGg\?\?NnAa\?\?\?\?"
    "AaAaEeEeIiIiOoOoRrRrUuUuSsTt\?\?Hh\?\?\?\?\?\?AaEeOoOoOoOoYy\?\?\?\?\?\?\?\?\?\?\?\?"
    "\?\?\?\?\?\?\?\?\?\?\?\?\?\?\?\?";
static const char latin_more_plain[] =
    "AaBbBbBbCcDdDdDdDdDdEeEeEeEeEeFfGgHhHhHhHhHhIiIiKkKkKkLlLlLlLlMm"
    "MmMmNnNnNnNnOoOoOoOoPpPpRrRrRrRrSsSsSsSsSsTtTtTtTtUuUuUuUuUuVvVv"
    "WwWwWwWwWwXxXxYyZzZzZzhtwyas\?\?S\?AaAaAaAaAaAaAaAaAaAaAaAaEeEeEeEe"
    "EeEeEeEeIiIiOoOoOoOoOoOoOoOoOoOoOoOoUuUuUuUuUuUuUuYyYyYyYy\?\?\?\?\?\?";

/* The letter of the font for a character, 0 for a mark with no width, or "?". */
static char letter_of(unsigned code)
{
    int i;

    if (code < 0x80 || (code >= 0xa0 && code <= 0xff))
        return (char)code;
    for (i = 0; i < 32; i++)
        if (high_letters[i] == code)
            return (char)(0x80 + i);
    if (code >= 0x100 && code <= 0x24f)
        return latin_plain[code - 0x100];
    if (code >= 0x1e00 && code <= 0x1eff)
        return latin_more_plain[code - 0x1e00];
    /* An accent that comes after its letter, a joiner and a variation mark. */
    if ((code >= 0x300 && code <= 0x36f) || (code >= 0x200b && code <= 0x200d) || (code >= 0xfe00 && code <= 0xfe0f) || code == 0xfeff)
        return 0;
    if (code >= 0x2000 && code <= 0x200a)
        return ' ';
    if ((code >= 0x2010 && code <= 0x2015) || code == 0x2212)
        return '-';
    return '?';
}

void font_letters(const char *text, char *out, size_t size)
{
    size_t length = strlen(text), at = 0, count = 0;

    if (size == 0)
        return;
    while (at < length && count + 1 < size) {
        unsigned code = '?';
        const size_t step = utf8_read(text + at, length - at, &code);
        const char letter = letter_of(code);

        at += step == 0 ? 1 : step;
        if (letter != 0)
            out[count++] = letter;
    }
    out[count] = 0;
}

void font_letters_to_utf8(const char *letters, char *out, size_t size)
{
    size_t count = 0;

    if (size == 0)
        return;
    for (; *letters != 0; letters++) {
        const unsigned char letter = (unsigned char)*letters;
        unsigned code = letter;
        size_t bytes;

        if (letter >= 0x80 && letter < 0xa0)
            code = high_letters[letter - 0x80] != 0 ? high_letters[letter - 0x80] : '?';
        bytes = code < 0x80 ? 1 : code < 0x800 ? 2 : 3;
        if (count + bytes >= size)
            break;
        if (bytes == 1) {
            out[count++] = (char)code;
        } else if (bytes == 2) {
            out[count++] = (char)(0xc0 | code >> 6);
            out[count++] = (char)(0x80 | (code & 0x3f));
        } else {
            out[count++] = (char)(0xe0 | code >> 12);
            out[count++] = (char)(0x80 | (code >> 6 & 0x3f));
            out[count++] = (char)(0x80 | (code & 0x3f));
        }
    }
    out[count] = 0;
}
