/* The table of the keys of a mod (src/common/mod_keys.c) and the reader that goes through it (mod_records.c): the units, the limits of
 * each numeric row, the rules that each row must keep, the names, the keys of the server and the messages about a type. */
#include <stdio.h>
#include <string.h>

#include "input_records.h"
#include "action_records.h"
#include "bullet_records.h"
#include "combat_records.h"
#include "sky_records.h"
#include "effect_records.h"
#include "item_records.h"
#include "map_records.h"
#include "shop_records.h"
#include "sound_records.h"
#include "status_records.h"
#include "mission_records.h"
#include "team_records.h"
#include "ui_records.h"
#include "vehicle_records.h"

static int failures, checks;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

/* A check of one key of one type. The name of the check says both. */
static void check_key(const char *what, const ModType *type, const ModKey *key, int ok)
{
    char name[160];

    snprintf(name, sizeof name, "%s: %s of type %s", what, key->name, type->name);
    check(name, ok);
}

/* Room for the record of each type, with the alignment of its fields. */
static union {
    double align;
    char bytes[65536];
} record;

static const ModKey *find_key(const char *type_name, const char *name, size_t *base)
{
    const ModType *type = mod_type_find(type_name);
    char part[MOD_NAME_SIZE];
    const int number = type != NULL ? mod_key_find(type, name, part, sizeof part) : -1;

    return number >= 0 ? mod_key_at(type, number, base) : NULL;
}

/* Read a value into the empty record. Return 1 when the key takes it. */
static int take(const ModKey *key, size_t base, const char *value)
{
    char why[MESSAGE_SIZE];

    memset(&record, 0, sizeof record);
    return mod_key_read(key, record.bytes + base, key->name, key->list != NULL ? "part" : "", value, why, sizeof why);
}

static int whole_value(const char *type, const char *name, const char *value)
{
    size_t base = 0;
    const ModKey *key = find_key(type, name, &base);

    return key != NULL && take(key, base, value) ? *(int *)(record.bytes + base + key->offset) : -999;
}

static float number_value(const char *type, const char *name, const char *value)
{
    size_t base = 0;
    const ModKey *key = find_key(type, name, &base);

    return key != NULL && take(key, base, value) ? *(float *)(record.bytes + base + key->offset) : -999.0f;
}

static int near_to(float a, double b)
{
    return a - b < 0.00001 && b - a < 0.00001;
}

static void test_units(void)
{
    float v[3];

    check("10s is 600 ticks", whole_value("status", "duration", "10s") == 600);
    check("350ms is 21 ticks", whole_value("status", "duration", "350ms") == 21);
    check("a time with no unit is in ticks", whole_value("status", "duration", "6") == 6);
    check("1min is 3600 ticks", whole_value("status", "duration", "1min") == 3600);
    check("3d is 15552000 ticks", whole_value("status", "duration", "3d") == 15552000);
    check("365d is the longest status", whole_value("status", "duration", "365d") == STATUS_TIME_MAX && whole_value("status", "duration", "366d") != 366 * MOD_TICKS_DAY);
    check("6000m/s is 100 meters a tick", near_to(number_value("item", "gun.bullet_speed", "6000m/s"), 100.0));
    check("90km/h", near_to(number_value("item", "gun.bullet_speed", "90km/h"), 90.0 / 216.0));
    check("30cm is 0.3 meters", near_to(number_value("effect", "soft_edge", "30cm"), 0.3));
    check("9g is 0.009 kg", near_to(number_value("item", "mass", "9g"), 0.009));
    check("a plain number is in the unit of the game", near_to(number_value("item", "mass", "2.5"), 2.5) &&
                                                           near_to(number_value("item", "gun.bullet_speed", "10"), 10.0));
    check("three numbers can have units", mod_read_vec3("30cm, 1m, 2", MOD_UNIT_LENGTH, 0, 4, v) && near_to(v[0], 0.3) && near_to(v[1], 1.0) &&
                                              near_to(v[2], 2.0));
    check("a number with no unit takes none", number_value("vehicle", "drive.power", "1m") == -999.0f);
    check("a unit of another kind is refused", number_value("item", "mass", "1s") == -999.0f && whole_value("status", "duration", "1m") == -999);
}

static void test_ranges(void)
{
    ModRange range;
    ModCurve curve;
    float color[4];

    check("one number is a range of one value", mod_read_range("2", MOD_UNIT_NONE, 0, 4, &range) && near_to(range.low, 2.0) && near_to(range.high, 2.0));
    check("a range has units", mod_read_range("300ms..0.6s", MOD_UNIT_TIME, 1, 100, &range) && near_to(range.low, 18.0) && near_to(range.high, 36.0));
    check("a range with spaces and no zero", mod_read_range(" .5 .. 1.5 ", MOD_UNIT_NONE, 0, 4, &range) && near_to(range.low, 0.5) && near_to(range.high, 1.5));
    check("a range can go below 0", mod_read_range("-90deg..90deg", MOD_UNIT_ANGLE, -360, 360, &range) && near_to(range.low, -90.0));
    check("a wrong range is refused", !mod_read_range("2..1", MOD_UNIT_NONE, 0, 4, &range) && !mod_read_range("1..", MOD_UNIT_NONE, 0, 4, &range) &&
                                          !mod_read_range("..1", MOD_UNIT_NONE, 0, 4, &range) && !mod_read_range("1..5", MOD_UNIT_NONE, 0, 4, &range) &&
                                          !mod_read_range("", MOD_UNIT_NONE, 0, 4, &range) && !mod_read_range("1..2..3", MOD_UNIT_NONE, 0, 4, &range));
    check("a curve has a value for each part of the life", mod_read_curve("0 > 2m..4m > 1", MOD_UNIT_LENGTH, 0, 8, &curve) && curve.count == 3 &&
                                                               near_to(mod_curve_at(&curve, 0.0f, 0.5f), 0.0) && near_to(mod_curve_at(&curve, 0.25f, 0.5f), 1.5) &&
                                                               near_to(mod_curve_at(&curve, 0.5f, 1.0f), 4.0) && near_to(mod_curve_at(&curve, 1.0f, 0.5f), 1.0) &&
                                                               near_to(mod_curve_at(&curve, 9.0f, 0.5f), 1.0));
    check("a curve with one value stays", mod_read_curve("3", MOD_UNIT_LENGTH, 0, 8, &curve) && near_to(mod_curve_at(&curve, 0.7f, 0.0f), 3.0));
    check("a curve has a limit", mod_read_curve("1>1>1>1>1>1>1>1", MOD_UNIT_NONE, 0, 8, &curve) && !mod_read_curve("1>1>1>1>1>1>1>1>1", MOD_UNIT_NONE, 0, 8, &curve));
    check("a wrong curve is refused", !mod_read_curve("1 >", MOD_UNIT_NONE, 0, 8, &curve) && !mod_read_curve("> 1", MOD_UNIT_NONE, 0, 8, &curve) &&
                                          !mod_read_curve("1 > 9", MOD_UNIT_NONE, 0, 8, &curve));
    check("a color as a web page writes it", mod_read_color("#ff8000", 3, color) && near_to(color[0], 1.0) && near_to(color[1], 128.0 / 255.0) && near_to(color[2], 0.0));
    check("a color as numbers", mod_read_color("1, 0.5, 0", 3, color) && near_to(color[1], 0.5) && mod_read_color("#FF800080", 4, color) && near_to(color[3], 128.0 / 255.0));
    check("a wrong color is refused", !mod_read_color("#ff80", 3, color) && !mod_read_color("#ff800g", 3, color) && !mod_read_color("1, 0.5", 3, color) &&
                                          !mod_read_color("1, 0.5, 0, 1", 3, color) && !mod_read_color("2, 0, 0", 3, color) && !mod_read_color("#FF8000", 4, color));
}

static void test_weights(void)
{
    char name[32] = "spark*3";

    check("a name with a weight", mod_name_weight(name) == 3 && strcmp(name, "spark") == 0);
    check("a name with no weight", mod_name_weight(name) == 1);
    strcpy(name, "a*0");
    check("a weight of 0 is refused", mod_name_weight(name) == 0);
    strcpy(name, "a*2b");
    check("a wrong weight is refused", mod_name_weight(name) == 0);
    strcpy(name, "a*99999");
    check("a weight has a limit", mod_name_weight(name) == 0);
}

/* Each numeric row takes its two limits as a mod writes them, and refuses a value past them. */
static void test_limits(void)
{
    int t, k, rows = 0;

    for (t = 0; t < mod_type_count(); t++) {
        const ModType *type = mod_type_at(t);

        for (k = 0; k < mod_key_count(type); k++) {
            size_t base = 0;
            const ModKey *key = mod_key_at(type, k, &base);
            const int whole = key->kind == MOD_KEY_WHOLE || key->kind == MOD_KEY_TIME || key->unit == MOD_UNIT_TIME;
            const double step = whole ? 1.0 : (key->max - key->min) * 0.001;
            char low[32], high[32], under[32], over[32];

            if (key->kind != MOD_KEY_NUMBER && key->kind != MOD_KEY_RANGE && key->kind != MOD_KEY_CURVE && !whole)
                continue;
            rows++;
            mod_key_limit(key, key->min, low, sizeof low);
            mod_key_limit(key, key->max, high, sizeof high);
            /* A number with no unit is in the unit of the game. */
            snprintf(under, sizeof under, "%.10g", key->min - step);
            snprintf(over, sizeof over, "%.10g", key->max + step);
            check_key("the low limit is good", type, key, take(key, base, low));
            check_key("the high limit is good", type, key, take(key, base, high));
            check_key("a value under the limit is refused", type, key, !take(key, base, under));
            check_key("a value over the limit is refused", type, key, !take(key, base, over));
        }
    }
    check("the registry has numeric rows", rows > 20);
}

static void test_rows(void)
{
    int t, k, i;

    for (t = 0; t < mod_type_count(); t++) {
        const ModType *type = mod_type_at(t);

        check("a type has a name, a help text and a room for its keys",
              type->name != NULL && type->help != NULL && type->help[0] != 0 && mod_key_count(type) <= MOD_KEYS_MAX &&
                  type->record_size <= sizeof record && mod_type_find(type->name) == type);
        for (k = 0; k < mod_key_count(type); k++) {
            size_t base = 0;
            const ModKey *key = mod_key_at(type, k, &base);

            check_key("a key has a help text", type, key, key->help != NULL && key->help[0] != 0);
            for (i = 0; i < k; i++)
                check_key("no name comes twice", type, key, !mod_name_equal(mod_key_at(type, i, NULL)->name, key->name));
            if (key->standard != NULL)
                check_key("the standard text is good", type, key, take(key, base, key->standard));
            if (key->kind == MOD_KEY_BOOL)
                check_key("yes and no, not 0 and 1", type, key,
                          take(key, base, "true") && take(key, base, "False") && !take(key, base, "yes") && !take(key, base, "0") && !take(key, base, "1"));
        }
    }
}

static void test_base_names(void)
{
    const ModKey *base = find_key("vehicle", "parent", NULL);
    int i, t, same = 1, good = 1;

    check("the vehicle has the key parent", base != NULL && base->words != NULL);
    for (i = 0; base != NULL && i < mod_game_count(MOD_TARGET_VEHICLE); i++) {
        char name[MOD_REF_SIZE];

        snprintf(name, sizeof name, "overrosa:%s", mod_game_name(MOD_TARGET_VEHICLE, i));
        same &= base->words[i] != NULL && strcmp(base->words[i], name) == 0;
    }
    check("the words of parent are the base vehicles in order", same && base != NULL && base->words[i] == NULL && i == VEHICLE_BASES);
    check("the places of the special bases", mod_game_find(MOD_TARGET_VEHICLE, "custom") == VEHICLE_BASE_CUSTOM &&
                                                 mod_game_find(MOD_TARGET_VEHICLE, "trailer") == VEHICLE_BASE_TRAILER &&
                                                 mod_game_find(MOD_TARGET_VEHICLE, "truck") == VEHICLE_BASE_TRUCK);
    for (t = 0; t < MOD_TARGET_COUNT; t++)
        for (i = 0; i < mod_game_count((ModTarget)t); i++) {
            char name[MOD_REF_SIZE];

            snprintf(name, sizeof name, "overrosa:%s", mod_game_name((ModTarget)t, i));
            good &= mod_ref_ok(name) && mod_game_find((ModTarget)t, mod_game_name((ModTarget)t, i)) == i;
        }
    check("each base name is a good name and has its number", good);
    good = mod_game_count(MOD_TARGET_MODEL) == mod_game_count(MOD_TARGET_ITEM) + 2;
    for (i = 0; good && i < mod_game_count(MOD_TARGET_ITEM); i++)
        good &= strcmp(mod_game_name(MOD_TARGET_MODEL, i + 2), mod_game_name(MOD_TARGET_ITEM, i)) == 0;
    check("each item has a model with its name", good);
    check("the first item and bullet", mod_game_find(MOD_TARGET_ITEM, "AK47") == 0 && mod_game_find(MOD_TARGET_BULLET, "ak47_bullet") == 0);
    check("a number with no name", mod_game_name(MOD_TARGET_ITEM, -1) == NULL &&
                                       mod_game_name(MOD_TARGET_ITEM, mod_game_count(MOD_TARGET_ITEM)) == NULL);
    check("a name that the game does not have", mod_game_find(MOD_TARGET_ITEM, "laser") == -1);
}

static void test_names(void)
{
    char mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE], one[8];
    const char *at;

    check("a name is of the same mod", mod_ref_split("ak", "guns", mod, name, sizeof mod) && !strcmp(mod, "guns") && !strcmp(name, "ak"));
    check("a name can say its mod", mod_ref_split("other:ak", "guns", mod, name, sizeof mod) && !strcmp(mod, "other") && !strcmp(name, "ak"));
    check("a name of the game", mod_ref_split("overrosa:ak47", "guns", mod, name, sizeof mod) && !strcmp(mod, MOD_GAME) && !strcmp(name, "ak47"));
    check("a part that is too long is refused", !mod_ref_split("abcdefgh", "g", mod, name, 4) && !mod_ref_split("abcdefgh:a", "g", mod, name, 4));
    check("none is a good name", mod_ref_ok(MOD_NONE));
    check("two colons are not a name", !mod_ref_ok("a:b:c") && !mod_ref_ok("a b") && !mod_ref_ok("../a") && !mod_ref_ok(""));
    at = " a , b,,c";
    check("the list: the first name", mod_list_next(&at, one, sizeof one) && !strcmp(one, "a"));
    check("the list: the second name", mod_list_next(&at, one, sizeof one) && !strcmp(one, "b"));
    check("the list: an empty name", mod_list_next(&at, one, sizeof one) && one[0] == 0);
    check("the list: the last name and the end", mod_list_next(&at, one, sizeof one) && !strcmp(one, "c") && !mod_list_next(&at, one, sizeof one));
    at = "abcdefghij,k";
    check("the list: a name with no room is empty", mod_list_next(&at, one, sizeof one) && one[0] == 0 && mod_list_next(&at, one, sizeof one) &&
                                                        !strcmp(one, "k"));
    at = NULL;
    check("the list: no text", !mod_list_next(&at, one, sizeof one));
}

static ModIssue issues[4];

static int read_type(const ModType *type, void *out, const char *text, ModParse *parse)
{
    memset(parse, 0, sizeof *parse);
    parse->records = out;
    parse->max = 2;
    parse->issues = issues;
    parse->max_issues = 4;
    return mod_records_parse(type, parse, text, strlen(text));
}

static void test_none(void)
{
    static ItemRecord items[2];
    static EffectRecord effects[2];
    ModParse parse;

    check("gun.bullet=none is not a gun",
          read_type(&mod_type_item, items, "[a]\ntype=item\nmass=1\nsize=1,1,1\ngun.bullet=none\n", &parse) == 1 && items[0].gun.bullet[0] == 0);
    check("a list of none is empty",
          read_type(&mod_type_item, items, "[a]\ntype=item\nmass=1\nsize=1,1,1\nfits_in=none\nshop=none\n", &parse) == 1 &&
              items[0].fits_in[0] == 0 && items[0].sale.shop[0] == 0);
    check("an event can show none",
          read_type(&mod_type_item, items, "[a]\ntype=item\nmass=1\nsize=1,1,1\nfire_effect=none\n", &parse) == 1 &&
              !strcmp(entity_look_event(&items[0].look, "fire"), MOD_NONE));
    check("an effect with no sub effect needs another part",
          read_type(&mod_type_effect, effects, "[a]\ntype=effect\nsub_effects=none\n", &parse) == 0 && parse.issue_count == 1);
}

static const char *fake_key(void *user, const char *ref)
{
    (void)user;
    return !strcmp(ref, "demo:siren") ? "H" : "Not Bound";
}

static void test_inputs(void)
{
    static InputRecord inputs[2];
    ModParse parse;
    char text[64], name[MOD_REF_SIZE];
    const char *at = "Press {input.siren} or {input.} or {input.b:horn} {input.open";
    int code, same = 1;

    for (code = 0; code < 1100; code++)
        if (key_code_valid(code)) {
            key_code_name(code, text, sizeof text);
            same &= key_code_read(text) == code;
        }
    check("each key has one name", same);
    check("the names of keys", key_code_read("h") == 11 && key_code_read("page up") == 75 && key_code_read("Mouse 4") == KEY_CODE_MOUSE + 3 && key_code_read("1") == 30);
    check("a key with a fixed use, and no key", !key_code_valid(41) && !key_code_valid(58) && key_code_read("F1") == KEY_CODE_NONE && key_code_read("Escape") == KEY_CODE_NONE &&
                                                    key_code_read("") == KEY_CODE_NONE);
    check("an input", read_type(&mod_type_input, inputs, "[siren]\ntype=input\nkey=H\ncondition=driver\npress_action=go\n", &parse) == 1 && inputs[0].key == 11 &&
                          !strcmp(inputs[0].title, "siren"));
    check("an input with no key", read_type(&mod_type_input, inputs, "[a]\ntype=input\ntitle=Open\n", &parse) == 1 && inputs[0].key == KEY_CODE_NONE && !strcmp(inputs[0].title, "Open"));
    check("a wrong key", read_type(&mod_type_input, inputs, "[a]\ntype=input\nkey=F1\n", &parse) == 0 && parse.issue_count == 1);

    check("the marks of a text", input_mark_next(&at, name, sizeof name) && !strcmp(name, "siren") && input_mark_next(&at, name, sizeof name) && !strcmp(name, "b:horn") &&
                                     !input_mark_next(&at, name, sizeof name));
    check("a mark gets its mod", input_marks_add_mod("Press {input.siren} or {input.b:horn}!", "demo", text, sizeof text) &&
                                     !strcmp(text, "Press {input.demo:siren} or {input.b:horn}!"));
    check("a mark with no room", !input_marks_add_mod("Press {input.siren}", "demo", text, 20));
    input_marks_fill(text, sizeof text, "Press {input.demo:siren} or {input.b:horn}!", fake_key, NULL);
    check("the text of the player", !strcmp(text, "Press H or Not Bound!"));
    input_marks_fill(text, 9, "Press {input.b:horn}", fake_key, NULL);
    check("a text that is too long is cut", !strcmp(text, "Press No"));
}

static const char server_text[] =
    "; price= in a comment stays\n"
    "[car]\n"
    "type=vehicle\n"
    "parent=overrosa:town\n"
    "  price = 100\n"
    "mass=700\n"
    "Shop=overrosa:cars\n"
    "traffic=5\n"
    "drive.power=1.5\n"
    "[thing]\n"
    "type=item\n"
    "mass=1\n"
    "size=1,1,1\n"
    "price=5\n"
    "shop=overrosa:guns\n"
    "title=price\n";

static void test_server_keys(void)
{
    static VehicleRecord cars[2];
    ModParse parse;
    /* What goes into a container is a rule of the server. A client only draws the container and its lid. */
    static const char *const names[] = {"traffic", "<event>_action", "keep_when_empty", "slot_size", "container.accepts", "container.rejects",
                                        "container.condition", "container.max_mass", "container.max_item_length", "container.nesting", "container.locked",
                                        "health", "door.hinge_axis", "door.max_angle", "door.direction", "door.speed", "door.spring",
                                        "door.close_delay", "door.locked", "duration", "stacking", "max_duration", "tick_delay", "walk_scale",
                                        "location", "position", "heading", "triggered_by", "status", "allow_weapons", "enter_action", "leave_action", "enter_effect", "leave_effect",
                                        "weight", "player_start", "entity", "respawn_time", "max_count", "delivery_spawn", "restock_time", "buy_limit", "buy_limit_time", "open_hours", "condition", "buy_action", "buy_effect", "sell_action", "sell_effect", "run_scale", "jump_scale", "keep_on_death", "keep_on_round_end", "keep_on_disconnect"};
    int t, k, i, only = 1, number = 0;

    for (t = 0; t < mod_type_count(); t++)
        for (k = 0; k < mod_key_count(mod_type_at(t)); k++) {
            const ModKey *key = mod_key_at(mod_type_at(t), k, NULL);

            /* mod_records.c reads the line "number" of the records file before the keys. */
            number |= !strcmp(key->name, "number");
            for (i = 0; i < (int)(sizeof names / sizeof names[0]) && strcmp(key->name, names[i]) != 0; i++)
                continue;
            /* The damage is a rule of the server in a status, and a client reads them in a bullet. */
            if (mod_type_at(t) == &mod_type_status && !strncmp(key->name, "damage_scale", 12)) {
                only &= (key->flags & MOD_KEY_SERVER) != 0;
                continue;
            }
            /* A client gets no record of the things of a map, and only the place, the building and the sounds of a location. */
            if (mod_type_at(t)->server_only)
                continue;
            if (mod_type_at(t) == &mod_type_location) {
                only &= ((key->flags & MOD_KEY_SERVER) == 0) == (!strcmp(key->name, "location") || !strcmp(key->name, "position") || !strcmp(key->name, "heading") ||
                                                                 !strcmp(key->name, "building") || !strcmp(key->name, "size") || !strcmp(key->name, "radius") ||
                                                                 !strcmp(key->name, "loop.<state>"));
                continue;
            }
            if (mod_type_at(t) == &mod_type_team) {
                only &= ((key->flags & MOD_KEY_SERVER) != 0) == (!strcmp(key->name, "join_location") || !strcmp(key->name, "vehicle_spawn") || !strcmp(key->name, "player_spawn") ||
                                                                 !strcmp(key->name, "join_rule") || !strcmp(key->name, "max_players") || strstr(key->name, "_message") != NULL);
                continue;
            }
            /* A client gets what the text of a mission needs. */
            if (mod_type_at(t) == &mod_type_mission) {
                only &= ((key->flags & MOD_KEY_SERVER) != 0) ==
                        (strstr(key->name, "_message") != NULL || strstr(key->name, "_action") != NULL || strstr(key->name, "_effect") != NULL || !strcmp(key->name, "guard_count") ||
                         !strcmp(key->name, "teams") || strstr(key->name, "_teams") != NULL || !strcmp(key->name, "reward") || !strcmp(key->name, "reward_split") ||
                         !strcmp(key->name, "weight") || !strcmp(key->name, "time_limit") || !strcmp(key->name, "condition") || !strcmp(key->name, "fail_condition") ||
                         !strcmp(key->name, "repeat") || !strcmp(key->name, "cooldown"));
                continue;
            }
            /* A client draws the whole effect and the whole light, and plays the whole sound. A server only names them. */
            if (mod_type_at(t) == &mod_type_effect || mod_type_at(t) == &mod_type_light || mod_type_at(t) == &mod_type_sound || mod_type_at(t) == &mod_type_ui || mod_type_at(t) == &mod_type_combat ||
                mod_type_at(t) == &mod_type_sky) {
                only &= (key->flags & MOD_KEY_SERVER) == 0;
                continue;
            }
            if (mod_type_at(t) == &mod_type_input) {
                only &= ((key->flags & MOD_KEY_SERVER) == 0) == (!strcmp(key->name, "title") || !strcmp(key->name, "key"));
                continue;
            }
            /* A client gets the title and the price of an action. */
            if (mod_type_at(t) == &mod_type_action) {
                only &= ((key->flags & MOD_KEY_SERVER) == 0) == (!strcmp(key->name, "title") || !strcmp(key->name, "price"));
                continue;
            }
            only &= ((key->flags & MOD_KEY_SERVER) != 0) == (i < (int)(sizeof names / sizeof names[0]));
        }
    check("the keys of the server are the ones of the list", only);
    check("no type has a key with the name number", !number);
    check("the server reads its keys", read_type(&mod_type_vehicle, cars, server_text, &parse) == 1 && cars[0].sale.price == 100 &&
                                           !strcmp(cars[0].sale.shop, "overrosa:cars") && cars[0].traffic == 5);
}

/* The sky of a section with these lines, or the one of the game for no text. */
static SkyRecord sky_of(const char *lines)
{
    SkyRecord sky;
    char text[512];

    snprintf(text, sizeof text, "format=1\n\n[demo.sky:night]\ntype=sky\nnumber=0\n%s", lines != NULL ? lines : "");
    sky_rules_build(&sky, lines != NULL ? text : "", lines != NULL ? strlen(text) : 0);
    return sky;
}

static int is_close(double value, double wanted, double error)
{
    return fabs(value - wanted) <= error;
}

static void test_sky(void)
{
    static const struct {
        const char *line, *issue;
    } wrong[] = {
        {"date=1985-02-29", "no such day: \"1985-02-29\""},
        {"date=1985-13-01", "expected a date such as 1985-07-04, or today"},
        {"date=4/7/1985", "expected a date such as 1985-07-04, or today"},
        {"date=1700-01-01", "year 1700 out of range, expected 1800 to 2050"},
        {"moon_phase=1.5", "expected a number from 0 to 1, or auto"},
        {"light_pollution=city", "expected a number from 0 to 1, or auto"},
        {"latitude=91", "latitude"},
    };
    const double degree = 3.14159265358979 / 180.0;
    static SkyRecord records[2];
    SkyRecord sky = sky_of(NULL), same = sky_of("");
    ModParse parse;
    double longitude, up;
    size_t i;

    check("with no record the sky is the one of the game",
          sky.night_brightness == 1 && sky.star_brightness == 1 && sky.moon_brightness == 1 && sky.light_pollution == SKY_AUTO && sky.moon_phase == SKY_AUTO &&
              sky.date == SKY_TODAY && !sky.has_place && sky_time(&sky, 5.0) == 5.0 && sky_sun_up(&sky, 1.0, 0.0) == cos(1.0));
    check("a record with no key is the same sky", !memcmp((char *)&sky + sizeof sky.name, (char *)&same + sizeof same.name, sizeof sky - sizeof sky.name));

    sky = sky_of("date=1985-07-04\nlatitude=37\nlongitude=-116\nnorth_offset=90\nmoon_phase=0.5\n");
    check("the keys of a place", sky.date == 5663 && sky.latitude == 37 && sky.longitude == -116 && sky.north_offset == 90 && sky.moon_phase == 0.5f && sky.has_place);
    check("a date is noon at its place", is_close(sky_time(&sky, 0.0), 489326400.0 + 116.0 / 15.0 * 3600.0, 1.0));
    check("only the north changes no day", !sky_of("north_offset=90\n").has_place && sky_of("latitude=0\n").has_place);
    check("the first and the last day", sky_of("date=1800-01-01\n").date == -62091 && sky_of("date=2000-02-29\n").date == 11016);

    sky_sun_place(1782030300.0, &longitude, &up); /* 2026-06-21 08:25 UTC */
    check("the sun of June", is_close(longitude, 90.0, 0.05) && is_close(up, 23.44, 0.02));
    sky_sun_place(1774017960.0, &longitude, &up); /* 2026-03-20 14:46 UTC */
    check("the sun of March", is_close(up, 0.0, 0.05));

    sky = sky_of("date=2026-06-21\nlatitude=37\n");
    check("a long day in June", is_close(sky_sun_up(&sky, 109.07 * degree, 0.0), 0.0, 0.001) && is_close(sky_sun_up(&sky, 0.0, 0.0), cos((37.0 - 23.44) * degree), 0.001));
    sky = sky_of("date=2026-12-21\nlatitude=37\n");
    check("a short day in December", is_close(sky_sun_up(&sky, 70.93 * degree, 0.0), 0.0, 0.001));
    sky = sky_of("date=2026-06-21\nlatitude=80\n");
    check("no night near the pole", sky_sun_up(&sky, 180.0 * degree, 0.0) > 0.2);

    for (i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        char text[128];

        snprintf(text, sizeof text, "[night]\ntype=sky\n%s\n", wrong[i].line);
        check(wrong[i].line, read_type(&mod_type_sky, records, text, &parse) == 0 && parse.issue_count == 1 && strstr(parse.issues[0].text, wrong[i].issue) != NULL);
    }
}

static void test_bullet(void)
{
    static BulletRecord bullets[2];
    ModParse parse;

    check("a caliber of 8cm is past the limit",
          read_type(&mod_type_bullet, bullets, "[round]\ntype=bullet\nmass=9g\ndrag=0.004\ncaliber=8cm\nlength=3cm\n", &parse) == 0 &&
              parse.issue_count == 1);
    check("a bullet with its units",
          read_type(&mod_type_bullet, bullets, "[round]\ntype=bullet\nmass=9g\ndrag=0.004\ncaliber=0.8cm\nlength=3cm\n", &parse) == 1 &&
              !strcmp(bullets[0].name, "round") && near_to(bullets[0].mass, 0.009) && near_to(bullets[0].drag, 0.004) &&
              near_to(bullets[0].caliber, 0.008) && near_to(bullets[0].length, 0.03));
    check("an unknown key gives the closest one",
          read_type(&mod_type_bullet, bullets, "[r]\ntype=bullet\ncalibr=1\n", &parse) == 0 && parse.issue_count == 1 &&
              !strcmp(issues[0].text, "unknown key \"calibr\", did you mean \"caliber\"?"));
}

static void test_type_key(void)
{
    static ItemRecord items[2];
    ModParse parse;

    check("a section with no type", read_type(&mod_type_item, items, "[a]\nmass=1\n", &parse) == 0 && parse.issue_count == 1 &&
                                        !strcmp(issues[0].text, "missing key \"type\""));
    check("a type that is not known",
          read_type(&mod_type_item, items, "[a]\ntype=ship\n", &parse) == 0 && parse.issue_count == 1 &&
              !strcmp(issues[0].text, "type: invalid value \"ship\", expected item, vehicle, prop, body, bullet, effect, action, status, shop, location, spawn_point, placement, light, team, mission, sound, ui, combat, input or sky"));
    check("a type that comes twice", read_type(&mod_type_item, items, "[a]\ntype=item\ntype=item\n", &parse) == 0 && parse.issue_count == 1 &&
                                         !strcmp(issues[0].text, "duplicate key \"type\""));
    check("no type of that name", mod_type_find("ship") == NULL && mod_type_at(-1) == NULL && mod_type_at(mod_type_count()) == NULL);
}

/* Two families can end in the same way. */
static void test_families(void)
{
    static const struct {
        const char *name, *family, *part;
    } rows[] = {
        {"fire_effect", "<event>_effect", "fire"},
        {"attachment.fire_effect", "attachment.<event>_effect", "fire"},
        {"attachment.gun.recoil*", "attachment.gun.<key>", "recoil*"},
        {"attachment.point.muzzle", "attachment.point.<name>", "muzzle"},
        {"mount.sight", "mount.<name>", "sight"},
        {"mount.sight.accepts", "mount.<name>.accepts", "sight"},
    };
    const ModType *type = mod_type_find("item");
    size_t i;

    for (i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        char part[MOD_NAME_SIZE];
        const int number = mod_key_find(type, rows[i].name, part, sizeof part);

        check(rows[i].name, number >= 0 && strcmp(mod_key_at(type, number, NULL)->name, rows[i].family) == 0 && strcmp(part, rows[i].part) == 0);
    }
}

/* unsafe_limits may open only a number, and never the limit of a list, a count of things or a text. */
static void test_open_limits(void)
{
    int t, k, numbers = 1, opened = 0, kept = 1;

    for (t = 0; t < mod_type_count(); t++)
        for (k = 0; k < mod_key_count(mod_type_at(t)); k++) {
            const ModKey *key = mod_key_at(mod_type_at(t), k, NULL);
            ModKey room;
            const ModKey *open = mod_key_open(key, &room);

            if (open == key)
                continue;
            /* A change opens the row of the key that it changes. */
            if (key->kind == MOD_KEY_CHANGE) {
                numbers &= (open->flags & MOD_KEY_OPEN) != 0;
                continue;
            }
            opened++;
            numbers &= key->kind == MOD_KEY_NUMBER || key->kind == MOD_KEY_WHOLE;
            kept &= strstr(key->name, "count") == NULL && strstr(key->name, "pellets") == NULL && open->max == MOD_NUMBER_MAX &&
                    (key->min >= 0.0 ? open->min == key->min : open->min == -MOD_NUMBER_MAX);
        }
    check("the keys with open limits are numbers", numbers && opened > 20);
    check("a count and a lowest value of 0 or more stay", kept);
}

int main(void)
{
    test_units();
    test_ranges();
    test_weights();
    test_limits();
    test_rows();
    test_base_names();
    test_names();
    test_none();
    test_inputs();
    test_server_keys();
    test_sky();
    test_bullet();
    test_type_key();
    test_open_limits();
    test_families();
    printf("mod keys: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
