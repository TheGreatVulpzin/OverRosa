/* The mounts of a thing, and what an attachment changes on the thing that holds it.
 *
 *   mount.<name>=x, y, z            a place that holds one item, from the center: right, up, back
 *   mount.<name>.<key>              what fits there, the item that is there from the start, and more
 *   attachment.gun.<key>            a change of a key of the gun: "=" sets it, "*=", "+=" and "-=" change it
 *   attachment.point.<name>         moves a point of the gun
 *   attachment.<event>_effect       the effect of an event of the gun
 *
 * An item fits on a mount when one side says so: "accepts" of the mount has the item, or "fits_in" of the item has the gun and "fits_mount" has the
 * name of the mount. The game does these rules in src/game/item_mounts.c. The code here has no dependency on the game.
 */
#ifndef SR_MOD_MOUNTS_H
#define SR_MOD_MOUNTS_H

#include "entity_look.h"
#include "mod_keys.h"

#define MOUNTS_MAX 8
#define MOUNT_ACCEPTS_MAX 64
#define MOUNT_ACCEPTS_SIZE 512
#define MOUNT_TITLE_SIZE 32
#define MOUNT_MAGAZINE "magazine" /* the mount that every gun with a magazine has */
#define ATTACHMENT_POINTS_MAX 4
#define ATTACHMENT_EFFECTS_MAX 8

typedef struct ModMount {
    char name[MOD_WORD_SIZE];
    float place[3];
    float rotation[3];           /* degrees around the right, up and back axes, in this order */
    char item[MOD_REF_SIZE];     /* the item that a new thing has here, or empty */
    char accepts[MOUNT_ACCEPTS_SIZE]; /* a list of names */
    char title[MOUNT_TITLE_SIZE];
    int locked;
} ModMount;

typedef struct ModMounts {
    int count;
    ModMount list[MOUNTS_MAX];
} ModMounts;

/* The mount with this name, or NULL. */
const ModMount *mod_mount_find(const ModMounts *mounts, const char *name);

typedef struct AttachmentEffect {
    char event[MOD_WORD_SIZE];
    char effect[MOD_REF_SIZE];
} AttachmentEffect;

typedef struct ModAttachment {
    ModChanges gun;
    int point_count, effect_count;
    LookPoint points[ATTACHMENT_POINTS_MAX]; /* added to the point of the gun */
    AttachmentEffect effects[ATTACHMENT_EFFECTS_MAX];
} ModAttachment;

/* Say if the record changes the thing that holds it. */
int mod_attachment_any(const ModAttachment *attachment);
/* The effect of an event of the gun, or NULL. */
const char *mod_attachment_effect(const ModAttachment *attachment, const char *event);
/* Say if each event is one of "events" (EVENT_BIT). Return 1, or 0 with a text in "why". */
int mod_attachment_check(const ModAttachment *attachment, EntityEvents events, char *why, size_t why_size);

extern const ModKey mod_part_mount[6];
extern const ModKey mod_part_attachment[3];

#endif /* SR_MOD_MOUNTS_H */
