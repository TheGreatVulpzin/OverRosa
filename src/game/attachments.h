/* The values of one gun: the ones of its type (item_mods.c, gun_rules.h) with the changes of the items on its mounts (attachment.<key>).
 *
 * Every change with "=" comes first, then every "*=", then "+=", then "-=", so the order in which a player puts the pieces on does not count. When
 * two pieces set one key, the one on the later mount wins. A value stays in the limits of its key, or with no limit of play when the piece comes
 * from a mod with unsafe_limits. */
#ifndef SR_ATTACHMENTS_H
#define SR_ATTACHMENTS_H

#include "gun_rules.h"

/* The values of the gun "item". The server and the client get the same ones. */
void gun_now(int item, GunValues *out);

/* The effect that a piece of the gun has for an event of it, or EFFECT_NOT_SET. */
int attachment_effect(int item, const char *event);

/* The place of a point of an item, with the change of its pieces. A mount is a point too, so an effect can start at it. NULL: there is no such
 * point. "room" gets the place. */
const float *item_look_point(int item, const char *name, float room[3]);

/* The types changed, so the values that this file keeps are old. */
void attachments_reload(void);

#endif /* SR_ATTACHMENTS_H */
