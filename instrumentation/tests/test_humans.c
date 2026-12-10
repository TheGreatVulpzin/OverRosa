/* The table of humans of the native build: the limit that a server sets, the end of the table and the freeing of a place. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sr_runtime.h"
#include "sr_server.h"
#include "platform.h"
#include "humans.h"
#include "items.h"
#include "objects.h"
#include "player.h"
#include "sr_os.h"

extern uintptr_t sr_base;
int sv_record_memory_init(void);

void *sr_import(const char *dll, const char *name) { return plat_lookup(dll, name, 0); }
void *sr_import_ordinal(const char *dll, unsigned ordinal) { return plat_lookup(dll, NULL, ordinal); }
void sv_log(const char *fmt, ...) { (void)fmt; }

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

/* The objects of the earlier checks are in use: free them. */
static void deleteobject_all_for_test(void)
{
    int i;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        sr_objects[i].active = 0;
}

/* Make humans until the table refuses one. Returns the number made. */
static int fill(void)
{
    float pos[3] = {10.0f, 10.0f, 10.0f};
    float rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    int made = 0;

    while (createhuman(pos, rot, -1) != -1)
        made++;
    return made;
}

/* Make items or objects until the table refuses one. Returns the number made. */
static int fill_items(void)
{
    vec3 pos = {10.0f, 10.0f, 10.0f};
    vec3 rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    int made = 0;

    while (createitem(0, &pos, NULL, rot) != 0xffffffffu)
        made++;
    return made;
}

static int fill_objects(void)
{
    vec3 pos = {10.0f, 10.0f, 10.0f};
    vec3 rot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    int made = 0;

    while (createobject(0, &pos, NULL, rot, 0) != -1)
        made++;
    return made;
}

int main(void)
{
    float pos[3] = {10.0f, 10.0f, 10.0f};
    float rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    int made, h;

    if (!sv_record_memory_init())
        return 1;
    setupbody();
    sr_server = 1;
    os_srand(1);

    check("the table is wider than the original", SR_HUMAN_CAPACITY > SR_HUMAN_NARROW);
    check("the limit starts at the original size", sr_human_limit == SR_HUMAN_NARROW);
    check("an index is never the value of none (10 bits)", SR_HUMAN_CAPACITY <= 1023);

    made = fill();
    check("narrow: the original number of humans", made == SR_HUMAN_NARROW);
    check("narrow: no human above the original table", sr_humans[SR_HUMAN_NARROW].active == 0);

    sr_human_limit = SR_HUMAN_CAPACITY;
    made = fill();
    check("wide: the rest of the table", made == SR_HUMAN_CAPACITY - SR_HUMAN_NARROW);
    check("wide: the last place is in use", sr_humans[SR_HUMAN_CAPACITY - 1].active != 0);

    deletehuman((uint32_t)(SR_HUMAN_CAPACITY - 1));
    check("a freed place is free", sr_humans[SR_HUMAN_CAPACITY - 1].active == 0);
    h = createhuman(pos, rot, -1);
    check("a freed place is used again", h == SR_HUMAN_CAPACITY - 1);
    check("the table is full again", createhuman(pos, rot, -1) == -1);

    /* An index outside the table must do nothing. */
    deletehuman((uint32_t)SR_HUMAN_CAPACITY);
    deletehuman(0xffffffffu);
    check("an index over the table is ignored", sr_humans[0].active != 0);

    /* The server goes back to the original table when an original client joins: no new place above it. */
    deletehuman(5);
    sr_human_limit = SR_HUMAN_NARROW;
    h = createhuman(pos, rot, -1);
    check("narrow again: the first free place is below the limit", h == 5);
    check("narrow again: no place above the limit", createhuman(pos, rot, -1) == -1);

    /* Items. */
    check("items: the limit starts at the original size", sr_item_limit == SR_ITEM_NARROW);
    made = fill_items();
    check("items narrow: the original number", made == SR_ITEM_NARROW);
    sr_item_limit = SR_ITEM_CAPACITY;
    made = fill_items();
    check("items wide: the rest of the table", made == SR_ITEM_CAPACITY - SR_ITEM_NARROW);
    check("items wide: the last place is in use", sr_items[SR_ITEM_CAPACITY - 1].active != 0);
    check("items: an index is never the value of none (12 bits)", SR_ITEM_CAPACITY <= (1 << 12) - 1);

    /* Objects. */
    check("objects: the limit starts at the original size", sr_object_limit == SR_OBJECT_NARROW);
    made = fill_objects();
    check("objects narrow: the original number", made == SR_OBJECT_NARROW);
    sr_object_limit = SR_OBJECT_CAPACITY;
    made = fill_objects();
    check("objects wide: the rest of the table", made == SR_OBJECT_CAPACITY - SR_OBJECT_NARROW);
    check("objects wide: the last place is in use", sr_objects[SR_OBJECT_CAPACITY - 1].active != 0);

    /* Object types: a type outside the table makes no object. */
    check("object types: the table is wider than the original", SR_OBJECTTYPE_CAPACITY > SR_OBJECTTYPE_NARROW);
    {
        vec3 vpos = {10.0f, 10.0f, 10.0f};
        vec3 vrot[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

        deleteobject_all_for_test();
        check("object types: a type over the table is refused",
              createobject(SR_OBJECTTYPE_CAPACITY, &vpos, NULL, vrot, 0) == -1);
        check("object types: a negative type is refused", createobject(-1, &vpos, NULL, vrot, 0) == -1);
        check("object types: the last type of the table is accepted",
              createobject(SR_OBJECTTYPE_CAPACITY - 1, &vpos, NULL, vrot, 0) != -1);
    }

    if (failures == 0)
        puts("human table tests passed");
    return failures == 0 ? 0 : 1;
}
