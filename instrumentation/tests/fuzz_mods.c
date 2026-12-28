/* The fuzzer of the work on the mods (libFuzzer with AddressSanitizer): mod.ini, the order of the mods, and the parents, the patches and the tags of
 * the records. The input is the texts of up to 8 files, with a byte 0x01 between them: the mod.ini of a mod, its records, the mod.ini of the
 * next mod, and so on. The last text with an odd number is the things of the game.
 *
 * The last mod.ini is also read as the values of the owner for the options (mod_options.h).
 *
 * It also makes the records file of these mods and reads it as a client does. An input that starts with the byte 0x02 is a records file of a server. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/mod_build.h"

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

/* Read a records file with every reader. Return the number of records, and add the texts for the log to "issues". "for_client" gets the number of
 * the records of the types that a client always gets: an action goes to a client only with a title. */
static int read_records(const char *text, size_t length, int *issues, int *for_client)
{
    int t, i, records = 0;

    *for_client = 0;
    for (t = 0; t < mod_type_count(); t++) {
        ModTable table = {0};
        const int before = records;

        table.type = mod_type_at(t);
        table.record_at = MOD_NAME_SIZE;
        table.entry_size = (MOD_NAME_SIZE + table.type->record_size + 7) & ~(size_t)7;
        table.grows = table.type->game_count == 0;
        if (!table.grows)
            table.entries = malloc((size_t)mod_type_places(table.type) * table.entry_size);
        table.issues = malloc(MOD_TABLE_ISSUES * sizeof table.issues[0]);
        if ((table.grows || table.entries != NULL) && table.issues != NULL) {
            mod_table_read(&table, text, length);
            if (table.count < 0 || table.count > table.type->max_records)
                abort();
            for (i = 0; i < (table.grows ? table.count : mod_type_places(table.type)); i++)
                records += *((const char *)table.entries + (size_t)i * table.entry_size) != 0;
            *issues += table.issue_count;
        }
        if (mod_type_at(t)->client_key == NULL)
            *for_client += records - before;
        free(table.entries);
        free(table.issues);
    }
    return records;
}

/* The input as a records file, in a block of the exact size. */
static int read_input(const uint8_t *data, size_t size)
{
    char *text = malloc(size > 0 ? size : 1);
    int issues = 0, for_client;

    if (text != NULL) {
        if (size > 0)
            memcpy(text, data, size);
        read_records(text, size, &issues, &for_client);
        free(text);
    }
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static ModPackage packages[MODS_MAX];
    const ModPackage *list[MODS_MAX], *sorted[MODS_MAX];
    ModSource sources[MODS_MAX];
    int number_of[MODS_MAX], order[MODS_MAX], count = 0, mods = 0, i, ordered;
    ModResolveInput in = {0};
    ModResolved *out;
    ModSource packs[MODS_MAX];
    ModBuildInput whole = {0};
    ModOptionFile owner = {0};
    ModBuild *build;
    size_t at = 0;

    if (size > 0 && data[0] == 2)
        return read_input(data + 1, size - 1);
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
        for (i = 0; i < ordered; i++) {
            packs[i] = sources[i];
            snprintf(packs[i].file, sizeof packs[i].file, "%d", number_of[order[i]] - 1);
        }
        whole.mods = packs;
        whole.mod_count = ordered;
        whole.sources = sources;
        whole.source_count = ordered;
        whole.read = read_text;
        if (count > 1 && mod_options_read(texts[count - 2], lengths[count - 2], &owner)) {
            whole.options = owner.values;
            whole.option_count = owner.count;
        }
        build = mod_build(&whole);
        /* The server and the client read every record of their file, with nothing to tell. */
        if (build != NULL) {
            int issues = 0, for_client, read;

            if (read_records(build->server.bytes, build->server.length, &issues, &for_client) != build->count || issues != 0)
                abort();
            read_records(build->client.bytes, build->client.length, &issues, &read);
            if (read != for_client || issues != 0)
                abort();
        }
        mod_build_free(build);
        mod_options_free(&owner);
    }
    for (i = 0; i < count; i++)
        free(texts[i]);
    return 0;
}
