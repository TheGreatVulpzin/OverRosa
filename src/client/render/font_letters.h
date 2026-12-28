/* The letters of the fonts of the game. A font has 256 letters in the order of Windows-1252, so it has the letters of the languages of the west
 * of Europe and of the Americas. A text of a server is UTF-8, and this code turns it into the letters of the font. */
#ifndef CL_RENDER_FONT_LETTERS_H
#define CL_RENDER_FONT_LETTERS_H

/* The infinity sign. Windows-1252 has no letter there, and the client draws the sign in the free place of the font (image/fonts.c). */
#define FONT_LETTER_INFINITY 0x81

#include <stddef.h>

/* Write the UTF-8 text with the letters of the font. A letter that the font lacks is drawn without its accent, and as "?" when it has no such
 * form. A mark that has no width is left out. "out" holds "size" bytes with the end mark, and a longer text is cut. "out" can be "text": the
 * result is never longer than the text. */
void font_letters(const char *text, char *out, size_t size);

/* Write letters of the font as UTF-8. "out" holds "size" bytes with the end mark, and a longer text ends after a whole character. A letter that
 * the font does not have gives "?". */
void font_letters_to_utf8(const char *letters, char *out, size_t size);

#endif /* CL_RENDER_FONT_LETTERS_H */
