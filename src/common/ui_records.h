/* The records of the interface: the sections of content/<file>.ini with type=ui.
 *
 * They say what the menus of the game and the parts of a round sound like. A mod can have more than one record, and more than one mod can have them: for each event and each state the last
 * record that has the key wins, in the order of the records file. The rows of the keys are in ui_records.c. The code has no dependency on the game.
 */
#ifndef SR_UI_RECORDS_H
#define SR_UI_RECORDS_H

#include "entity_look.h"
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
    UI_ROUND_START, /* the wait before a round ends */
    UI_ROUND_END,
    UI_EVENT_COUNT
} UiEvent;

typedef struct UiRecord {
    char name[MOD_NAME_SIZE];
    char effects[UI_EVENT_COUNT][MOD_REF_SIZE];
    LookLoops loops; /* the music of the menus and of the round (UI_STATES) */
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

/* The sounds of a state, and the mod that wrote them, from the last record that has the key. NULL when no record has it. */
const LookLoops *ui_catalog_loops(const UiCatalog *catalog, EntityState state, const char **mod);

#endif /* SR_UI_RECORDS_H */
