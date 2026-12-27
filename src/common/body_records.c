/* The keys of a body. See body_records.h. */
#include "body_records.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_parts.h"

/* The name of a group or of a variant, up to "end": a to z, 0 to 9 and "_". */
static int group_name(char out[BODY_GROUP_NAME_SIZE], const char *text, const char *end)
{
    const size_t n = (size_t)(end - text);
    size_t i;

    if (n == 0 || n >= BODY_GROUP_NAME_SIZE)
        return 0;
    for (i = 0; i < n; i++)
        if (!((text[i] >= 'a' && text[i] <= 'z') || (text[i] >= '0' && text[i] <= '9') || text[i] == '_'))
            return 0;
    memcpy(out, text, n);
    out[n] = 0;
    return 1;
}

static uint32_t group_parts(const BodyGroup *group)
{
    uint32_t parts = 0;
    int v;

    for (v = 0; v < group->count; v++)
        parts |= group->variants[v].parts;
    return parts;
}

/* Read "long:1,short:2+3,none" as a new group of the record. "key" is the whole key and "name" is the group. */
static int read_group(void *data, const char *key, const char *name, const char *value, char *why, size_t why_size)
{
    BodyRecord *record = data;
    BodyGroup *group;
    const char *at = value;
    char expected[128];
    uint32_t parts;
    int g;

    snprintf(expected, sizeof expected, "variants as name:part+part or none, with parts from 0 to %d", BODY_PARTS - 1);
    if (record->group_count >= BODY_GROUPS) {
        snprintf(why, why_size, "too many groups (max %d)", BODY_GROUPS);
        return 0;
    }
    group = &record->groups[record->group_count];
    memset(group, 0, sizeof *group);
    if (!group_name(group->name, name, name + strlen(name))) {
        message_invalid(why, why_size, "key", key, "group.<name> with a-z, 0-9 and _");
        return 0;
    }
    for (g = 0; g < record->group_count; g++)
        if (!strcmp(record->groups[g].name, group->name)) {
            message_name(why, why_size, "duplicate key", key, NULL);
            return 0;
        }
    for (;;) {
        const char *end = at + strcspn(at, ","), *colon = memchr(at, ':', (size_t)(end - at));
        BodyVariant *variant = &group->variants[group->count];
        int v;

        if (group->count >= BODY_VARIANTS) {
            snprintf(why, why_size, "%s: too many variants (max %d)", key, BODY_VARIANTS);
            return 0;
        }
        if (!group_name(variant->name, at, colon != NULL ? colon : end) || (colon == NULL) != !strcmp(variant->name, "none")) {
            message_value(why, why_size, key, value, expected);
            return 0;
        }
        for (v = 0; v < group->count; v++)
            if (!strcmp(group->variants[v].name, variant->name)) {
                snprintf(why, why_size, "%s: duplicate variant \"%s\"", key, variant->name);
                return 0;
            }
        while (colon != NULL && colon < end) {
            const char *digit = colon + 1;
            unsigned part = 0;

            while (digit < end && *digit >= '0' && *digit <= '9' && digit - colon <= 2)
                part = part * 10 + (unsigned)(*digit++ - '0');
            if (digit == colon + 1 || part >= BODY_PARTS || (digit < end && *digit != '+') || (variant->parts >> part & 1u)) {
                message_value(why, why_size, key, value, expected);
                return 0;
            }
            variant->parts |= (uint32_t)1 << part;
            colon = digit;
        }
        group->count++;
        if (*end == 0)
            break;
        at = end + 1;
    }
    parts = group_parts(group);
    for (g = 0; g < record->group_count; g++)
        if (group_parts(&record->groups[g]) & parts) {
            snprintf(why, why_size, "%s: a part is already in group.%s", key, record->groups[g].name);
            return 0;
        }
    record->group_count++;
    return 1;
}

/* hit<n>=radius of the bone n. "field" is BodyRecord.hit. */
static int read_hit(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    float *hit = field;
    const int bone = strlen(part) > 2 || (part[0] == '0' && part[1] != 0) ? BODY_BONES : atoi(part);
    char expected[32];
    double v;

    if (bone >= BODY_BONES) {
        snprintf(expected, sizeof expected, "hit0 to hit%d", BODY_BONES - 1);
        message_invalid(why, why_size, "key", name, expected);
        return 0;
    }
    if (hit[bone] > 0.0f) {
        message_name(why, why_size, "duplicate key", name, NULL);
        return 0;
    }
    if (!mod_read_number(value, MOD_UNIT_LENGTH, BODY_HIT_MIN, BODY_HIT_MAX, &v))
        return 0;
    hit[bone] = (float)v;
    return 1;
}

#define FIELD(f) offsetof(BodyRecord, f), sizeof(((BodyRecord *)0)->f)

static const char *const first_person_words[] = {"full", "arms", "legs", "torso", "head", "none", NULL};
static const char *const hands_words[] = {"follow", "fit", "none", NULL};
/* The order of BodyHitMode. */
static const char *const hit_mode_words[] = {"base", "model", "manual", NULL};
static const char *const skinning_words[] = {"linear", "dual", NULL};
/* The order of BODY_FOR_HUMAN, BODY_FOR_ITEM and BODY_FOR_OBJECT. */
static const char *const applies_words[] = {"human", "item", "prop", NULL};

static const ModKey own[] = {
    {"model", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(model), .flags = MOD_KEY_NEEDED | MOD_KEY_OWN, .help = "The name of the body files: model/<name>_0.csm and the next parts"},
    {"applies_to", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(entity), .words = applies_words, .standard = "human", .help = "What the body is for"},
    {"default", MOD_KEY_YES_NO, MOD_UNIT_NONE, FIELD(is_default), .help = "Each human that gets no other body has this one"},
    {"group.<name>", MOD_KEY_CUSTOM, .expected = "variants as name:part+part or none", .read = read_group, .help = "A group of parts with its variants"},
    {"hit_mode", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(hit_mode), .words = hit_mode_words, .standard = "base", .help = "Where the hit spheres come from"},
    {"hit<n>", MOD_KEY_CUSTOM, MOD_UNIT_LENGTH, FIELD(hit), .min = BODY_HIT_MIN, .max = BODY_HIT_MAX, .expected = "a length from 0.05m to 0.75m",
     .read = read_hit, .help = "The hit radius of the bone n, for hit_mode=manual"},
    {"first_person", MOD_KEY_WORDS, MOD_UNIT_NONE, FIELD(first_person), .max = 5, .words = first_person_words, .help = "What the player sees of the own body"},
    {"hands", MOD_KEY_WORDS, MOD_UNIT_NONE, FIELD(hands), .max = 1, .words = hands_words, .help = "How the hands go to an item"},
    {"shoulder", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(shoulder), .min = 0, .max = 1, .help = "The part of the turn of the arm that the shoulder follows"},
    {"scale", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(scale), .min = BODY_SCALE_MIN, .max = BODY_SCALE_MAX,
     .help = "The size on the screen, from the floor up. The hit spheres and the physics stay"},
    {"skinning", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(dual), .words = skinning_words, .standard = "linear",
     .help = "How the skin bends. With dual a twist keeps the volume, and the cost is a little higher"},
};

static const ModKeyGroup groups[] = {MOD_OWN(own)};

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    BodyRecord *r = data;
    const int hits = mod_seen(seen, "hit<n>");

    if (r->hit_mode == BODY_HIT_MANUAL && !hits) {
        snprintf(why, why_size, "hit_mode: manual requires at least one hit<n> key");
        return 0;
    }
    if (r->hit_mode != BODY_HIT_MANUAL && hits) {
        snprintf(why, why_size, "hit<n>: requires hit_mode=manual");
        return 0;
    }
    r->entity += BODY_FOR_HUMAN;
    r->has = (mod_seen(seen, "first_person") ? BODY_HAS_FIRST_PERSON : 0) | (mod_seen(seen, "hands") ? BODY_HAS_HANDS : 0) |
             (mod_seen(seen, "shoulder") ? BODY_HAS_SHOULDER : 0) | (mod_seen(seen, "skinning") ? BODY_HAS_SKINNING : 0) |
             (mod_seen(seen, "scale") ? BODY_HAS_SCALE : 0);
    return 1;
}

/* Each kind of entity has its own numbers, from 1. */
static void room(const void *record, int *start, int *count)
{
    *start = (((const BodyRecord *)record)->entity - 1) * BODY_PER_KIND;
    *count = BODY_PER_KIND;
}

static int review(const void *records, int count, const void *record, char *why, size_t why_size)
{
    const BodyRecord *all = records, *body = record;
    int i;

    for (i = 0; body->is_default && i < count; i++)
        if (all[i].entity == body->entity && all[i].is_default) {
            snprintf(why, why_size, "default: body \"%s\" already has default=yes, ignoring this one", all[i].name);
            return 1;
        }
    return 0;
}

const ModType mod_type_body = {
    .name = "body", .record_size = sizeof(BodyRecord), .max_sections = 16, .max_records = BODY_CATALOG_MAX, .first_number = 1, .groups = groups,
    .group_count = MOD_COUNT(groups), .finish = finish, .room = room, .review = review, .help = "A skinned body that the server can give to a human",
};

uint32_t body_record_default_parts(const BodyRecord *record)
{
    uint32_t parts = 0xffffffffu;
    int g;

    for (g = 0; g < record->group_count; g++)
        parts = (parts & ~group_parts(&record->groups[g])) | record->groups[g].variants[0].parts;
    return parts;
}

int body_record_choose(const BodyRecord *record, const char *choice, uint32_t *parts, char *why, size_t why_size)
{
    uint32_t shown = body_record_default_parts(record);
    unsigned seen = 0;
    char nothing[1];

    if (why == NULL || why_size == 0) {
        why = nothing;
        why_size = sizeof nothing;
    }
    if (choice == NULL)
        choice = "";
    for (;;) {
        char name[BODY_GROUP_NAME_SIZE], variant[BODY_GROUP_NAME_SIZE];
        const char *end, *equals;
        MessageMatch match;
        int g, v;

        choice += strspn(choice, " ");
        if (*choice == 0)
            break;
        end = choice + strcspn(choice, " ");
        equals = memchr(choice, '=', (size_t)(end - choice));
        if (equals == NULL || !group_name(name, choice, equals) || !group_name(variant, equals + 1, end)) {
            message_invalid(why, why_size, "choice", choice, "group=variant");
            return 0;
        }
        message_match_start(&match, name);
        for (g = 0; g < record->group_count && strcmp(record->groups[g].name, name) != 0; g++)
            message_match_add(&match, record->groups[g].name);
        if (g == record->group_count) {
            message_not_found(why, why_size, "group", name, &match, NULL);
            return 0;
        }
        if (seen >> g & 1u) {
            message_name(why, why_size, "duplicate group", name, NULL);
            return 0;
        }
        seen |= 1u << g;
        message_match_start(&match, variant);
        for (v = 0; v < record->groups[g].count && strcmp(record->groups[g].variants[v].name, variant) != 0; v++)
            message_match_add(&match, record->groups[g].variants[v].name);
        if (v == record->groups[g].count) {
            message_not_found(why, why_size, "variant", variant, &match, NULL);
            return 0;
        }
        shown = (shown & ~group_parts(&record->groups[g])) | record->groups[g].variants[v].parts;
        choice = end;
    }
    *parts = shown;
    return 1;
}

static uint64_t vertices_of(uint32_t mask, const uint32_t *vertices, int parts)
{
    uint64_t sum = 0;
    int p;

    for (p = 0; p < parts; p++)
        if (mask >> p & 1u)
            sum += vertices[p];
    return sum;
}

const char *body_record_fits(const BodyRecord *record, const uint32_t *vertices, int parts)
{
    const uint32_t exist = parts >= 32 ? 0xffffffffu : ((uint32_t)1 << parts) - 1u;
    uint32_t grouped = 0;
    uint64_t largest = 0;
    int g, v;

    for (g = 0; record != NULL && g < record->group_count; g++) {
        const uint32_t mask = group_parts(&record->groups[g]);
        uint64_t most = 0;

        if (mask & ~exist)
            return "group uses a part that the model does not have";
        grouped |= mask;
        for (v = 0; v < record->groups[g].count; v++) {
            const uint64_t size = vertices_of(record->groups[g].variants[v].parts, vertices, parts);

            most = size > most ? size : most;
        }
        largest += most;
    }
    largest += vertices_of(exist & ~grouped, vertices, parts);
    if (largest > BODY_MAX_VERTICES)
        return "visible parts have too many vertices (max 20000)";
    if (vertices_of(exist, vertices, parts) > BODY_MAX_VERTICES_ALL)
        return "model has too many vertices (max 60000)";
    return NULL;
}
