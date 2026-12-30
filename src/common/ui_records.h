/* The records of the interface: the sections of content/<file>.ini with type=ui.
 *
 * They say what the menus of the game sound like. A mod can have more than one record, and more than one mod can have them: for each event the last
 * record that has the key wins, in the order of the records file. The rows of the keys are in ui_records.c. The code has no dependency on the game.
 */
#ifndef SR_UI_RECORDS_H
#define SR_UI_RECORDS_H

#include "mod_records.h"

#define UI_RECORDS_MAX 64

/* The order of the rows in ui_records.c. */
typedef enum UiEvent {
    UI_CLICK,   /* the player presses a button of a menu */
    UI_HOVER,   /* the mouse goes over a button */
    UI_OPEN,    /* a menu opens in the game */
    UI_CLOSE,   /* it closes */
    UI_PAGE,    /* a list shows another page */
    UI_MESSAGE, /* a new line of the chat */
    UI_EVENT_COUNT
} UiEvent;

typedef struct UiRecord {
    char name[MOD_NAME_SIZE];
    char effects[UI_EVENT_COUNT][MOD_REF_SIZE];
} UiRecord;

typedef struct UiEntry {
    char mod[MOD_NAME_SIZE];
    UiRecord record;
} UiEntry;

typedef struct UiCatalog {
    int count;
    int issue_count;
    char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    UiEntry entries[UI_RECORDS_MAX];
} UiCatalog;

extern const ModType mod_type_ui;

/* Drop the entries and read a records file (mod_table_read). No text gives an empty catalog. Return "count". */
int ui_catalog_build(UiCatalog *catalog, const char *text, size_t length);

/* The name of the effect or the sound of an event, and the mod that wrote it. Return 0 when no record has the event. */
int ui_catalog_event(const UiCatalog *catalog, UiEvent event, const char **mod, const char **ref);

#endif /* SR_UI_RECORDS_H */
