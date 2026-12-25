/* The fuzzer of the work on the mods (libFuzzer with AddressSanitizer): mod.ini, the order of the mods, and the parents, the patches and the tags of
 * the records. The input is the texts of up to 8 files, with a byte 0x01 between them: the mod.ini of a mod, its records, the mod.ini of the
 * next mod, and so on. The last text with an odd number is the things of the game. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/mod_resolve.h"

#define TEXTS_MAX 8
#define MODS_MAX (TEXTS_MAX / 2)

static char *texts[TEXTS_MAX];
static size_t lengths[TEXTS_MAX];

static int read_text(void *context, const char *file, char *buffer, size_t size)
{
    const int number = atoi(file);

    (void)context;
    if (lengths[number] > size)
        return -1;
    memcpy(buffer, texts[number], lengths[number]);
    return (int)lengths[number];
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static ModPackage packages[MODS_MAX];
    const ModPackage *list[MODS_MAX], *sorted[MODS_MAX];
    ModSource sources[MODS_MAX];
    int number_of[MODS_MAX], order[MODS_MAX], count = 0, mods = 0, i, ordered;
    ModResolveInput in = {0};
    ModResolved *out;
    size_t at = 0;

    while (count < TEXTS_MAX && at <= size) {
        const uint8_t *end = size > at ? memchr(data + at, 1, size - at) : NULL;
        const size_t length = (end != NULL ? (size_t)(end - data) : size) - at;

        /* A block of the exact size, so a read past the end stops the program. */
        texts[count] = malloc(length > 0 ? length : 1);
        if (texts[count] == NULL)
            break;
        if (length > 0)
            memcpy(texts[count], data + at, length);
        lengths[count++] = length;
        at += length + 1;
    }
    for (i = 0; i + 1 < count; i += 2)
        if (mod_package_read(texts[i], lengths[i], &packages[mods])) {
            list[mods] = &packages[mods];
            number_of[mods++] = i + 1;
        }
    ordered = mod_package_order(list, mods, order, NULL, NULL);
    if (ordered > mods)
        abort();
    for (i = 0; i < ordered; i++) {
        if (order[i] < 0 || order[i] >= mods)
            abort();
        sorted[i] = list[order[i]];
        memset(&sources[i], 0, sizeof sources[i]);
        snprintf(sources[i].mod, sizeof sources[i].mod, "%s", sorted[i]->id);
        snprintf(sources[i].file, sizeof sources[i].file, "%d", number_of[order[i]]);
    }
    if (ordered >= 0) {
        in.packages = sorted;
        in.package_count = ordered;
        in.sources = sources;
        in.source_count = ordered;
        in.read = read_text;
        if (count % 2 == 1) {
            in.game = texts[count - 1];
            in.game_length = lengths[count - 1];
        }
        out = mod_resolve(&in);
        for (i = 0; out != NULL && i < out->count; i++)
            if (strlen(out->records[i].text) != out->records[i].length || out->records[i].text[0] != '[')
                abort();
        mod_resolved_free(out);
    }
    for (i = 0; i < count; i++)
        free(texts[i]);
    return 0;
}
