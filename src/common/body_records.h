/* The records of the bodies (slice S5d of docs/modular.md).
 *
 * A section of a file content/<file>.ini with type=body is a skinned body that the server can give to a human, and the rules that go with it. The body files are model/<model>_<n>.csm of the same mod. The code here reads the
 * text and checks every key against a limit. It has no dependency on the game, so the server, the client, the host, the pack tool and a test
 * program all read the same record from the same text.
 *
 * The rows of the keys are in body_records.c. Three of them need more words:
 *   hit_mode        base: the hit spheres of the game, so a big model does not give a bigger target. model: the radii of the chunk HITS of the
 *                   model file (the pack tool writes it). manual: the radii of the keys hit0 to hit14. A key that is missing keeps the radius
 *                   of the game.
 *   default         the body with "true" is the body of each human that the server gives no other body, and its hit rule is the one of the whole
 *                   server. With no such body the humans keep the body of the game.
 *   group.<name>    a group of parts, of which one variant shows, for example group.hair=long:1,short:2,none. A variant is a name and its part
 *                   numbers (dress:3+5). The first variant is the default. "none" is the variant with no part. A part is in one group at most,
 *                   and a part in no group always shows. The skin under a cloth that is off shows again (the chunk HIDE).
 */
#ifndef SR_BODY_RECORDS_H
#define SR_BODY_RECORDS_H

#include <stdint.h>

#include "content_limits.h"
#include "mod_records.h"

#define BODY_WORDS_SIZE 32
#define BODY_BONES 15
#define BODY_PARTS CONTENT_SKIN_PARTS
#define BODY_GROUPS CONTENT_BODY_GROUPS
#define BODY_VARIANTS CONTENT_BODY_VARIANTS
#define BODY_GROUP_NAME_SIZE 32
#define BODY_CHOICE_ISSUE_SIZE MESSAGE_SIZE
#define BODY_HIT_MIN 0.05
#define BODY_HIT_MAX 0.75
#define BODY_SCALE_MIN 0.5
#define BODY_SCALE_MAX 2.0
/* The kinds of entity, the same numbers as WireLookEntity in wire.h. */
#define BODY_FOR_HUMAN 1
#define BODY_FOR_ITEM 2
#define BODY_FOR_OBJECT 3
#define BODY_KINDS 3
/* The bodies of one kind (the same as CONTENT_SKIN_BODIES and WIRE_APPEARANCE_BODIES), and of the whole catalog. */
#define BODY_PER_KIND 8
#define BODY_CATALOG_MAX (BODY_KINDS * BODY_PER_KIND)
/* The most vertices that a human can show at a time (the parts in no group, and the largest variant of each group), so one avatar costs no more
 * than a known good one (the first test body has 17132). The second limit is for the memory: all the parts of the body together. */
#define BODY_MAX_VERTICES 20000
#define BODY_MAX_VERTICES_ALL 60000

typedef enum BodyHitMode { BODY_HIT_BASE, BODY_HIT_MODEL, BODY_HIT_MANUAL } BodyHitMode;

/* Which optional keys a record has. A value of 0 is good for the numbers, so a bit tells "set". */
#define BODY_HAS_FIRST_PERSON 1
#define BODY_HAS_HANDS 2
#define BODY_HAS_SHOULDER 4
#define BODY_HAS_SKINNING 8
#define BODY_HAS_SCALE 16

typedef struct BodyVariant {
    char name[BODY_GROUP_NAME_SIZE];
    uint32_t parts; /* a bit for each part. 0 for "none" */
} BodyVariant;

typedef struct BodyGroup {
    char name[BODY_GROUP_NAME_SIZE];
    int count;
    BodyVariant variants[BODY_VARIANTS]; /* the first one is the default */
} BodyGroup;

typedef struct BodyRecord {
    char name[MOD_NAME_SIZE];
    char model[MOD_REF_SIZE];
    int hit_mode;
    float hit[BODY_BONES]; /* 0: the bone keeps the radius of the game */
    int group_count;
    BodyGroup groups[BODY_GROUPS];
    int is_default;
    char first_person[BODY_WORDS_SIZE];
    char hands[BODY_WORDS_SIZE];
    float shoulder;
    float scale;
    int dual; /* the key skinning: 0 linear, 1 dual */
    int entity; /* BODY_FOR_HUMAN, BODY_FOR_ITEM or BODY_FOR_OBJECT (the key applies_to) */
    int has;
} BodyRecord;

extern const ModType mod_type_body;

/* The parts that a body shows when the server chooses no variant, as a mask. A bit can be set for a part that the model does not have. */
uint32_t body_record_default_parts(const BodyRecord *record);

/* The parts that a body shows with a choice of variants: "clothes=jacket hair=short". A group that is not in the text has its default, so an empty
 * text or NULL gives the default parts. Return 0 for a text with a group or a variant that the body does not have, or a group that comes twice.
 * "why" (may be NULL) then says what is wrong. */
int body_record_choose(const BodyRecord *record, const char *choice, uint32_t *parts, char *why, size_t why_size);

/* Check a record against its model: "vertices" has the number of vertices of each part. Return NULL when the body is good, or a text: a group names a
 * part that the model does not have, or the body has too many vertices. "record" may be NULL for a body with no record. */
const char *body_record_fits(const BodyRecord *record, const uint32_t *vertices, int parts);

#endif /* SR_BODY_RECORDS_H */
