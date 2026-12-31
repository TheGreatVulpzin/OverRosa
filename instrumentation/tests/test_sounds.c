/* Test of the sound records, of the values that follow another value, of the records of the interface, of the rules that say which sound plays
 * (sound_mods.c), and of the sounds that go on (sound_loops.c). It needs no game file, no window and no OpenAL: the sources here are only numbers. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "actions.h"
#include "audio/sound.h"
#include "audio/sound_create.h"
#include "audio/sound_log.h"
#include "audio/sound_loops.h"
#include "audio/sound_mods.h"
#include "audio/wav.h"
#include "client.h"
#include "effect_mods.h"
#include "item_containers.h"
#include "item_mods.h"
#include "map_places.h"
#include "mod_files.h"
#include "prop_mods.h"
#include "props.h"
#include "records_help.h"
#include "render/effect_parts.h"
#include "render/status_view.h"
#include "setup/registry_reload.h"
#include "sr_runtime.h"
#include "statuses.h"
#include "vectors.h"
#include "vehicle_mods.h"
#include "ui_records.h"

static int failures, checks;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

/* ---- the game around sound_mods.c ---- */

int cl_data_audio_enabled = 1, cl_data_audio_source_limit = 6, cl_data_audio_sound_count;
AudioSound cl_data_audio_sounds[256];
AudioCamera cl_data_audio_camera;
Player sr_data_player[256];
static EffectCatalog effects;
static float chance;
static int condition_now, last_file;
static unsigned last_copy;
static float last_gain, last_pitch, last_seconds;
static int last_looping;
static unsigned source_count;

const EffectCatalog *effect_mods_catalog(void) { return &effects; }
float effect_chance(void) { return chance; }
int registry_number_loaded(int kind, int number) { return kind >= 0 && number >= 100; }
void sound_log_place(unsigned source, const vec3 *position) { (void)source, (void)position; }
void __cdecl alSourcefv(unsigned source, int what, float *values) { (void)source, (void)what, (void)values; }
float wav_seconds(int sound) { return sound == 101 ? 2.0f : 0.0f; }
void sound_log_change(unsigned source, float gain, float pitch) { (void)source, (void)gain, (void)pitch; }
void __cdecl alGenBuffers(int count, unsigned *out) { *out = 900u + (unsigned)count; }
void __cdecl alSourcef(unsigned source, int what, float value) { (void)source, (void)what, (void)value; }

/* The files f1, f2, f3 have the numbers 101, 102, 103. */
int mod_file_number(int kind, const char *mod, const char *name)
{
    (void)kind, (void)mod;
    return name[0] == 'f' ? 100 + name[1] - '0' : -1;
}

float __cdecl vectordistance(const vec3 *a, const vec3 *b)
{
    const float x = a->x - b->x, y = a->y - b->y, z = a->z - b->z;

    return sqrtf(x * x + y * y + z * z);
}

int wav_load_louder(int sound, float loud, unsigned buffer)
{
    return sound > 0 && loud > 1.0f && buffer != 0;
}

int actions_condition_true(const Condition *condition, int human, int self, int other)
{
    (void)condition, (void)human, (void)self, (void)other;
    return condition_now;
}

void deletesound(int index)
{
    cl_data_audio_sounds[index] = cl_data_audio_sounds[--cl_data_audio_sound_count];
}

int createsound_mod(int buffer, unsigned copy, const vec3 *position, float gain, float pitch, int looping, float seconds)
{
    AudioSound *sound = &cl_data_audio_sounds[cl_data_audio_sound_count];

    memset(sound, 0, sizeof *sound);
    sound->buffer = last_file = buffer;
    sound->object = -1;
    last_copy = copy;
    last_gain = gain;
    last_pitch = pitch;
    last_looping = looping;
    last_seconds = seconds;
    sound->source = ++source_count;
    (void)position;
    return cl_data_audio_sound_count++;
}

/* ---- the game around sound_loops.c ---- */

Object sr_data_object[SR_OBJECT_CAPACITY];
Item sr_data_item[SR_ITEM_CAPACITY];
Human sr_data_human[SR_HUMAN_CAPACITY];
SrSectorStore sr_data_area_sector;
GameClient sr_data_game = {.running = 1};
static VehicleCatalogEntry car;
static ItemCatalogEntry radio;
static StatusCatalogEntry drunk;
static PropCatalog props;
static LocationRecord bar;
static MapPlace bar_place;
static int own_status, box_open;

const VehicleCatalogEntry *vehicle_mods_entry(int type) { return type == 1 ? &car : NULL; }
const ItemCatalogEntry *item_mods_entry(int type) { return type == 5 ? &radio : NULL; }
const PropCatalog *prop_mods_catalog(void) { return &props; }
const StatusCatalogEntry *status_entry(int number) { return number == 3 ? &drunk : NULL; }
const LocationRecord *map_location(int number, const char **mod) { *mod = "one"; return number == 1 ? &bar : NULL; }
int map_location_end(void) { return 2; }
unsigned map_places_version(void) { return 1; }
int map_places_of_location(MapPlaceList *list, int number) { list->count = 1; list->items = &bar_place; return number; }
void map_places_free(MapPlaceList *list) { list->count = 0; }
int map_place_has(const MapPlace *place, const vec3 *pos) { return vectordistance(&place->pos, pos) <= place->radius; }
int prop_is(int type) { return type >= CONTENT_PROP_TYPES_BASE; }
int prop_is_open(int object) { return object < 0; }
int prop_is_locked(int object) { return object < 0; }
int item_container_is_open(const Item *it) { return it->type == 5 && box_open; }
int item_container_is_locked(int item) { return item < 0; }
int status_view_slot(int slot) { return slot == 7 ? own_status : STATUS_NONE; }
float vehicle_slip(const Object *object) { return object->wheels[0].slip; }
void vehicle_sound_place(const Object *object, int is_engine, vec3 *place) { (void)is_engine; *place = object->pos; }
float vectorlength(const vec3 *v) { return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z); }
void scalevector(vec3 *out, const vec3 *v, float s) { *out = (vec3){v->x * s, v->y * s, v->z * s}; }

/* ---- the records ---- */

#define S "[a]\ntype=sound\n"
#define F S "file=x\n"

static SoundRecord record;

static int read_text(const char *text)
{
    static ModIssue issue;
    ModParse parse = {0};

    parse.records = &record;
    parse.max = 1;
    parse.issues = &issue;
    parse.max_issues = 1;
    return mod_records_parse(&mod_type_sound, &parse, text, strlen(text)) == 1;
}

static int near_to(float a, float b)
{
    return fabsf(a - b) < 0.002f;
}

static void test_records(void)
{
    static const char *const bad[] = {
        S, S "file=a, b,\n", F "volume=5\n", F "volume=-1\n", F "pitch=0.1\n", F "max_instances=0\n", F "max_instances=33\n",
        F "priority=highest\n", F "category=sfx\n", F "positional=yes\n", F "min_distance=20m\nmax_distance=10m\n", F "min_distance=600m\n",
        F "positional=false\nmin_distance=1m\n", F "positional=false\nvolume_by_distance=0m:1, 9m:0\n", F "volume_by_distance=0m:1\nmin_distance=1m\n",
        F "volume_by_distance=0m\n", F "volume_by_distance=0m:1, 0m:2\n", F "volume_by_distance=9m:1, 5m:2\n", F "volume_by_distance=0m:9\n",
        F "volume_by_distance=0:1,1:1,2:1,3:1,4:1,5:1,6:1,7:1,8:1\n", F "volume_by_moon=0:1\n", F "pitch_by_distance=0m:0\n", F "condition=ammo>3\n",
        F "condition=target.health<3\n", F "map.volume=distance\n", F "volume_by_slip=0:1, 2:0\n", F "volume_by_rpm=9000:1\n", F "fade_in=2min\n", F "interval=2h\n",
    };
    SoundRecord usual;
    int i;

    check("a sound needs only its file", read_text(F));
    sound_record_usual(&usual);
    strcpy(usual.name, "a");
    strcpy(usual.file, "x");
    check("the values with no key are the ones of a plain file", usual.volume == record.volume && usual.pitch.low == record.pitch.low && usual.pitch.high == record.pitch.high &&
                                                                     usual.min_distance == record.min_distance && usual.max_distance == record.max_distance &&
                                                                     usual.max_instances == record.max_instances && usual.priority == record.priority &&
                                                                     usual.category == record.category && usual.positional == record.positional && record.speed_of_sound == 0.0f);
    check("every key", read_text(S "file=a, b, c\nvolume=2\npitch=0.9..1.1\nmin_distance=2m\nmax_distance=2000m\nmax_instances=3\npriority=high\ncategory=ambient\n"
                                   "speed_of_sound=343m/s\ncondition=health<20, in_vehicle\npitch_by_distance=0m:1, 1000m:0.5\n") &&
                           strcmp(record.file, "a,b,c") == 0 && record.max_distance == 2000.0f && record.priority == SOUND_HIGH && record.category == SOUND_AMBIENT &&
                           near_to(record.speed_of_sound, 343.0f / 60.0f) && record.pitch_by.by[MOD_INPUT_DISTANCE].count == 2);
    for (i = 0; i < (int)(sizeof bad / sizeof bad[0]); i++)
        if (read_text(bad[i])) {
            check(bad[i], 0);
        } else {
            checks++;
        }
}

static void test_distance(void)
{
    float before, now;
    int i, falls = 1;

    read_text(F);
    check("full up to min_distance", sound_volume_at(&record, 0.0f) == 1.0f && sound_volume_at(&record, 10.0f) == 1.0f);
    check("half for two times the distance", near_to(sound_volume_at(&record, 20.0f), 0.5f));
    check("nothing from max_distance on", sound_volume_at(&record, 512.0f) == 0.0f && sound_volume_at(&record, 9000.0f) == 0.0f && sound_volume_at(&record, NAN) == 0.0f);
    for (i = 10, before = 1.0f; i <= 512; i++, before = now) {
        now = sound_volume_at(&record, (float)i);
        falls = falls && now <= before && before - now < 0.1f;
    }
    check("it falls with no step", falls);
    check("a curve of the author", read_text(F "volume=0.5\nvolume_by_distance=0m:0, 100m:2, 300m:1\n") && record.max_distance == 300.0f);
    check("the pairs with a straight line between them", near_to(sound_volume_at(&record, 0.0f), 0.0f) && near_to(sound_volume_at(&record, 50.0f), 0.5f) &&
                                                             near_to(sound_volume_at(&record, 200.0f), 0.75f) && sound_volume_at(&record, 300.0f) == 0.0f);
    check("after the last pair the value stays", read_text(F "volume_by_distance=0m:1, 10m:0.5\nmax_distance=100m\n") && near_to(sound_volume_at(&record, 60.0f), 0.5f));
    check("a sound of a menu has no distance", read_text(F "positional=false\n") && sound_volume_at(&record, 9000.0f) == 1.0f);
}

/* ---- the catalogs ---- */

static const char *source_text;

static int read_file(void *context, const char *file, char *buffer, size_t size)
{
    (void)context, (void)file;
    if (strlen(source_text) > size)
        return -1;
    memcpy(buffer, source_text, strlen(source_text));
    return (int)strlen(source_text);
}

static const ModBuild *build(const char *text)
{
    static ModSource sources[1] = {{"one", "0"}};

    source_text = text;
    return records_build(sources, 1, read_file, NULL);
}

static void test_catalog(void)
{
    const ModBuild *b = build("[boom]\ntype=sound\nfile=f1\n[pop]\ntype=effect\nsound=boom\n[both]\ntype=effect\nsound=f1\n[both2]\ntype=sound\nfile=f1\n");
    char name[MOD_REF_SIZE];
    int sound, number;

    effect_catalog_build(&effects, b->client.bytes, b->client.length);
    sound = effect_catalog_resolve(&effects, "one", "boom");
    number = effect_catalog_to_wire(&effects, sound);
    check("a sound has the place of an effect", sound == EFFECT_SOUND_FIRST && effect_catalog_resolve(&effects, "two", "one:boom") == sound);
    check("a sound in a packet", number == SOUND_WIRE_MODS && effect_catalog_from_wire(&effects, number) == sound && effect_catalog_from_wire(&effects, number + 5) == EFFECT_NOT_SET);
    check("the name of a sound", effect_catalog_key(&effects, sound, name, sizeof name) && strcmp(name, "one:boom") == 0);
    check("an effect keeps its number", effect_catalog_resolve(&effects, "one", "pop") == 0 && effect_catalog_to_wire(&effects, 0) == EFFECT_WIRE_MODS);
}

static void test_ui(void)
{
    static UiCatalog ui;
    const ModBuild *b = build("[a]\ntype=ui\nclick_effect=x\nhover_effect=y\n[b]\ntype=ui\nclick_effect=z\n");
    const char *mod, *ref;

    check("two records of the interface", ui_catalog_build(&ui, b->client.bytes, b->client.length) == 2);
    check("the last record with the key wins", ui_catalog_event(&ui, UI_CLICK, &mod, &ref) && strcmp(ref, "z") == 0 && strcmp(mod, "one") == 0 &&
                                                   ui_catalog_event(&ui, UI_HOVER, &mod, &ref) && strcmp(ref, "y") == 0);
    check("an event with no key", !ui_catalog_event(&ui, UI_OPEN, &mod, &ref));
}

/* ---- who plays ---- */

static void start_again(const char *text)
{
    const ModBuild *b = build(text);

    effect_catalog_build(&effects, b->client.bytes, b->client.length);
    cl_data_audio_sound_count = 0;
    sound_mods_reload();
    sound_mods_load_louder();
    chance = 0.0f;
    last_file = 0;
}

static vec3 at(float x)
{
    return (vec3){x, 0.0f, 0.0f};
}

static void play(int sound, float distance)
{
    const vec3 place = at(distance);

    sound_mods_play(sound, &place, 1.0f, 1.0f);
}

static void test_files(void)
{
    int i, last = 0, twice = 0, seen = 0;

    start_again("[a]\ntype=sound\nfile=f1, f2, f3, missing\nmax_instances=32\n");
    for (i = 0; i < 300; i++) {
        chance = (float)((i * 37) % 100) / 100.0f;
        cl_data_audio_sound_count = 0;
        play(0, 1.0f);
        twice += last_file == last;
        last = last_file;
        seen |= 1 << (last_file - 101);
    }
    check("each file plays, and never two times in a row", twice == 0 && seen == 7);
}

static void test_choice(void)
{
    unsigned dropped;
    int i, low = 0;

    start_again("[a]\ntype=sound\nfile=f1\nmax_instances=2\n[b]\ntype=sound\nfile=f2\npriority=low\nmax_instances=32\n[c]\ntype=sound\nfile=f3\npriority=high\n");
    play(0, 600.0f);
    check("a sound that nobody hears does not start", cl_data_audio_sound_count == 0);
    play(0, 40.0f);
    play(0, 80.0f);
    play(0, 100.0f);
    check("a quieter copy does not start past max_instances", cl_data_audio_sound_count == 2);
    play(0, 5.0f);
    check("a louder copy takes the place of the quietest one", cl_data_audio_sound_count == 2 && last_gain == 1.0f);
    for (i = 0; i < 10; i++)
        play(1, 20.0f);
    check("the sources have an end", cl_data_audio_sound_count == 6);
    play(2, 50.0f);
    for (i = 0; i < 6; i++)
        low += cl_data_audio_sounds[i].buffer == 102;
    check("a sound of low priority stops for a higher one", cl_data_audio_sound_count == 6 && low == 3);
    dropped = sound_mods_stats().dropped;
    play(1, 50.0f);
    check("and not the other way", sound_mods_stats().dropped == dropped + 1);
    check("a sound of the game gets a place too", sound_mods_make_room() == 1 && cl_data_audio_sound_count == 5);
    for (cl_data_audio_sound_count = 0; cl_data_audio_sound_count < 6; cl_data_audio_sound_count++) {
        memset(&cl_data_audio_sounds[cl_data_audio_sound_count], 0, sizeof(AudioSound));
        cl_data_audio_sounds[cl_data_audio_sound_count].object = cl_data_audio_sound_count == 3 ? -1 : 7;
    }
    play(0, 1.0f);
    check("a normal sound does not stop one of the game", cl_data_audio_sounds[3].buffer == 0 && last_file != 101);
    play(2, 1.0f);
    check("a sound of high priority stops a short one of the game, and never an engine", cl_data_audio_sound_count == 6 && last_file == 103 && cl_data_audio_sounds[3].object == 7);
}

static void test_volume(void)
{
    start_again("[a]\ntype=sound\nfile=f1\nvolume=3\npitch=2\n[b]\ntype=sound\nfile=f2\ncondition=dead\n[c]\ntype=sound\nfile=f3\nspeed_of_sound=343m/s\n");
    play(0, 1.0f);
    check("a loud sound plays a louder copy at its full volume", last_copy != 0 && last_gain == 1.0f && last_pitch == 2.0f);
    play(0, 30.0f);
    check("and the distance still counts", last_gain > 0.3f && last_gain < 0.34f);
    sound_mods_play(0, NULL, 0.5f, 1.0f);
    check("in the head there is no distance", near_to(last_gain, 0.5f));
    sound_mods_play(sound_mods_find("one", "f2"), NULL, 1.0f, 1.0f);
    check("a plain file is not louder", last_file == 102 && last_copy == 0);
    cl_data_audio_sound_count = last_file = 0;
    play(1, 1.0f);
    check("a false condition", last_file == 0);
    condition_now = 1;
    play(1, 1.0f);
    check("a true condition", last_file == 102);
    last_file = 0;
    play(2, 343.0f);
    check("a far sound waits", last_file == 0 && sound_mods_stats().waiting == 1);
    {
        int ticks = 0;

        while (last_file == 0 && ticks < 200) {
            sound_mods_tick();
            ticks++;
        }
        check("for one second in 343 m", ticks >= 59 && ticks <= 61 && sound_mods_stats().waiting == 0);
    }
}

/* ---- the sounds that go on ---- */

static void set_loop(LookLoops *loops, const char *state, const char *sounds)
{
    LookLoop *l = &loops->list[loops->count++];

    strcpy(l->name, state);
    strcpy(l->sounds, sounds);
}

static void frames(int count)
{
    while (count-- > 0) {
        sr_data_area_sector.sim_ticks++;
        sound_loops_frame();
        sound_mods_update();
    }
}

static int plays(int file)
{
    int i, count = 0;

    for (i = 0; i < cl_data_audio_sound_count; i++)
        count += cl_data_audio_sounds[i].buffer == file;
    return count;
}

static void loops_again(const char *text)
{
    memset(sr_data_object, 0, sizeof sr_data_object);
    memset(sr_data_item, 0, sizeof sr_data_item);
    car.record.loops.count = radio.record.loops.count = drunk.record.loops.count = bar.loops.count = 0;
    own_status = box_open = 0;
    bar_place = (MapPlace){.kind = MAP_PLACE_CIRCLE, .pos = {500.0f, 0.0f, 0.0f}, .radius = 5.0f};
    cl_data_audio_camera.pos = at(0.0f);
    strcpy(car.mod, "one");
    strcpy(radio.mod, "one");
    strcpy(drunk.mod, "one");
    start_again(text);
}

static void test_engine(void)
{
    Object *o = &sr_data_object[2];
    const float chance_before = chance;
    int playing;

    loops_again("[low]\ntype=sound\nfile=f1\nvolume_by_rpm=1000:1, 2000:0\n[high]\ntype=sound\nfile=f2\nvolume_by_rpm=1000:0, 2000:1\npitch_by_rpm=0:1, 4000:2\nfade_out=1s\n");
    set_loop(&car.record.loops, "engine", "low,high");
    set_loop(&car.record.loops, "skid", "");
    sound_loops_reload();
    check("a car with its own sounds is silent in the game", sound_loops_replace(1, ENTITY_ENGINE) && sound_loops_replace(1, ENTITY_SKID) && !sound_loops_replace(2, ENTITY_ENGINE));
    chance = 0.52f;
    *o = (Object){.active = 1, .type = 1, .rpm_net = 1000};
    frames(1);
    check("an engine that was on before the player came starts in the middle", plays(101) == 1 && last_seconds > 1.0f);
    o->rpm_net = 0;
    frames(70);
    check("no engine, no sound", cl_data_audio_sound_count == 0 && sound_loops_count(&playing) == 0);
    o->rpm_net = 1000;
    frames(1);
    check("at 1000 rpm only the low sound has a source, from its start", plays(101) == 1 && plays(102) == 0 && last_looping && last_seconds < 0.02f && sound_loops_count(&playing) == 2 && playing == 1);
    chance = chance_before;
    o->rpm_net = 1500;
    frames(1);
    check("between the two both play", plays(101) == 1 && plays(102) == 1 && near_to(last_gain, 0.5f) && near_to(last_pitch, 1.375f));
    o->rpm_net = 2000;
    frames(1);
    check("and at 2000 only the high one", plays(101) == 0 && plays(102) == 1);
    o->pos = at(900.0f);
    frames(1);
    check("a far car has no source", cl_data_audio_sound_count == 0 && sound_loops_count(&playing) == 2);
    o->pos = at(1.0f);
    frames(1);
    o->rpm_net = 0;
    frames(30);
    check("a sound with fade_out goes on for its time", plays(102) == 1 && sound_loops_count(&playing) == 1);
    frames(40);
    check("and then ends", cl_data_audio_sound_count == 0 && sound_loops_count(&playing) == 0);
}

static void test_states(void)
{
    Item *it = &sr_data_item[4];
    int playing, i, starts = 0;

    loops_again("[tick]\ntype=sound\nfile=f1\ninterval=1s\n[music]\ntype=sound\nfile=f2\nfade_in=1s\n[head]\ntype=sound\nfile=f3\ncondition=in_vehicle\n");
    set_loop(&radio.record.loops, "held", "tick");
    set_loop(&radio.record.loops, "open", "music");
    set_loop(&drunk.record.loops, "always", "head");
    set_loop(&bar.loops, "inside", "f1");
    sound_loops_reload();
    *it = (Item){.active = 1, .type = 5, .parent_human = -1};
    frames(2);
    check("an item on the ground is not held", cl_data_audio_sound_count == 0);
    box_open = 1;
    frames(15);
    check("fade_in", plays(102) == 1 && near_to(last_gain, 1.0f / 60.0f));
    box_open = 0;
    frames(1);
    check("with no fade_out it ends at once", cl_data_audio_sound_count == 0);
    it->parent_human = 0;
    for (i = 0; i < 300; i++) {
        const int before = plays(101);

        frames(1);
        if (plays(101) > before) {
            starts++;
            check("a sound with an interval plays one time", !last_looping);
        } else if (before == 1 && i % 7 == 0) {
            cl_data_audio_sound_count = 0; /* the file came to its end */
        }
    }
    check("again after each pause", starts == 5);
    it->active = 0;
    condition_now = 0;
    own_status = 3;
    frames(2);
    check("a condition that is false", plays(103) == 0 && sound_loops_count(&playing) == 1);
    condition_now = 1;
    frames(1);
    check("and true later", plays(103) == 1);
    cl_data_audio_camera.pos = at(497.0f);
    own_status = 0;
    frames(1);
    check("inside a location a plain file plays", plays(101) == 1 && plays(103) == 0);
    cl_data_audio_camera.pos = at(490.0f);
    frames(1);
    check("and outside it stops", cl_data_audio_sound_count == 0);
    /* The new list takes the place of the old one, also when the number has another thing now. */
    set_loop(&car.record.loops, "always", "music");
    sound_loops_reload();
    for (i = 0; i < 20; i++)
        sr_data_object[i * 3] = (Object){.active = 1, .type = 1, .pos = {490.0f, 0.0f, (float)i}};
    frames(70);
    check("many of one sound stop at max_instances and at the sources", cl_data_audio_sound_count == 6 && sound_loops_count(&playing) == 20 && playing == 6);
    {
        const unsigned newest = source_count;

        frames(50);
        check("and they do not take the sources from each other", source_count == newest);
    }
    sr_data_game.running = 0;
    frames(1);
    check("the main menu has none of them", cl_data_audio_sound_count == 0 && sound_loops_count(&playing) == 0);
    sr_data_game.running = 1;
    frames(1);
    check("a new game has them again", cl_data_audio_sound_count > 0);
    sound_mods_reload();
    check("a reload ends them all", cl_data_audio_sound_count == 0 && sound_loops_count(&playing) == 0);
}

int main(void)
{
    test_records();
    test_distance();
    test_catalog();
    test_ui();
    test_files();
    test_choice();
    test_volume();
    test_engine();
    test_states();
    printf("sounds: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
