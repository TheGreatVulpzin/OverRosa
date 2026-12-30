/* The texts of the issues and the warnings about the files of a mod. Every reader makes its texts here, so all of them have one form:
 *
 *   <mod>: <file>:<line>: [<section>] <key>: <problem>, expected <what is right>
 *   <mod>: <file>:<line>: [<section>] <problem> "<name>", did you mean "<the closest name>"?
 *
 * A wrong value always says what the reader expects. A wrong name gets the closest name when one is near. A text never has both. A part
 * that comes from the file of a mod shows in quotes with plain ASCII only, because a log must not take control bytes from a file.
 * The code has no dependency on the game.
 */
#ifndef SR_MOD_MESSAGE_H
#define SR_MOD_MESSAGE_H

#include <stddef.h>

/* The room for a text with no file and no line before it. */
#define MESSAGE_SIZE 320
/* The room for a part of a file that a text shows. A longer part ends with "...". */
#define MESSAGE_SHOWN_SIZE 48
#define MESSAGE_NAME_SIZE 128

/* The words after "expected" that more than one reader uses. */
#define MESSAGE_EXPECT_LINE "key=value"
#define MESSAGE_EXPECT_HEADER "[name]"
#define MESSAGE_EXPECT_NAME "letters, digits, _, - and ."
#define MESSAGE_EXPECT_FILE "a file name with no space, folder or extension"
#define MESSAGE_EXPECT_BOOL "true or false"

/* The closest of many names to one name. */
typedef struct MessageMatch {
    const char *name;
    int distance; /* the number of changes from the name to "best", or a number past the limit */
    char best[MESSAGE_NAME_SIZE];
} MessageMatch;

/* Copy a part of a file: each byte that is not printable ASCII becomes "?". Return "out". */
const char *message_shown(char out[MESSAGE_SHOWN_SIZE], const char *text);

/* Start with the wrong name, then add each name that is right. "best" stays empty when no name is near. The case does not count. */
void message_match_start(MessageMatch *match, const char *name);
void message_match_add(MessageMatch *match, const char *candidate);

/* <key>: invalid value "<value>", expected <expected> */
void message_value(char *out, size_t size, const char *key, const char *value, const char *expected);

/* invalid <what> "<text>", expected <expected>     For a part of a file that has no key: a line, a header or a name. */
void message_invalid(char *out, size_t size, const char *what, const char *text, const char *expected);

/* <what> "<name>", did you mean "<best>"?     "match" may be NULL */
void message_name(char *out, size_t size, const char *what, const char *name, const MessageMatch *match);

/* <kind> "<name>" not found, did you mean "<best>"?     With no name that is near: <kind> "<name>" not found, expected <expected>.
 * "match" and "expected" may be NULL. */
void message_not_found(char *out, size_t size, const char *kind, const char *name, const MessageMatch *match, const char *expected);

/* The words after "expected": a number from <min> to <max>, a whole number from <min> to <max>, or 0 or 1. */
void message_range(char *out, size_t size, double min, double max, int whole);

/* The words after "expected": three numbers x, y, z from <min> to <max>. */
void message_vec3(char *out, size_t size, double min, double max);

/* The words after "expected": 1 to <most> printable ASCII characters. */
void message_text(char *out, size_t size, int most);

/* The words after "expected": a, b or c. */
void message_list(char *out, size_t size, const char *const *names, int count);

/* :<line>: [<section>] <text>     An empty section and a line of 0 do not show. The text goes directly after the name of a file (message_file). */
void message_line(char *out, size_t size, int line, const char *section, const char *text);

/* <mod>: <file>:<line>: <text>     "text" is from message_line, or it is a plain text: <mod>: <file>: <text>. An empty part does not show. */
void message_file(char *out, size_t size, const char *mod, const char *file, const char *text);

/* A mark in a text of a mod, such as {team}, and its value. */
typedef struct MessageMark {
    const char *mark, *value;
} MessageMark;

/* Write a text with the values in the place of the marks. A word in brackets that is no mark stays. */
void message_fill(char *out, size_t size, const char *text, const MessageMark *marks, int count);

#endif /* SR_MOD_MESSAGE_H */
