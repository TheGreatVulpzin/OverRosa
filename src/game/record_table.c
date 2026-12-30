/* The table of the records of a type that the game has too. See record_table.h. */
#include "record_table.h"

#include <stdlib.h>
#include <string.h>

#include "game_records.h"
#include "mod_files.h"

/* Fill the places of the game that no patch changed, from the text of the game. Return the records of the game from malloc, or NULL. */
static char *fill_game(ModTable *table, unsigned char *changed)
{
    ModParse parse = {0};
    size_t length;
    const char *text = game_records(&length);
    char *records = malloc((size_t)table->type->game_count * table->type->record_size);
    int i;

    parse.records = records;
    parse.max = table->type->game_count;
    if (records == NULL || mod_records_parse(table->type, &parse, text, length) < 0) {
        free(records);
        return NULL;
    }
    for (i = 0; i < parse.count; i++) {
        const char *record = records + (size_t)i * table->type->record_size;
        const int number = mod_game_find(table->type->game, record);
        const int place = mod_type_place(table->type, number);
        char *entry = place >= 0 ? (char *)table->entries + (size_t)place * table->entry_size : NULL;

        if (entry == NULL)
            continue;
        changed[number] = entry[0] != 0;
        if (entry[0] != 0)
            continue;
        strcpy(entry, MOD_GAME);
        memcpy(entry + table->record_at, record, table->type->record_size);
    }
    return records;
}

char *record_table_read(ModTable *table, size_t entry_size, unsigned char *changed)
{
    static char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    size_t length;
    const char *text = mod_files_records(&length);

    table->entry_size = entry_size;
    table->record_at = MOD_NAME_SIZE;
    if (table->issues == NULL)
        table->issues = issues;
    if (table->entries == NULL)
        table->entries = calloc((size_t)mod_type_places(table->type), entry_size);
    if (table->entries == NULL)
        return NULL;
    mod_table_read(table, text, length);
    return fill_game(table, changed);
}

const char *record_table_at(const ModTable *table, int number, const char **mod)
{
    const int place = mod_type_place(table->type, number);
    const char *entry = place >= 0 && table->entries != NULL ? (const char *)table->entries + (size_t)place * table->entry_size : NULL;

    if (entry == NULL || entry[0] == 0)
        return NULL;
    if (mod != NULL)
        *mod = entry;
    return entry + table->record_at;
}
