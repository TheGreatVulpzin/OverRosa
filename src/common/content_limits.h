/* The limits of the content of OverRosa: table sizes, registry ranges and budgets. One file, so the
 * owner can change a limit in one line (docs/modular.md, rule 10). The host, the pack tool, the client,
 * the server and the benchmark tool read these names. The name is not limits.h, because that name
 * would hide the standard header <limits.h> in a folder of the include path.
 *
 * The capacities of the original game stay in src/include/sr_limits.h. The tools of the reverse
 * engineering check that file against the original image, so it never changes. */
#ifndef CONTENT_LIMITS_H
#define CONTENT_LIMITS_H

/* Item types. The native client and the native server hold this many item types. Each type
 * holds one fits_in entry for each type, so the table grows with the square of this number
 * (docs/modular-audit.md, "Where the item number travels"). */
#define CONTENT_ITEM_TYPES 1024
/* The base game sets up the item types below this number. */
#define CONTENT_ITEM_TYPES_BASE 27

/* The widths of the item type in the packets. The narrow widths are the ones of the original game: a vanilla
 * client and a vanilla server use only these. The wide width is for two OverRosa peers that agree on the protocol
 * version WIRE_API_WIDE_ITEMS (docs/protocol.md). A table above the wide width needs a wider field. */
#define CONTENT_WIRE_SHOP_TYPE_BITS 8  /* the rows of a shop (type 5 packet, menu 10) */
#define CONTENT_WIRE_ITEM_TYPE_BITS 9  /* event 5: bits 11 to 19 of the item key */
#define CONTENT_WIRE_WIDE_TYPE_BITS 16 /* the same two fields, between two peers of version 2 */

/* The registries of S1: the free ranges of the tables of the game (docs/modular-audit.md). */
#define CONTENT_REGISTRY_MAX 1024
#define CONTENT_SOUND_FIRST 47
#define CONTENT_SOUND_TABLE 256
#define CONTENT_TEXTURE_FIRST 1024
#define CONTENT_TEXTURE_END 2048
#define CONTENT_MODEL_FIRST 485
#define CONTENT_MODEL_TABLE 1024

/* Models: the arrays of the model in work hold this many vertices and triangles. */
#define CONTENT_MODEL_MAX_VERTS 8192
#define CONTENT_MODEL_MAX_TRIS 8192

/* The game packets of S2: the budget of one client in one window. */
#define CONTENT_BUDGET_MS 1000
#define CONTENT_SOUNDS_PER_SECOND 20
#define CONTENT_WIDGETS_PER_SECOND 8

#endif
