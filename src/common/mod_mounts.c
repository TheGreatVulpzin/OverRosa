/* The mounts of a thing and the changes of an attachment. See mod_mounts.h. */
#include "mod_mounts.h"

#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define MOUNT(f) offsetof(ModMount, f), sizeof(((ModMount *)0)->f)
#define EFFECT(f) offsetof(AttachmentEffect, f), sizeof(((AttachmentEffect *)0)->f)
#define POINT(f) offsetof(LookPoint, f), sizeof(((LookPoint *)0)->f)

/* The place of the magazine in the guns of the game. */
#define MAGAZINE_UP (-0.0625f)

static void start_mount(void *thing)
{
    ModMount *mount = thing;

    if (mod_name_equal(mount->name, MOUNT_MAGAZINE))
        mount->place[1] = MAGAZINE_UP;
}

static const ModList mounts = {offsetof(ModMounts, count), offsetof(ModMounts, list), sizeof(ModMount), MOUNTS_MAX, "mounts", start_mount};
static const ModList points = {offsetof(ModAttachment, point_count), offsetof(ModAttachment, points), sizeof(LookPoint), ATTACHMENT_POINTS_MAX, "points", NULL};
static const ModList effects = {offsetof(ModAttachment, effect_count), offsetof(ModAttachment, effects), sizeof(AttachmentEffect), ATTACHMENT_EFFECTS_MAX,
                                "effects", NULL};

/* The first row that takes a name wins, so mount.<name> is the last one. */
const ModKey mod_part_mount[6] = {
    {"mount.<name>.accepts", MOD_KEY_NAMES, MOD_UNIT_NONE, MOUNT(accepts), .max = MOUNT_ACCEPTS_MAX, .target = MOD_TARGET_ITEM, .list = &mounts,
     .help = "The items that fit here. An item with fits_in fits too"},
    {"mount.<name>.item", MOD_KEY_NAME, MOD_UNIT_NONE, MOUNT(item), .target = MOD_TARGET_ITEM, .list = &mounts,
     .help = "The item that a new thing has here. It always fits"},
    {"mount.<name>.locked", MOD_KEY_BOOL, MOD_UNIT_NONE, MOUNT(locked), .list = &mounts, .help = "With true the item cannot come off"},
    {"mount.<name>.rotation", MOD_KEY_VEC3, MOD_UNIT_ANGLE, MOUNT(rotation), .min = -360, .max = 360, .list = &mounts,
     .help = "How the item turns, in degrees around the right, up and back axes, in this order"},
    {"mount.<name>.title", MOD_KEY_TEXT, MOD_UNIT_NONE, MOUNT(title), .list = &mounts, .help = "The name of the place that a player reads"},
    {"mount.<name>", MOD_KEY_VEC3, MOD_UNIT_LENGTH, MOUNT(place), .min = -LOOK_POINT_LIMIT, .max = LOOK_POINT_LIMIT, .list = &mounts,
     .help = "A place that holds one item, from the center: right, up, back. The magazine of a gun goes on mount.magazine"},
};

const ModKey mod_part_attachment[3] = {
    {"attachment.gun.<key>", MOD_KEY_CHANGE, .offset = offsetof(ModAttachment, gun), .expected = "a value of the key of the gun", .changes = mod_part_gun,
     .change_count = MOD_COUNT(mod_part_gun), .help = "Changes a key of the gun that has this item on a mount, with =, *=, += or -="},
    {"attachment.point.<name>", MOD_KEY_VEC3, MOD_UNIT_LENGTH, POINT(place), .min = -LOOK_POINT_LIMIT, .max = LOOK_POINT_LIMIT, .list = &points,
     .help = "Moves a point of the gun by this much: right, up, back"},
    {"attachment.<event>_effect", MOD_KEY_NAME, MOD_UNIT_NONE, EFFECT(effect), .target = MOD_TARGET_EFFECT, .list = &effects,
     .help = "The effect of an event of the gun, in place of its own one"},
};

const ModMount *mod_mount_find(const ModMounts *all, const char *name)
{
    int i;

    for (i = 0; i < all->count; i++)
        if (mod_name_equal(all->list[i].name, name))
            return &all->list[i];
    return NULL;
}

int mod_attachment_any(const ModAttachment *a)
{
    return a->gun.count > 0 || a->point_count > 0 || a->effect_count > 0;
}

const char *mod_attachment_effect(const ModAttachment *a, const char *event)
{
    int i;

    for (i = 0; i < a->effect_count; i++)
        if (mod_name_equal(a->effects[i].event, event))
            return a->effects[i].effect;
    return NULL;
}

int mod_attachment_check(const ModAttachment *a, EntityEvents events, char *why, size_t why_size)
{
    int i;

    for (i = 0; i < a->effect_count; i++) {
        char key[MOD_WORD_SIZE + 32];

        if (entity_event_known(a->effects[i].event, events))
            continue;
        snprintf(key, sizeof key, "attachment.%s_effect", a->effects[i].event);
        entity_event_unknown(a->effects[i].event, key, events, why, why_size);
        return 0;
    }
    return 1;
}
