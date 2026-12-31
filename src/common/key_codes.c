/* The names of the keys. See key_codes.h. */
#include "key_codes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_keys.h"

#define COUNT(list) ((int)(sizeof(list) / sizeof(list)[0]))
#define NUMBER_PREFIX "Key "

enum { CODE_A = 4, CODE_Z = 29, CODE_1 = 30, CODE_0 = 39, CODE_ESCAPE = 41, CODE_F1 = 58, CODE_F12 = 69 };

typedef struct KeyName {
    int code;
    const char *name;
} KeyName;

static const KeyName words[] = {
    {40, "Enter"}, {42, "Backspace"}, {43, "Tab"}, {44, "Space"}, {53, "Tilde"}, {56, "Slash"}, {57, "Caps Lock"}, {70, "Print Screen"},
    {71, "Scroll Lock"}, {72, "Pause"}, {73, "Insert"}, {74, "Home"}, {75, "Page Up"}, {76, "Delete"}, {77, "End"},
    {78, "Page Down"}, {79, "Right"}, {80, "Left"}, {81, "Down"}, {82, "Up"}, {83, "Num Lock"}, {84, "Pad Slash"},
    {85, "Pad *"}, {86, "Pad -"}, {87, "Pad +"}, {88, "Pad Enter"}, {89, "Pad 1"}, {90, "Pad 2"}, {91, "Pad 3"}, {92, "Pad 4"},
    {93, "Pad 5"}, {94, "Pad 6"}, {95, "Pad 7"}, {96, "Pad 8"}, {97, "Pad 9"}, {98, "Pad 0"}, {99, "Pad ."},
    {224, "Ctrl"}, {225, "Shift"}, {226, "Alt"}, {227, "Win"}, {228, "Right Ctrl"}, {229, "Right Shift"}, {230, "Right Alt"}, {231, "Right Win"},
    {KEY_CODE_MOUSE, "Left-click"}, {KEY_CODE_MOUSE + 1, "Middle-click"}, {KEY_CODE_MOUSE + 2, "Right-click"},
    {KEY_CODE_MOUSE + 3, "Mouse 4"}, {KEY_CODE_MOUSE + 4, "Mouse 5"},
};

/* The signs of a US keyboard. */
static const KeyName signs[] = {{45, "-"}, {46, "="}, {47, "["}, {48, "]"}, {49, "\\"}, {51, ";"}, {52, "'"}, {54, ","}, {55, "."}};

int key_code_valid(int code)
{
    if (code >= KEY_CODE_MOUSE)
        return code < KEY_CODE_MOUSE + KEY_CODE_MOUSE_BUTTONS;
    return code >= KEY_CODE_FIRST && code < KEY_CODE_LIMIT && code != CODE_ESCAPE && !(code >= CODE_F1 && code <= CODE_F12);
}

static const char *name_in(const KeyName *list, int count, int code)
{
    int i;

    for (i = 0; i < count; i++)
        if (list[i].code == code)
            return list[i].name;
    return NULL;
}

const char *key_code_word(int code)
{
    return name_in(words, COUNT(words), code);
}

void key_code_name(int code, char *out, size_t size)
{
    const char *name = key_code_word(code);

    if (name == NULL)
        name = name_in(signs, COUNT(signs), code);
    if (code == KEY_CODE_NONE)
        name = "";
    if (name != NULL)
        snprintf(out, size, "%s", name);
    else if (code >= CODE_A && code <= CODE_Z)
        snprintf(out, size, "%c", 'A' + code - CODE_A);
    else if (code >= CODE_1 && code <= CODE_0)
        snprintf(out, size, "%d", (code - CODE_1 + 1) % 10);
    else
        snprintf(out, size, NUMBER_PREFIX "%d", code);
}

int key_code_read(const char *name)
{
    char other[KEY_CODE_NAME_SIZE];
    int code;

    for (code = KEY_CODE_FIRST; code < KEY_CODE_MOUSE + KEY_CODE_MOUSE_BUTTONS; code = code == KEY_CODE_LIMIT - 1 ? KEY_CODE_MOUSE : code + 1) {
        if (!key_code_valid(code))
            continue;
        key_code_name(code, other, sizeof other);
        if (mod_name_equal(other, name))
            return code;
    }
    return KEY_CODE_NONE;
}
