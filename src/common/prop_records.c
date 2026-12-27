/* The keys of a prop. See prop_records.h. */
#include "prop_records.h"

#include <stdio.h>

#include "content_limits.h"

#define FIELD(f) offsetof(PropRecord, f), sizeof(((PropRecord *)0)->f)
#define HOUR (60 * 60 * 60)

static const ModKey own[] = {
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The name that a player sees. With no key it is the name of the section"},
    {"mass", MOD_KEY_NUMBER, MOD_UNIT_MASS, FIELD(mass), .min = 0.1, .max = 20000, .flags = MOD_KEY_PLAY, .help = "The weight. Only a static prop can have no key"},
    {"size", MOD_KEY_VEC3, MOD_UNIT_LENGTH, FIELD(size), .min = 0.1, .max = 32, .flags = MOD_KEY_NEEDED, .help = "The box that is its body: width, height, length"},
    {"model", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(model), .target = MOD_TARGET_MODEL, .help = "The model. With no key the players see the box"},
    {"texture", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(texture), .target = MOD_TARGET_TEXTURE, .help = "The picture of the model"},
    {"static", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(is_static), .standard = "no", .help = "It never moves"},
    {"health", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(health), .min = 1, .max = 1000000, .flags = MOD_KEY_SERVER,
     .help = "The damage that it takes before it breaks. With no key it does not break"},
    {"lifetime", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(lifetime), .min = 1, .max = 24 * HOUR,
     .help = "The time after which it goes away. With no key it stays"},
    {"prompt", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(prompt), .help = "The text that a player sees near it"},
    {"use_distance", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(use_distance), .min = 0.1, .max = 16, .flags = MOD_KEY_PLAY, .standard = "2m",
     .help = "How near a player that looks at it must be to use it"},
};

static const ModKeyGroup groups[] = {
    MOD_OWN(own),
    MOD_PART(mod_part_door, PropRecord, door),
    MOD_PART(mod_part_look, PropRecord, look),
    MOD_PART(mod_part_event, PropRecord, look),
    MOD_PART(mod_part_container, PropRecord, container),
    MOD_PART(mod_part_sale, PropRecord, sale),
};

int prop_is_fixed(const PropRecord *r)
{
    return r->is_static || r->door.used;
}

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    PropRecord *r = data;

    if (mod_door_problem(&r->door, seen, why, why_size) || mod_container_problem(&r->container, seen, why, why_size) ||
        !entity_look_check(&r->look, PROP_EVENTS, why, why_size))
        return 0;
    if (r->is_static && r->door.used) {
        snprintf(why, why_size, "static: cannot be used with door.hinge");
        return 0;
    }
    if (r->container.slots > 0 && r->door.used) {
        snprintf(why, why_size, "container.slots: cannot be used with door.hinge");
        return 0;
    }
    if (r->mass <= 0.0f && !r->is_static) {
        snprintf(why, why_size, "missing key \"mass\"");
        return 0;
    }
    if (r->title[0] == 0)
        snprintf(r->title, sizeof r->title, "%.*s", MOD_TITLE_SIZE - 1, r->name);
    return 1;
}

const ModType mod_type_prop = {
    .name = "prop", .record_size = sizeof(PropRecord), .max_sections = 256, .max_records = CONTENT_NEW_PROP_TYPES, .first_number = CONTENT_PROP_TYPES_BASE,
    .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish, .stand_in = "size=1, 1, 1\nstatic=yes\n",
    .help = "A thing of the world that is no vehicle and no item: a crate, a door or a chest",
};
