/* The keys of a prop. See prop_records.h. */
#include "prop_records.h"

#include <stdio.h>
#include <string.h>

#include "content_limits.h"

#define FIELD(f) offsetof(PropRecord, f), sizeof(((PropRecord *)0)->f)
#define HOUR (60 * 60 * 60)

static const ModKey own[] = {
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The name that a player sees. With no key it is the name of the section"},
    {"mass", MOD_KEY_NUMBER, MOD_UNIT_MASS, FIELD(mass), .min = 0.1, .max = 20000, .flags = MOD_KEY_PLAY, .help = "The weight. Only a static prop can have no key"},
    {"size", MOD_KEY_VEC3, MOD_UNIT_LENGTH, FIELD(size), .min = 0.1, .max = 32, .flags = MOD_KEY_NEEDED, .help = "The box that is its body: width, height, length"},
    {"model", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(model), .target = MOD_TARGET_MODEL, .help = "The model. With no key the players see the box"},
    {"texture", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(texture), .target = MOD_TARGET_TEXTURE, .help = "The picture of the model"},
    {"static", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(is_static), .standard = "false", .help = "It never moves"},
    {"health", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(health), .min = 1, .max = 1000000, .flags = MOD_KEY_SERVER,
     .help = "The damage that it takes before it breaks. With no key it does not break"},
    {"lifetime", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(lifetime), .min = 1, .max = 24 * HOUR,
     .help = "The time after which it goes away. With no key it stays"},
    {"prompt", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(prompt), .help = "The text that a player sees near it. {use_key} is the use key of the player"},
    {"open_prompt", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(open_prompt), .help = "The text while a door or a container is closed. With no key it is prompt"},
    {"close_prompt", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(close_prompt), .help = "The text while a door or a container is open. With no key it is prompt"},
    {"locked_prompt", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(locked_prompt), .standard = "Locked", .help = "The text while a door or a container is locked"},
    {"use_distance", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(use_distance), .min = 0.1, .max = 16, .flags = MOD_KEY_PLAY, .standard = "2m",
     .help = "How near a player that looks at it must be to use it"},
};

static const ModKeyGroup groups[] = {
    MOD_OWN(own),
    MOD_PART(mod_part_door, PropRecord, door),
    MOD_PART(mod_part_look, PropRecord, look),
    MOD_PART(mod_part_event, PropRecord, look),
    MOD_PART(mod_part_loop_effect, PropRecord, loops),
    MOD_PART(mod_part_states, PropRecord, states),
    MOD_PART(mod_part_container, PropRecord, container),
    MOD_PART(mod_part_sale, PropRecord, sale),
};

int prop_is_fixed(const PropRecord *r)
{
    return r->is_static || r->door.used;
}

static const char *prompt_of(const PropRecord *r, int is_open, int is_locked)
{
    const char *own_text = is_open ? r->close_prompt : r->open_prompt;

    if (is_locked)
        return r->locked_prompt;
    if (own_text[0] != 0)
        return own_text;
    if (r->prompt[0] != 0)
        return r->prompt;
    if (r->door.used)
        return is_open ? "Press {use_key} to close door" : "Press {use_key} to open door";
    if (r->container.requires_open)
        return is_open ? "Press {use_key} to close container" : "Press {use_key} to open container";
    return "";
}

void prop_prompt_text(char *out, size_t size, const PropRecord *record, int is_open, int is_locked, const char *use_key)
{
    static const char mark[] = "{use_key}";
    const char *text = prompt_of(record, is_open, is_locked);
    size_t used = 0;

    while (*text != 0 && used + 1 < size) {
        if (strncmp(text, mark, sizeof mark - 1) == 0) {
            const size_t length = strlen(use_key), room = size - used - 1, part = length < room ? length : room;

            memcpy(out + used, use_key, part);
            used += part;
            text += sizeof mark - 1;
        } else {
            out[used++] = *text++;
        }
    }
    out[used] = 0;
}

static int prompt_problem(const PropRecord *r, const ModSeen *seen, char *why, size_t why_size)
{
    const char *key = mod_seen(seen, "open_prompt") ? "open_prompt" : mod_seen(seen, "close_prompt") ? "close_prompt" : NULL;

    if (key != NULL && !r->door.used && !r->container.requires_open)
        snprintf(why, why_size, "%s: requires door.hinge or container.requires_open", key);
    else if (mod_seen(seen, "locked_prompt") && !r->door.used && r->container.slots == 0)
        snprintf(why, why_size, "locked_prompt: requires door.hinge or container.slots");
    else
        return 0;
    return 1;
}

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    PropRecord *r = data;

    if (mod_door_problem(&r->door, seen, why, why_size) || mod_container_problem(&r->container, seen, why, why_size) ||
        prompt_problem(r, seen, why, why_size) ||
        !entity_look_check(&r->look, PROP_EVENTS, why, why_size) || !mod_states_check(&r->states, &r->look, &r->loops, PROP_STATES, why, why_size))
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
    .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish, .stand_in = "size=1, 1, 1\nstatic=true\n",
    .help = "A thing of the world that is no vehicle and no item: a crate, a door or a chest",
};
