/* The keys of a status. See status_records.h. */
#include "status_records.h"

#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define FIELD(f) offsetof(StatusRecord, f), sizeof(((StatusRecord *)0)->f)
#define HOUR (60 * 60 * 60)

static const char *const stacking_words[] = {"refresh", "extend", "ignore", NULL};

static int read_color(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    char one[MOD_REF_SIZE];
    float color[4];
    int count = 0;

    (void)name;
    (void)part;
    (void)why;
    (void)why_size;
    while (mod_list_next(&value, one, sizeof one)) {
        double number;

        if (count == 4 || !mod_read_number(one, MOD_UNIT_NONE, 0.0, 1.0, &number))
            return 0;
        color[count++] = (float)number;
    }
    if (count != 4)
        return 0;
    memcpy(field, color, sizeof color);
    return 1;
}

#define SCALE(key, field, text) \
    {key, MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(field), .min = 0, .max = 10, .flags = MOD_KEY_PLAY | MOD_KEY_SERVER, .standard = "1", .help = text}
#define PART_SCALE(key, place, text) \
    {key, MOD_KEY_NUMBER, MOD_UNIT_NONE, offsetof(StatusRecord, damage_part) + (place) * sizeof(float), sizeof(float), .min = 0, .max = 10, \
     .flags = MOD_KEY_PLAY | MOD_KEY_SERVER, .help = text}

static const ModKey own[] = {
    {"title", MOD_KEY_TEXT, MOD_UNIT_NONE, FIELD(title), .help = "The name that the player sees. With no key it is the name of the section"},
    {"icon", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(icon), .target = MOD_TARGET_TEXTURE, .help = "The picture that the player sees"},
    {"duration", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(duration), .min = 1, .max = STATUS_TIME_MAX, .flags = MOD_KEY_SERVER,
     .help = "How long it stays. With no key it stays until something takes it away"},
    {"stacking", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(stacking), .words = stacking_words, .standard = "refresh", .flags = MOD_KEY_SERVER,
     .help = "What a second dose does: the longer time counts (refresh), the times add up (extend), or nothing (ignore)"},
    {"max_duration", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(max_duration), .min = 1, .max = STATUS_TIME_MAX, .flags = MOD_KEY_SERVER,
     .help = "The longest time that stacking=extend can reach"},
    {"tick_delay", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(tick_delay), .min = 1, .max = HOUR, .standard = "1s", .flags = MOD_KEY_SERVER,
     .help = "The time between two ticks: tick_action and tick_effect"},
    SCALE("walk_scale", walk_scale, "The speed on foot. 1 is normal"),
    SCALE("run_scale", run_scale, "The speed of a run. With no key it is walk_scale"),
    SCALE("jump_scale", jump_scale, "The speed of a jump. 1 is normal, and 0 is no jump"),
    SCALE("damage_scale", damage_scale, "The damage that the player receives. 1 is normal, and 0 is none"),
    PART_SCALE("damage_scale.head", 0, "The damage of a hit on the head, in place of damage_scale"),
    PART_SCALE("damage_scale.torso", 1, "The damage of a hit on the torso"),
    PART_SCALE("damage_scale.arm", 2, "The damage of a hit on an arm"),
    PART_SCALE("damage_scale.leg", 3, "The damage of a hit on a leg"),
    {"screen_color", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(screen_color), .min = 0, .max = 1, .read = read_color,
     .expected = "four numbers from 0 to 1: red, green, blue, alpha", .help = "A color over the screen of the player: red, green, blue, alpha"},
    {"keep_on_death", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(keep_on_death), .standard = "no", .flags = MOD_KEY_SERVER,
     .help = "The player keeps it after a death"},
    {"keep_on_round_end", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(keep_on_round_end), .standard = "no", .flags = MOD_KEY_SERVER,
     .help = "The player keeps it in the next round"},
    {"keep_on_disconnect", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(keep_on_disconnect), .standard = "no", .flags = MOD_KEY_SERVER,
     .help = "A player that leaves and comes back with no body keeps it"},
};

/* A status has no points, so it takes only the row of the effects. */
static const ModKeyGroup groups[] = {
    MOD_OWN(own),
    {mod_part_look, 1, offsetof(StatusRecord, look)},
    MOD_PART(mod_part_event, StatusRecord, look),
};

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    static const char *const part_keys[STATUS_PARTS] = {"damage_scale.head", "damage_scale.torso", "damage_scale.arm", "damage_scale.leg"};
    StatusRecord *r = data;
    int i;

    if (!entity_look_check(&r->look, STATUS_EVENTS, why, why_size))
        return 0;
    if (r->max_duration > 0 && r->stacking != STATUS_EXTEND) {
        snprintf(why, why_size, "max_duration: requires stacking=extend");
        return 0;
    }
    if (r->max_duration > 0 && r->max_duration < r->duration) {
        snprintf(why, why_size, "max_duration: must not be below duration");
        return 0;
    }
    if (!mod_seen(seen, "run_scale"))
        r->run_scale = r->walk_scale;
    for (i = 0; i < STATUS_PARTS; i++)
        if (!mod_seen(seen, part_keys[i]))
            r->damage_part[i] = r->damage_scale;
    if (r->title[0] == 0)
        snprintf(r->title, sizeof r->title, "%.*s", MOD_TITLE_SIZE - 1, r->name);
    return 1;
}

const ModType mod_type_status = {
    .name = "status", .record_size = sizeof(StatusRecord), .max_sections = STATUS_MAX, .max_records = STATUS_MAX, .first_number = STATUS_NONE + 1,
    .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish, .help = "Something that a player has for a time: a poison, a burn or a boost",
};
