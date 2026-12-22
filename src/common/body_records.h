/* The records of the body of the humans (slice S5d of docs/modular.md).
 *
 * A section of a file content/<file>.ini with type=body chooses the skinned body that every human of the server has (the first version has one
 * body for the whole server) and the rules that go with it. The body files are model/<model>_<n>.csm of the same mod. The code here reads the
 * text and checks every key against a limit. It has no dependency on the game, so the server, the client, the host, the pack tool and a test
 * program all read the same record from the same text.
 *
 * Keys, all but "model" optional:
 *   model=<name>       the name of the body files (model/<name>_0.csm and the next parts).
 *   hit_mode=<mode>    base (default): the hit spheres of the game, so a big model does not give a bigger target.
 *                      model: the radii of the chunk HITS of the model file (the pack tool writes it).
 *                      manual: the radii of the keys hit0 to hit14. A key that is missing keeps the radius of the game.
 *   hit<n>=<radius>    the hit radius of the bone n (0 to 14), 0.05 to 0.75.
 *   unworn=<list>      the part numbers that are off, for example 3,4. The skin under a cloth shows again (the chunk HIDE).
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

#define BODY_RECORD_NAME_SIZE 64
#define BODY_WORDS_SIZE 32
#define BODY_ISSUE_TEXT_SIZE 96
#define BODY_FILE_MAX_SECTIONS 16
#define BODY_BONES 15
#define BODY_PARTS 8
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
/* The most vertices that all parts of one body may have together, so one avatar costs no more than a known good one (the first test body has 17132). */
#define BODY_MAX_VERTICES 20000
#define BODY_CATALOG_ISSUES 8

typedef enum BodyHitMode { BODY_HIT_BASE, BODY_HIT_MODEL, BODY_HIT_MANUAL } BodyHitMode;

/* Which optional keys a record has. A value of 0 is good for the numbers, so a bit tells "set". */
#define BODY_HAS_FIRST_PERSON 1
#define BODY_HAS_HANDS 2
#define BODY_HAS_SHOULDER 4
#define BODY_HAS_UNWORN 8
#define BODY_HAS_SKINNING 16
#define BODY_HAS_SCALE 32

typedef struct BodyRecord {
    char name[BODY_RECORD_NAME_SIZE];
    char model[BODY_RECORD_NAME_SIZE];
    int hit_mode;
    float hit[BODY_BONES]; /* 0: the bone keeps the radius of the game */
    unsigned unworn;       /* a bit for each part */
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

#endif /* SR_BODY_RECORDS_H */
