/* The rule of a text that a peer sends: well formed UTF-8 with no control character. The host, the client and the reader of the packets use
 * the same rule, so a text that one side takes is good on the other side. */
#ifndef SR_UTF8_H
#define SR_UTF8_H

#include <stddef.h>

/* Read one character. Return the number of its bytes and put its number in "code", or return 0 when the bytes are not well formed: an overlong
 * form, a surrogate, a number above U+10FFFF or a character that "length" cuts. */
size_t utf8_read(const char *text, size_t length, unsigned *code);

/* Say if the text is well formed and has no control character. The control characters are U+0000 to U+001F, U+007F to U+009F, and the marks
 * that start a line or turn the direction of the text (U+2028 to U+202E, U+2066 to U+2069). */
int utf8_text_ok(const char *text, size_t length);

#endif /* SR_UTF8_H */
