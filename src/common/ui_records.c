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
};

static const ModKeyGroup groups[] = {{own, MOD_COUNT(own), 0}};

const ModType mod_type_ui = {
    .name = "ui", .record_size = sizeof(UiRecord), .max_sections = 16, .max_records = UI_RECORDS_MAX, .first_number = 0,
    .groups = groups, .group_count = MOD_COUNT(groups),
    .help = "The sounds of the menus of the game. Only the sound of an effect plays here",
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
