/* The keys of the interface. See ui_records.h. */
#include "ui_records.h"

#include "mod_parts.h"

#define EVENT(key, event, text) {key, MOD_KEY_NAME, MOD_UNIT_NONE, offsetof(UiRecord, effects[event]), MOD_REF_SIZE, .target = MOD_TARGET_EFFECT, .help = text}

static const ModKey own[UI_EVENT_COUNT] = {
    EVENT("click_effect", UI_CLICK, "The player presses a button of a menu"),
    EVENT("hover_effect", UI_HOVER, "The mouse goes over a button of a menu"),
    EVENT("open_effect", UI_OPEN, "A menu opens in the game, such as a shop or the menu of a base"),
    EVENT("close_effect", UI_CLOSE, "That menu closes"),
    EVENT("page_effect", UI_PAGE, "A list shows another page"),
    EVENT("message_effect", UI_MESSAGE, "A new line shows in the chat"),
    EVENT("round_start_effect", UI_ROUND_START, "A round starts. Its sound takes the place of the music for its time"),
    EVENT("round_end_effect", UI_ROUND_END, "A round ends, such as with a short tune. Its sound takes the place of the music for its time, and loop.lobby waits for its end"),
};

static const ModKeyGroup groups[] = {{own, MOD_COUNT(own), 0}, MOD_PART(mod_part_loop, UiRecord, loops)};

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    (void)seen;
    return entity_loops_check(&((const UiRecord *)data)->loops, UI_STATES, why, why_size);
}

const ModType mod_type_ui = {
    .name = "ui", .record_size = sizeof(UiRecord), .max_sections = 16, .max_records = UI_RECORDS_MAX, .first_number = 0,
    .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish,
    .help = "The sounds of the menus of the game, and the music of the menus and of the round. Only the sound of an effect plays here",
};

int ui_catalog_build(UiCatalog *catalog, const char *text, size_t length)
{
    ModTable table = {0};

    table.type = &mod_type_ui;
    table.entries = catalog->entries;
    table.entry_size = sizeof catalog->entries[0];
    table.record_at = offsetof(UiEntry, record);
    table.count = catalog->count;
    table.issues = catalog->issues;
    mod_table_read(&table, text, length);
    catalog->count = table.count;
    catalog->issue_count = table.issue_count;
    return catalog->count;
}

int ui_catalog_event(const UiCatalog *catalog, UiEvent event, const char **mod, const char **ref)
{
    int i;

    for (i = catalog->count - 1; i >= 0; i--)
        if (catalog->entries[i].mod[0] != 0 && catalog->entries[i].record.effects[event][0] != 0) {
            *mod = catalog->entries[i].mod;
            *ref = catalog->entries[i].record.effects[event];
            return 1;
        }
    return 0;
}

const LookLoops *ui_catalog_loops(const UiCatalog *catalog, EntityState state, const char **mod)
{
    int i;

    for (i = catalog->count - 1; i >= 0; i--)
        if (catalog->entries[i].mod[0] != 0 && entity_look_loop(&catalog->entries[i].record.loops, state) != NULL) {
            *mod = catalog->entries[i].mod;
            return &catalog->entries[i].record.loops;
        }
    return NULL;
}
