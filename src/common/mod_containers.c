/* The keys of a container. See mod_containers.h. */
#include "mod_containers.h"

#include <stdio.h>

#define FIELD(f) offsetof(ModContainer, f), sizeof(((ModContainer *)0)->f)

static const char *const nesting_words[] = {"yes", "empty", "no", NULL};

const ModKey mod_part_container[10] = {
    {"container.slots", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(slots), .min = 1, .max = CONTAINER_SLOTS_MAX,
     .help = "How many items it holds. This key makes the item a container"},
    {"container.accepts", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(accepts), .max = CONTAINER_LIST_MAX, .target = MOD_TARGET_ITEM, .flags = MOD_KEY_SERVER,
     .help = "The items that go in. With no key each item does. An item with fits_in goes in too"},
    {"container.rejects", MOD_KEY_NAMES, MOD_UNIT_NONE, FIELD(rejects), .max = CONTAINER_LIST_MAX, .target = MOD_TARGET_ITEM, .flags = MOD_KEY_SERVER,
     .help = "The items that do not go in. It wins over container.accepts and fits_in"},
    {"container.condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(condition), .read = condition_read_key, .flags = MOD_KEY_SERVER,
     .expected = "a condition such as other.empty or other.mass<2kg", .help = "An item goes in only when this is true. self is the container, and other is the item"},
    {"container.max_mass", MOD_KEY_NUMBER, MOD_UNIT_MASS, FIELD(max_mass), .min = 0.001, .max = 100000, .flags = MOD_KEY_SERVER,
     .help = "The most weight of all the items in it together"},
    {"container.max_item_length", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(max_item_length), .min = 0.001, .max = 32, .flags = MOD_KEY_SERVER,
     .help = "The longest item that goes in: the largest of the three numbers of its size"},
    {"container.nesting", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(nesting), .words = nesting_words, .standard = "yes", .flags = MOD_KEY_SERVER,
     .help = "If this container goes into another one: always, only with nothing in it, or never"},
    {"container.requires_open", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(requires_open), .standard = "no",
     .help = "The use key opens and closes it, and items go in and out only while it is open"},
    {"container.open_model", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(open_model), .flags = MOD_KEY_GAME, .target = MOD_TARGET_MODEL,
     .help = "The model of the open container"},
    {"container.locked", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(locked), .standard = "no", .flags = MOD_KEY_SERVER,
     .help = "It starts locked: nothing goes in or out, and it does not open. action=lock changes it"},
};

int mod_container_problem(const ModContainer *c, const ModSeen *seen, int mounts, char *why, size_t why_size)
{
    const char *key = mod_seen_prefix(seen, "container.");

    if (key == NULL)
        return 0;
    if (c->slots == 0)
        snprintf(why, why_size, "%s: requires container.slots", key);
    else if (c->slots + mounts > CONTAINER_SLOTS_MAX)
        snprintf(why, why_size, "container.slots: too many places (max %d with the %d mounts)", CONTAINER_SLOTS_MAX, mounts);
    else if (c->open_model[0] != 0 && !c->requires_open)
        snprintf(why, why_size, "container.open_model: requires container.requires_open");
    else
        return 0;
    return 1;
}
