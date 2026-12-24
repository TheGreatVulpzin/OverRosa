/* The records of the body of the humans (slice S5d of docs/modular.md).
 *
 * A section of a file content/<file>.ini with type=body is a skinned body that the server can give to a human, and the rules that go with it. The body files are model/<model>_<n>.csm of the same mod. The code here reads the
 * text and checks every key against a limit. It has no dependency on the game, so the server, the client, the host, the pack tool and a test
 * program all read the same record from the same text.
 *
 * Keys, all but "model" optional:
 *   model=<name>       the name of the body files (model/<name>_0.csm and the next parts).
 *   hit_mode=<mode>    base (default): the hit spheres of the game, so a big model does not give a bigger target.
 *                      model: the radii of the chunk HITS of the model file (the pack tool writes it).
 *                      manual: the radii of the keys hit0 to hit14. A key that is missing keeps the radius of the game.
 *   hit<n>=<radius>    the hit radius of the bone n (0 to 14), 0.05 to 0.75.
 *   default=<w>        yes or no (default). The body with "yes" is the body of each human that the server gives no other body, and its hit rule is
 *                      the one of the whole server. With no such body the humans keep the body of the game.
 *   group.<name>=<list>  a group of parts, of which one variant shows, for example group.hair=long:1,short:2,none. A variant is a name and its
 *                      part numbers (dress:3+5). The first variant is the default. "none" is the variant with no part. A part is in one group
 *                      at most, and a part in no group always shows. The skin under a cloth that is off shows again (the chunk HIDE).
 *   first_person=<w>   the words of the key of model/<name>.ini: full, arms, legs, torso, head, or none. The record wins over that file.
 *   hands=<w>          follow, fit or none.
 *   shoulder=<n>       0 to 1, the share of the arm turn that the clavicle follows.
 *   for=<kind>         human (default), item or object: the kind of entity that may wear the body. The catalog counts its bodies for each kind.
 *   scale=<n>          0.5 to 2: the size of the body on the screen, from the floor up. It is a look only. The hit spheres and the physics stay.
 *   skinning=<w>       linear (default) or dual (dual quaternion skinning: a twist keeps the volume, the cost is a little higher).
 */
#ifndef SR_BODY_RECORDS_H
#define SR_BODY_RECORDS_H

#include <stddef.h>
#include <stdint.h>

#include "content_limits.h"
#include "mod_message.h"

#define BODY_RECORD_NAME_SIZE 64
#define BODY_WORDS_SIZE 32
#define BODY_ISSUE_TEXT_SIZE MESSAGE_SIZE
#define BODY_FILE_MAX_SECTIONS 16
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
/* The kinds of entity, the same numbers as WireLookEntity in wire.h (0 in a record means human). */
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
#define BODY_CATALOG_ISSUES 8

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
    char name[BODY_RECORD_NAME_SIZE];
    char model[BODY_RECORD_NAME_SIZE];
    int hit_mode;
    float hit[BODY_BONES]; /* 0: the bone keeps the radius of the game */
    int group_count;
    BodyGroup groups[BODY_GROUPS];
    int is_default;
    char first_person[BODY_WORDS_SIZE];
    char hands[BODY_WORDS_SIZE];
    float shoulder;
    float scale;
    int dual; /* 1 for skinning=dual */
    int entity; /* BODY_FOR_HUMAN, BODY_FOR_ITEM or BODY_FOR_OBJECT (a record with no key for= has BODY_FOR_HUMAN) */
    int has;
} BodyRecord;

typedef struct BodyIssue {
    int line;
    char section[BODY_RECORD_NAME_SIZE];
    char text[BODY_ISSUE_TEXT_SIZE];
} BodyIssue;

typedef struct BodyParse {
    BodyRecord *records; /* room for "max" records */
    int max;
    int count;
    BodyIssue *issues; /* room for "max_issues" issues */
    int max_issues;
    int issue_count;
} BodyParse;

/* Read the text of one file (the text that content_filter makes for the type "body"). Each good section adds a record. A bad section adds an
 * issue and no record, and the other sections stay. Return the number of records that the call added, or -1 when the text is over the limit
 * of the file. */
int body_records_parse(BodyParse *parse, const char *text, size_t length);

/* Say if a text is good: at least one section and no issue. Return NULL when it is good, or a text, with the line in "why". */
const char *body_records_check(const char *text, size_t length, char *why, size_t why_size);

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
