/* The names in the records of the mods that lead to nothing. See host_refs.h. */
#include "host_refs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "action_records.h"
#include "entity_look.h"
#include "input_records.h"
#include "mod_condition.h"
#include "mod_message.h"
#include "mod_parts.h"
#include "item_records.h"
#include "map_records.h"
#include "mod_states.h"
#include "prop_records.h"
#include "shop_records.h"
#include "vehicle_records.h"

#ifdef _WIN32
#define host_stricmp _stricmp
#else
#include <strings.h>
#define host_stricmp strcasecmp
#endif

#define TYPES_MAX 32

/* The records of every type. A new type needs no code here: the rows of its keys say which names it has. */
typedef struct Check {
    HostCatalog *catalog;
    ModTable tables[TYPES_MAX]; /* in the order of mod_type_at */
    /* The section that the check reads now. */
    const char *mod, *section;
} Check;

static void warn(HostCatalog *catalog, const char *text)
{
    if (catalog->warning_count < HOST_MAX_WARNINGS)
        snprintf(catalog->warnings[catalog->warning_count++], HOST_ISSUE_SIZE, "%s", text);
}

/* The warning of a name that leads to nothing: the closest name when one is near, or else what the check expects. */
static void missing(const Check *check, const char *key, const char *kind, const char *name, const MessageMatch *match, const char *expected)
{
    char problem[MESSAGE_SIZE], text[HOST_ISSUE_SIZE];

    message_not_found(problem, sizeof problem, kind, name, match, expected);
    snprintf(text, sizeof text, "%s: [%s] %s: %s", check->mod, check->section, key, problem);
    warn(check->catalog, text);
}

/* The path without the folder and one of the extensions, or 0 when the path is another kind of file. */
static int file_name(char out[OFFER_PATH_SIZE], const char *path, const char *folder, const char *const *extensions, int count)
{
    const size_t skip = strlen(folder), length = strlen(path);
    int e;

    if (length <= skip + 1 || length >= OFFER_PATH_SIZE || path[skip] != '/')
        return 0;
    memcpy(out, path, skip);
    out[skip] = 0;
    if (host_stricmp(out, folder) != 0)
        return 0;
    for (e = 0; e < count; e++) {
        const size_t end = strlen(extensions[e]);

        if (length > skip + 1 + end && host_stricmp(path + length - end, extensions[e]) == 0) {
            memcpy(out, path + skip + 1, length - skip - 1 - end);
            out[length - skip - 1 - end] = 0;
            return 1;
        }
    }
    return 0;
}

/* Look for the file <folder>/<name> with one of the extensions in the mod of the section. The buildings of all the mods are in one list, so a building
 * with no mod in its name can come from each of them. */
static void check_file(const Check *check, const char *key, const char *kind, const char *folder, const char *name, const char *const *extensions, int count)
{
    char owner[MOD_REF_SIZE], plain[MOD_REF_SIZE], path[OFFER_PATH_SIZE], expected[OFFER_PATH_SIZE + 16], wanted[OFFER_PATH_SIZE], file[OFFER_PATH_SIZE];
    MessageMatch match;
    const int any_mod = host_stricmp(extensions[0], ".sbb") == 0 && strchr(name, ':') == NULL;
    int m, f, used;

    if (name[0] == 0 || !mod_ref_split(name, check->mod, owner, plain, sizeof owner))
        return;
    name = plain;
    /* A name with the extension is a common mistake. The match looks at the name without it. */
    snprintf(path, sizeof path, "%s/%s", folder, name);
    if (!file_name(wanted, path, folder, extensions, count))
        snprintf(wanted, sizeof wanted, "%s", name);
    message_match_start(&match, wanted);
    for (m = 0; m < check->catalog->mod_count; m++) {
        const HostMod *mod = &check->catalog->mods[m];

        if (!any_mod && host_stricmp(mod->id, owner) != 0)
            continue;
        for (f = 0; f < mod->file_count; f++) {
            if (!file_name(file, mod->files[f].path, folder, extensions, count))
                continue;
            if (host_stricmp(file, name) == 0)
                return;
            message_match_add(&match, file);
        }
    }
    used = snprintf(expected, sizeof expected, "%s/%s%s", folder, wanted, extensions[0]);
    if (count > 1 && used > 0 && (size_t)used < sizeof expected)
        snprintf(expected + used, sizeof expected - (size_t)used, " or %s", extensions[1]);
    missing(check, key, kind, name, &match, expected);
}

static const ModTable *table_of(const Check *check, ModTarget target);

/* The places of a table. The things of the game that a patch changed can be after the last record. */
static int places_of(const ModTable *table)
{
    return table->grows ? table->count : mod_type_places(table->type);
}

/* Say if a record of a kind has the name. */
static int has_record(const Check *check, ModTarget target, const char *ref)
{
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    ModTarget of;
    int t;

    if (!mod_ref_split(ref, check->mod, mod, name, sizeof mod))
        return 0;
    for (t = 0; (of = mod_target_kind(target, t)) != MOD_TARGET_NONE; t++) {
        const ModTable *table = table_of(check, of);

        if (table != NULL && mod_table_find(table, mod, name) >= 0)
            return 1;
    }
    return 0;
}

static void check_registry_file(const Check *check, const ModKey *key, const char *name)
{
    static const char *const models[] = {".csm"}, *const textures[] = {".png", ".dds"}, *const sounds[] = {".wav", ".ogg"}, *const buildings[] = {".sbb"};
    const char *kind = mod_target_name(key->target);

    if ((key->flags & MOD_KEY_HIDE) != 0 && mod_name_equal(name, MOD_NONE))
        return;
    if ((key->flags & MOD_KEY_GAME) != 0 && strncmp(name, MOD_GAME_PREFIX, strlen(MOD_GAME_PREFIX)) == 0)
        return;
    if ((key->flags & MOD_KEY_RECORD) != 0 && has_record(check, key->target, name))
        return;
    if (key->target == MOD_TARGET_MODEL)
        check_file(check, key->name, kind, kind, name, models, 1);
    else if (key->target == MOD_TARGET_TEXTURE)
        check_file(check, key->name, kind, kind, name, textures, 2);
    else if (key->target == MOD_TARGET_SOUND || key->target == MOD_TARGET_EFFECT)
        check_file(check, key->name, kind, kind, name, sounds, 2);
    else if (key->target == MOD_TARGET_BUILDING)
        check_file(check, key->name, kind, "data/building", name, buildings, 1);
}

/* The records that a kind of thing has, or NULL for a kind that no record makes. */
static const ModTable *table_of(const Check *check, ModTarget target)
{
    int t;

    for (t = 0; t < mod_type_count() && t < TYPES_MAX; t++)
        if (strcmp(mod_type_at(t)->name, mod_target_name(target)) == 0)
            return &check->tables[t];
    return NULL;
}

/* The name of a thing. The closest name comes from the same mod and, for a name with no prefix, from the game too. */
static void check_name(const Check *check, const char *key, ModTarget target, const char *ref)
{
    ModTarget of;
    const char *kind = mod_target_name(target);
    const int prefixed = strchr(ref, ':') != NULL;
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE], full[MESSAGE_NAME_SIZE * 2];
    MessageMatch match;
    int i, t, base, known = 0;

    if (ref[0] == 0 || mod_name_equal(ref, MOD_NONE) || !mod_ref_split(ref, check->mod, mod, name, sizeof mod))
        return;
    base = mod_name_equal(mod, MOD_GAME);
    if (base && mod_game_find(target, name) >= 0)
        return;
    message_match_start(&match, name);
    for (t = 0; !base && (of = mod_target_kind(target, t)) != MOD_TARGET_NONE; t++) {
        const ModTable *table = table_of(check, of);

        if (table == NULL)
            continue;
        known = 1;
        if (mod_table_find(table, mod, name) >= 0)
            return;
        for (i = 0; i < table->count; i++) {
            const char *entry = (const char *)table->entries + (size_t)i * table->entry_size;

            if (mod_name_equal(entry, mod))
                message_match_add(&match, entry + table->record_at);
        }
    }
    if (!base && !known)
        return;
    /* A name with no mod id can also be the label of a building of a map, and the host does not read the maps. */
    if (target == MOD_TARGET_SHOP && !prefixed && match.best[0] == 0)
        return;
    if (match.best[0] == 0 && (base || !prefixed)) {
        base = 1;
        for (t = 0; (of = mod_target_kind(target, t)) != MOD_TARGET_NONE; t++)
            for (i = 0; i < mod_game_count(of); i++)
                message_match_add(&match, mod_game_name(of, i));
    }
    if (match.best[0] != 0 && (base || prefixed)) {
        snprintf(full, sizeof full, "%s:%s", base ? MOD_GAME : mod, match.best);
        snprintf(match.best, sizeof match.best, "%s", full);
    }
    snprintf(full, sizeof full, "a section [%s] with type=%s", name,
             target == MOD_TARGET_ENTITY    ? "item, type=vehicle or type=prop"
             : target == MOD_TARGET_EFFECT  ? "effect or type=sound"
             : target == MOD_TARGET_PRODUCT ? "item, type=vehicle, type=prop or type=action"
                                            : kind);
    missing(check, key, kind, ref, &match, prefixed ? NULL : full);
}

/* The states, the lights and the parts of a record of an item, a vehicle or a prop. */
static const ModStates *states_of(ModTarget kind, const char *record)
{
    if (kind == MOD_TARGET_ITEM)
        return &((const ItemRecord *)(const void *)record)->states;
    if (kind == MOD_TARGET_VEHICLE)
        return &((const VehicleRecord *)(const void *)record)->states;
    return &((const PropRecord *)(const void *)record)->states;
}

/* The effects of the events, or their actions. */
static void check_look(const Check *check, const EntityLook *look, int action)
{
    int k;

    for (k = 0; k < look->event_count; k++) {
        char key[LOOK_NAME_SIZE + 8];

        snprintf(key, sizeof key, action ? "%s_action" : "%s_effect", look->events[k].name);
        check_name(check, key, action ? MOD_TARGET_ACTION : MOD_TARGET_EFFECT, action ? look->events[k].action : look->events[k].effect);
    }
}

/* Say if a record of a thing has the state. A game state needs no record. */
static void check_state(const Check *check, const char *key, const char *name)
{
    static const ModTarget kinds[] = {MOD_TARGET_ITEM, MOD_TARGET_VEHICLE, MOD_TARGET_PROP};
    const int number = entity_state_number(name);
    MessageMatch match;
    int k, i, s;

    if (number < ENTITY_STATE_COUNT)
        return;
    message_match_start(&match, name);
    for (k = 0; k < ENTITY_STATE_COUNT; k++)
        if (((ITEM_STATES | PROP_STATES | VEHICLE_STATES) & STATE_BIT(k)) != 0)
            message_match_add(&match, entity_state_name((EntityState)k));
    for (k = 0; k < MOD_COUNT(kinds); k++) {
        const ModTable *table = table_of(check, kinds[k]);

        for (i = 0; table != NULL && i < places_of(table); i++) {
            const char *entry = (const char *)table->entries + (size_t)i * table->entry_size;
            const ModStates *states = states_of(kinds[k], entry + table->record_at);

            if (entry[0] == 0)
                continue;
            if (mod_states_find(states, number) >= 0)
                return;
            for (s = 0; s < states->state_count; s++)
                message_match_add(&match, states->states[s].name);
        }
    }
    missing(check, key, "state", name, &match, "a key state.<name>");
}

/* The names of the statuses, the missions and the states in a condition. */
static void check_condition(const Check *check, const char *key, const char *text)
{
    Condition condition;
    int i;

    condition_read(text, &condition, NULL, 0);
    for (i = 0; i < condition.count; i++)
        if (condition.terms[i].value == CONDITION_STATE)
            check_state(check, key, condition.names + condition.terms[i].name);
        else if (condition_has_name((ConditionValue)condition.terms[i].value))
            check_name(check, key, condition.terms[i].value == CONDITION_STATUS ? MOD_TARGET_STATUS : MOD_TARGET_MISSION, condition.names + condition.terms[i].name);
}

/* The names in one value. "shown" is the key that a message shows. */
static void check_value(const Check *check, const ModKey *key, const char *shown, ModTarget target, const char *field)
{
    ModKey named = *key;
    char ref[MOD_REF_SIZE];

    named.name = shown;
    if (key->read == condition_read_key)
        check_condition(check, shown, field);
    if (key->kind == MOD_KEY_TEXT)
        while (input_mark_next(&field, ref, sizeof ref))
            check_name(check, shown, MOD_TARGET_INPUT, ref);
    if (target == MOD_TARGET_NONE)
        return;
    if (key->kind == MOD_KEY_FILE)
        check_registry_file(check, &named, field);
    else if (key->kind == MOD_KEY_FILES)
        while (mod_list_next(&field, ref, sizeof ref))
            check_registry_file(check, &named, ref);
    else if (key->kind == MOD_KEY_NAME)
        check_name(check, shown, target, field);
    else if (key->kind == MOD_KEY_NAMES)
        while (mod_list_next(&field, ref, sizeof ref)) {
            if ((key->flags & MOD_KEY_WEIGHT) != 0)
                mod_name_weight(ref);
            check_name(check, shown, target, ref);
        }
}

/* The name of a key of a family: "mount.sight.item" from mount.<name>.item. */
static const char *family_key(const char *family, const char *part, char *out, size_t size)
{
    snprintf(out, size, "%.*s%s%s", (int)strcspn(family, "<"), family, part, strchr(family, '>') + 1);
    return out;
}

/* The names in the values of an attachment for the keys of its gun. */
static void check_changes(const Check *check, const ModKey *key, const ModChanges *changes)
{
    char shown[MOD_NAME_SIZE * 2];
    int i;

    for (i = 0; i < changes->count; i++) {
        const ModKey *row = changes->list[i].key;

        if (changes->list[i].op == '=')
            check_value(check, row, family_key(key->name, strchr(row->name, '.') + 1, shown, sizeof shown), row->target, changes->list[i].value);
    }
}

/* ---- the shops ---- */

/* The record that a name of a shop leads to, or NULL. "kind" gets its kind. */
static const char *find_product(const Check *check, const char *ref, ModTarget *kind, char mod[MOD_NAME_SIZE], char name[MOD_NAME_SIZE])
{
    int i, place;

    *kind = MOD_TARGET_NONE;
    if (!mod_ref_split(ref, check->mod, mod, name, MOD_NAME_SIZE))
        return NULL;
    for (i = 0; (*kind = mod_target_kind(MOD_TARGET_PRODUCT, i)) != MOD_TARGET_NONE; i++) {
        const ModTable *table = table_of(check, *kind);

        place = table != NULL ? mod_table_find(table, mod, name) : -1;
        if (place >= 0)
            return (const char *)table->entries + (size_t)place * table->entry_size + table->record_at;
    }
    return NULL;
}

/* An action with no title has no button. */
static void check_products(const Check *check, const char *key, const char *list)
{
    char ref[MOD_REF_SIZE], mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE], text[HOST_ISSUE_SIZE];
    ModTarget kind;

    while (mod_list_next(&list, ref, sizeof ref)) {
        const char *record = find_product(check, ref, &kind, mod, name);

        if (record == NULL || kind != MOD_TARGET_ACTION || ((const ActionRecord *)(const void *)record)->title[0] != 0)
            continue;
        snprintf(text, sizeof text, "%s: [%s] %s: action \"%s\" has no title", check->mod, check->section, key, ref);
        warn(check->catalog, text);
    }
}

/* Say if a list of a shop has a name, as the name of a price finds its row (shop_catalog.c). */
static int list_has(const Check *check, const char *list, const char *ref)
{
    char one[MOD_REF_SIZE], mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE], other[MOD_NAME_SIZE], wanted[MOD_NAME_SIZE];
    const int prefixed = strchr(ref, ':') != NULL;

    if (!mod_ref_split(ref, check->mod, other, wanted, sizeof other))
        return 0;
    while (mod_list_next(&list, one, sizeof one))
        if (mod_ref_split(one, check->mod, mod, name, sizeof mod) && mod_name_equal(name, wanted) && (!prefixed || mod_name_equal(mod, other)))
            return 1;
    return 0;
}

/* Say if a thing names the shop in its key "shop". */
static int names_shop(const Check *check, const char *ref)
{
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE], one[MOD_REF_SIZE], other[MOD_NAME_SIZE], shop[MOD_NAME_SIZE];
    ModTarget kind;
    const char *record = find_product(check, ref, &kind, mod, name), *list = NULL;
    const ModType *type = record != NULL ? mod_type_find(mod_target_name(kind)) : NULL;
    int k;

    for (k = 0; type != NULL && k < mod_key_count(type); k++) {
        size_t base = 0;
        const ModKey *key = mod_key_at(type, k, &base);

        if (key->target == MOD_TARGET_SHOP)
            list = record + base + key->offset;
    }
    while (list != NULL && mod_list_next(&list, one, sizeof one))
        if (mod_ref_split(one, mod, other, shop, sizeof other) && mod_name_equal(other, check->mod) && mod_name_equal(shop, check->section))
            return 1;
    return 0;
}

static void check_shop(const Check *check, const ShopRecord *shop)
{
    static const char *const keys[SHOP_VALUE_KINDS] = {"price", "sell_price", "stock"};
    char shown[MOD_REF_SIZE + 16], text[HOST_ISSUE_SIZE];
    int i, t;

    check_products(check, "buy_list", shop->buy_list);
    for (t = 0; t < shop->tab_count; t++) {
        snprintf(shown, sizeof shown, "tab.%s", shop->tabs[t].name);
        check_products(check, shown, shop->tabs[t].list);
    }
    for (i = 0; i < shop->values.count; i++) {
        const ShopValue *value = &shop->values.list[i];
        const char *ref = shop_value_name(shop, value);
        /* The price of a thing also gives the price of its sale. */
        int here = value->kind != SHOP_VALUE_STOCK && list_has(check, shop->sell_list, ref);

        if (value->kind != SHOP_VALUE_SELL_PRICE)
            here = here || list_has(check, shop->buy_list, ref) || names_shop(check, ref);
        for (t = 0; t < shop->tab_count && value->kind != SHOP_VALUE_SELL_PRICE; t++)
            here = here || list_has(check, shop->tabs[t].list, ref);
        if (here)
            continue;
        snprintf(text, sizeof text, "%s: [%s] %s.%s: \"%s\" is not in %s", check->mod, check->section, keys[value->kind], ref, ref,
                 value->kind == SHOP_VALUE_SELL_PRICE ? "sell_list" : "a list of this shop");
        warn(check->catalog, text);
    }
}

/* Every key of a record that names a file or a thing. */
static void check_record(const Check *check, const ModType *type, const char *record)
{
    const int count = mod_key_count(type);
    const int wants_item = type == &mod_type_action && action_wants_item((const ActionRecord *)(const void *)record);
    int k;

    for (k = 0; k < count; k++) {
        size_t base = 0;
        const ModKey *key = mod_key_at(type, k, &base);
        const char *group = record + base, *field = group + key->offset;
        const ModTarget target = wants_item && key->target == MOD_TARGET_ENTITY ? MOD_TARGET_ITEM : key->target;

        if (key->read == entity_look_read_event || key->read == entity_look_read_action)
            check_look(check, (const EntityLook *)(const void *)field, key->read == entity_look_read_action);
        else if (key->kind == MOD_KEY_CHANGE)
            check_changes(check, key, (const ModChanges *)(const void *)field);
        else if (key->list != NULL) {
            const char *thing = group + key->list->first;
            const int things = *(const int *)(const void *)(group + key->list->count);
            char shown[MOD_NAME_SIZE * 2];
            int i;

            for (i = 0; i < things; i++, thing += key->list->step)
                check_value(check, key, family_key(key->name, thing, shown, sizeof shown), target, thing + key->offset);
        } else
            check_value(check, key, key->name, target, field);
    }
    if (type == &mod_type_action && ((const ActionRecord *)(const void *)record)->kind == ACTION_SET_STATE)
        check_state(check, "state", ((const ActionRecord *)(const void *)record)->state);
}

/* A chain of actions that never ends. The game stops it at the limit, and the author must know. */
static void check_chain(const Check *check, const ModTable *table, int place)
{
    char problem[MESSAGE_SIZE], text[HOST_ISSUE_SIZE];

    if (!action_chain_problem(table, place, problem, sizeof problem))
        return;
    snprintf(text, sizeof text, "%s: [%s] %s", check->mod, check->section, problem);
    warn(check->catalog, text);
}

/* The author must know about a light that flashes too fast for some players. The light stays as it is. A light of the map has no name. */
static void check_light(const Check *check, const ModLight *light)
{
    const float flashes = mod_light_flashes(light);
    char text[HOST_ISSUE_SIZE];

    if (flashes <= LIGHT_FLASHES_SAFE)
        return;
    snprintf(text, sizeof text, "%s: [%s] %s%s%spattern: %.3g flashes per second, more than %g can cause seizures", check->mod, check->section,
             light->name[0] != 0 ? "light." : "", light->name, light->name[0] != 0 ? "." : "", flashes, LIGHT_FLASHES_SAFE);
    warn(check->catalog, text);
}

static void check_flashes(const Check *check, const ModStates *states)
{
    int i;

    for (i = 0; i < states->light_count; i++)
        check_light(check, &states->lights[i]);
}

/* Read the records of one type of all the mods. */
static int load(ModTable *table, const ModType *type, const ModBuildText *text)
{
    table->type = type;
    table->record_at = MOD_NAME_SIZE;
    table->entry_size = (MOD_NAME_SIZE + type->record_size + 7) & ~(size_t)7;
    table->grows = type->game_count == 0;
    if (!table->grows)
        table->entries = calloc((size_t)mod_type_places(type), table->entry_size);
    table->issues = calloc(MOD_TABLE_ISSUES, sizeof table->issues[0]);
    if ((!table->grows && table->entries == NULL) || table->issues == NULL)
        return 0;
    mod_table_read(table, text->bytes, text->length);
    return 1;
}

void host_refs_check(HostCatalog *catalog)
{
    static const ModTarget kinds[] = {MOD_TARGET_ITEM, MOD_TARGET_VEHICLE, MOD_TARGET_PROP};
    Check check = {0};
    int i, k, t, good = catalog->records != NULL;

    check.catalog = catalog;
    for (t = 0; good && t < mod_type_count() && t < TYPES_MAX; t++)
        good = load(&check.tables[t], mod_type_at(t), &catalog->records->server);
    for (t = 0; good && t < mod_type_count() && t < TYPES_MAX; t++)
        for (i = 0; i < places_of(&check.tables[t]); i++) {
            check.mod = (const char *)check.tables[t].entries + (size_t)i * check.tables[t].entry_size;
            check.section = check.mod + check.tables[t].record_at;
            if (check.mod[0] == 0)
                continue;
            check_record(&check, check.tables[t].type, check.section);
            for (k = 0; k < MOD_COUNT(kinds); k++)
                if (table_of(&check, kinds[k]) == &check.tables[t])
                    check_flashes(&check, states_of(kinds[k], check.section));
            if (check.tables[t].type == &mod_type_light)
                check_light(&check, &((const LightRecord *)(const void *)check.section)->light);
            if (check.tables[t].type == &mod_type_shop)
                check_shop(&check, (const ShopRecord *)(const void *)check.section);
            if (check.tables[t].type == &mod_type_action)
                check_chain(&check, &check.tables[t], i);
        }
    for (t = 0; t < TYPES_MAX; t++) {
        free(check.tables[t].entries);
        free(check.tables[t].issues);
    }
}
