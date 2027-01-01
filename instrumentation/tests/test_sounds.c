/* Test of the sound records, of the values that follow another value, of the records of the interface, of the rules that say which sound plays
 * (sound_mods.c), and of the sounds that go on (sound_loops.c). It needs no game file, no window and no OpenAL: the sources here are only numbers. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "audio/sound.h"
#include "audio/sound_create.h"
#include "audio/sound_log.h"
#include "audio/sound_loops.h"
#include "audio/sound_mods.h"
#include "audio/sound_stream.h"
#include "audio/ui_sounds.h"
#include "audio/wav.h"
#include "client.h"
#include "combat_records.h"
#include "effect_mods.h"
#include "entity_states.h"
#include "item_containers.h"
#include "item_mods.h"
#include "map_places.h"
#include "mission_mods.h"
#include "mod_files.h"
#include "prop_mods.h"
#include "props.h"
#include "records_help.h"
#include "render/effect_parts.h"
#include "render/status_view.h"
#include "setup/client_condition.h"
#include "setup/registry_reload.h"
#include "sr_runtime.h"
#include "statuses.h"
#include "system_libs.h"
#include "textures/prop_clips.h"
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
static int last_looping, last_stereo;
static SoundInfo file_info[4]; /* of the files f1 to f3 */
static unsigned source_count;

const EffectCatalog *effect_mods_catalog(void) { return &effects; }
float effect_chance(void) { return chance; }
int registry_number_loaded(int kind, int number) { return kind >= 0 && number >= 100; }
void sound_log_place(unsigned source, const vec3 *position) { (void)source, (void)position; }
void __cdecl alSourcefv(unsigned source, int what, float *values) { (void)source, (void)what, (void)values; }
const SoundInfo *wav_info(int sound) { return &file_info[sound > 100 ? sound - 100 : 0]; }
unsigned wav_stereo_buffer(int sound) { return 500u + (unsigned)sound; }
SoundShares sound_shares = {1.0f, 1.0f, 1.0f, 1.0f};
void sound_log_change(unsigned source, float gain, float pitch) { (void)source, (void)gain, (void)pitch; }
void __cdecl alGenBuffers(int count, unsigned *out) { *out = 900u + (unsigned)count; }
static float source_volume[4096]; /* of the last sources */
void __cdecl alSourcef(unsigned source, int what, float value)
{
    if (what == 0x100a)
        source_volume[source % 4096u] = value;
}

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

int wav_load_louder(int sound, float loud, int stereo, unsigned buffer)
{
    (void)stereo;
    return sound > 0 && loud > 1.0f && buffer != 0;
}

static float combat_now;

static int get_condition(const void *user, ConditionWho who, ConditionValue value, int number, double *out)
{
    (void)user, (void)who, (void)number;
    *out = value == CONDITION_COMBAT ? combat_now : condition_now;
    return 1;
}

int client_condition_true(const Condition *condition) { return condition_true(condition, get_condition, NULL); }

static int is_fixed = 1, source_samples;
int prop_clips_is_fixed(void) { return is_fixed; }
float sound_stream_seconds(unsigned source) { (void)source; return -1.0f; }
void __cdecl alGetSourcei(unsigned source, int what, int *out) { (void)source, (void)what; *out = source_samples; }

void deletesound(int index)
{
    cl_data_audio_sounds[index] = cl_data_audio_sounds[--cl_data_audio_sound_count];
}

int createsound_mod(const SoundStart *start)
{
    AudioSound *sound = &cl_data_audio_sounds[cl_data_audio_sound_count];

    memset(sound, 0, sizeof *sound);
    sound->buffer = last_file = start->buffer;
    sound->object = -1;
    last_copy = start->copy;
    last_gain = start->gain;
    last_pitch = start->pitch;
    last_looping = start->looping;
    last_seconds = start->seconds;
    last_stereo = start->stereo;
    sound->source = ++source_count;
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
static uint32_t own_states;
static UiCatalog ui;
static double clock_now;
static MissionRecord heist;
static WireMission told = {.slot = 5, .mission = 7};
static int has_mission;

const MissionRecord *mission_mods_record(int number, const char **mod) { *mod = "one"; return number == 7 ? &heist : NULL; }
const WireMission *mission_told(int slot) { return has_mission && slot == 5 ? &told : NULL; }

const UiCatalog *ui_sounds_catalog(void) { return &ui; }
double prop_clips_clock(void) { return clock_now; }
uint32_t __cdecl SDL_GetTicks(void) { return (uint32_t)(clock_now * 1000.0); }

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
/* The states of the things in the test: a car has an engine and tires, an item is in a hand or not, and the item type 5 is a box. */
unsigned entity_states_game(StatesOf kind, int index)
{
    if (kind == STATES_OBJECT)
        return STATE_BIT(ENTITY_ALWAYS) | (sr_objects[index].rpm_net > 0 ? STATE_BIT(ENTITY_ENGINE) : 0) |
               (vehicle_slip(&sr_objects[index]) > 0.125f ? STATE_BIT(ENTITY_SKID) : 0);
    return STATE_BIT(ENTITY_ALWAYS) | (sr_items[index].parent_human != -1 && sr_items[index].parent_slot < 2 ? STATE_BIT(ENTITY_HELD) : 0) |
           (sr_items[index].type == 5 && box_open ? STATE_BIT(ENTITY_OPEN) : 0);
}
uint32_t entity_states_own(StatesOf kind, int index) { return kind == STATES_OBJECT && index == 0 ? own_states : 0; }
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
        F "bpm=140\n", F "outro=x\n", F "category=music\ntransition=bar\n", F "category=music\ntransition=beat\n", F "category=music\nbpm=5\n",
        F "category=music\nbpm=90\nbar_beats=0\n", F "category=music\ntransition=later\n", F "sync=1\n",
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
    check("the keys of a music", read_text(F "category=music\nbpm=140\nbar_beats=3\ntransition=bar\noutro=riff\nsync=true\ncondition=combat>=60, !spectator, round_time<1min, hour>=18\n") &&
                                     record.bpm == 140.0f && record.bar_beats == 3 && record.transition == SOUND_AT_BAR && strcmp(record.outro, "riff") == 0 && record.sync == 1);
    check("transition=end needs no bpm", read_text(F "category=music\ntransition=end\n") && record.transition == SOUND_AT_END && record.bar_beats == 4 && usual.bar_beats == 4);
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
    const ModBuild *b = build("[a]\ntype=ui\nclick_effect=x\nhover_effect=y\nloop.lobby=x\nloop.round=x\n[b]\ntype=ui\nclick_effect=z\nloop.round=none\n");
    const char *mod, *ref;
    const LookLoops *look;

    check("two records of the interface", ui_catalog_build(&ui, b->client.bytes, b->client.length) == 2);
    check("the last record with the key wins", ui_catalog_event(&ui, UI_CLICK, &mod, &ref) && strcmp(ref, "z") == 0 && strcmp(mod, "one") == 0 &&
                                                   ui_catalog_event(&ui, UI_HOVER, &mod, &ref) && strcmp(ref, "y") == 0);
    check("an event with no key", !ui_catalog_event(&ui, UI_OPEN, &mod, &ref));
    look = ui_catalog_loops(&ui, ENTITY_ROUND, &mod);
    check("the music of the last record", look != NULL && entity_look_loop(look, ENTITY_ROUND)[0] == 0 && ui_catalog_loops(&ui, ENTITY_LOBBY, &mod) != look &&
                                              ui_catalog_loops(&ui, ENTITY_MAIN_MENU, &mod) == NULL);
    b = build("[a]\ntype=ui\nloop.held=x\n");
    ui_catalog_build(&ui, b->client.bytes, b->client.length);
    check("the interface has only its own states", ui.count == 0 || ui.entries[0].mod[0] == 0);
    ui.count = 0;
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
    start_again("[a]\ntype=sound\nfile=f2, f3, f1\nshuffle=false\nmax_instances=32\n");
    for (i = 0, twice = 0; i < 9; i++) {
        play(0, 1.0f);
        twice += last_file != (i % 3 == 0 ? 102 : i % 3 == 1 ? 103 : 101);
    }
    check("with shuffle=false they play in their order", twice == 0);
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
        clock_now += 1.0 / 60.0;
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

/* The file of each source comes to its end. */
static void files_end(void)
{
    while (cl_data_audio_sound_count > 0) {
        sound_mods_over(&cl_data_audio_sounds[0]);
        deletesound(0);
    }
}

static void loops_again(const char *text)
{
    ui.count = 0;
    memset(sr_data_object, 0, sizeof sr_data_object);
    memset(sr_data_item, 0, sizeof sr_data_item);
    car.record.loops.count = radio.record.loops.count = drunk.record.loops.count = bar.loops.count = 0;
    own_status = box_open = has_mission = 0;
    heist.loops.count = 0;
    combat_now = 0.0f;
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
            files_end();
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
    frames(2);
    check("a new game has them again", cl_data_audio_sound_count > 0);
    sound_mods_reload();
    check("a reload ends them all", cl_data_audio_sound_count == 0 && sound_loops_count(&playing) == 0);
}

/* A list of songs: where it is goes on also when nobody hears it. */
static void test_songs(void)
{
    Item *it = &sr_data_item[4];
    int i, order = 1;

    file_info[2].channels = file_info[3].channels = 2;
    loops_again("[radio]\ntype=sound\nfile=f1, f2, f3\nshuffle=false\n[head]\ntype=sound\nfile=f2\npositional=false\n[loud]\ntype=sound\nfile=f3\npositional=false\nvolume=3\n");
    set_loop(&radio.record.loops, "always", "radio");
    set_loop(&drunk.record.loops, "always", "head");
    sound_loops_reload();
    *it = (Item){.active = 1, .type = 5, .parent_human = -1};
    frames(1);
    check("a list starts with its first file, and the source does not repeat it", plays(101) == 1 && !last_looping && last_seconds < 0.1f);
    for (i = 0; i < 6; i++) {
        files_end();
        frames(1);
        order = order && plays(101 + (i + 1) % 3) == 1 && last_seconds < 0.1f;
    }
    check("then the next one, and after the last one the first again", order);
    frames(60);
    it->pos = at(900.0f);
    frames(1);
    check("far away it has no source", cl_data_audio_sound_count == 0);
    frames(90);
    it->pos = at(0.0f);
    frames(1);
    check("and it comes back in the next song, where it is now", plays(102) == 1 && last_seconds > 0.4f && last_seconds < 0.7f);
    it->active = 0;
    own_status = 3;
    frames(1);
    check("a sound with two channels keeps them in the head", plays(102) == 1 && last_stereo && last_copy == 602u && last_looping);
    sound_mods_play(sound_mods_find("one", "f2"), &(vec3){1.0f, 0.0f, 0.0f}, 1.0f, 1.0f);
    check("and not at a place", !last_stereo && last_copy == 0);
    sound_mods_play(2, NULL, 1.0f, 1.0f);
    check("a loud one has a louder copy with both", last_stereo && last_copy != 603u && last_copy != 0 && last_gain == 1.0f);
    file_info[2].channels = file_info[3].channels = 1;
}

/* Which file plays with a volume of "gain" or more. */
static int hears(int file, float gain)
{
    int i;

    for (i = 0; i < cl_data_audio_sound_count; i++)
        if (cl_data_audio_sounds[i].buffer == file && source_volume[cl_data_audio_sounds[i].source % 4096u] >= gain)
            return 1;
    return 0;
}

static void test_music(void)
{
    static const char *const text = "[song]\ntype=sound\nfile=f1\ncategory=music\npositional=false\nfade_out=1s\nfade_in=1s\n"
                                    "[club]\ntype=sound\nfile=f3\ncategory=music\npositional=false\nfade_out=1s\nfade_in=1s\n"
                                    "[boss]\ntype=sound\nfile=f2\ncategory=music\npriority=high\npositional=false\n"
                                    "[menus]\ntype=ui\nloop.main_menu=f2\nloop.round=song\nloop.lobby=f3, boss\nloop.round_end=none\n";
    const ModBuild *b;
    float both = 0.0f;
    int i;

    loops_again(text);
    b = build(text);
    ui_catalog_build(&ui, b->client.bytes, b->client.length);
    set_loop(&bar.loops, "inside", "club");
    set_loop(&drunk.record.loops, "always", "boss");
    sound_loops_reload();
    cl_data_audio_camera.pos = at(0.0f);
    sr_data_game.state = 2;
    frames(1);
    check("the music of the round starts at its start", plays(101) == 1 && last_looping && last_seconds < 0.1f && sound_mods_has_music());
    frames(60);
    check("and has its full volume after fade_in", hears(101, 0.99f));
    cl_data_audio_camera.pos = at(500.0f);
    for (i = 0; i < 30; i++)
        frames(1);
    for (i = 0; i < cl_data_audio_sound_count; i++) {
        const float volume = source_volume[cl_data_audio_sounds[i].source % 4096u];

        both += volume * volume;
    }
    check("in the middle of the change both play, as loud as one", plays(101) == 1 && plays(103) == 1 && both > 0.9f && both < 1.1f);
    frames(40);
    check("then only the one of the place plays", plays(101) == 0 && hears(103, 0.99f));
    own_status = 3;
    frames(1);
    check("a status is nearer", hears(102, 0.99f));
    frames(70);
    own_status = 0;
    cl_data_audio_camera.pos = at(0.0f);
    frames(70);
    check("and at the end the one of the round again, not from its start", plays(101) == 1 && cl_data_audio_sound_count == 1);
    sr_data_game.state = 1;
    frames(70);
    check("the sounds of one key play together, and a plain file is a music", plays(102) == 1 && plays(103) == 1 && cl_data_audio_sound_count == 2);
    sound_shares.music = 0.25f;
    sound_shares.rest = 0.5f;
    frames(1);
    check("the share of the music", hears(103, 0.24f) && !hears(103, 0.26f));
    sound_shares.music = sound_shares.rest = 1.0f;
    sr_data_game.state = 3;
    frames(1);
    check("none is silent", cl_data_audio_sound_count == 0 && !sound_mods_has_music());
    sr_data_game.running = 0;
    frames(2);
    check("the main menu has its own music", plays(102) == 1 && cl_data_audio_sound_count == 1);
    sr_data_game.running = 1;
    sr_data_game.state = 0;
    frames(2);
    check("and it ends with the menu", cl_data_audio_sound_count == 0);
    ui.count = 0;
}

/* ---- the music that follows the game ---- */

#define MUSIC "type=sound\ncategory=music\npositional=false\n"

/* The interface with this text, in a round. The bars are one second long: 120 beats in a minute, and 2 in a bar. */
static void music_again(const char *text)
{
    const ModBuild *b;

    loops_again(text);
    b = build(text);
    ui_catalog_build(&ui, b->client.bytes, b->client.length);
    set_loop(&drunk.record.loops, "always", "boss");
    set_loop(&heist.loops, "active", "job");
    sound_loops_reload();
    sr_data_game.running = 1;
    sr_data_game.state = 0;
    frames(2);
    sr_data_game.state = 2;
}

static void test_layers(void)
{
    music_again("[calm]\n" MUSIC "file=f1\nbpm=120\nbar_beats=2\ntransition=bar\ncondition=!combat\n"
                "[fight]\n" MUSIC "file=f2\nbpm=120\nbar_beats=2\ntransition=bar\ncondition=combat\n[menus]\ntype=ui\nloop.round=calm, fight\n");
    frames(30);
    check("with no fight the calm layer plays", hears(101, 0.99f) && plays(102) == 0);
    combat_now = 50.0f;
    frames(20);
    check("a fight waits for the next bar", hears(101, 0.99f) && plays(102) == 0);
    frames(15);
    check("then the other layer plays, in the same place of its file", plays(101) == 0 && hears(102, 0.99f) && last_seconds > 0.95f && last_seconds < 1.1f);
    frames(30);
    combat_now = 0.0f;
    frames(10);
    combat_now = 50.0f;
    frames(60);
    check("a fight that goes on before the bar changes nothing", hears(102, 0.99f) && plays(101) == 0);
    is_fixed = 0;
    source_samples = 11025;
    frames(1);
    combat_now = 0.0f;
    frames(20);
    check("the time follows the source, so a source that stands still has no next bar", hears(102, 0.99f));
    is_fixed = 1;
    frames(45);
    check("and the silent layer has the same place", hears(101, 0.99f) && plays(102) == 0 && last_seconds > 0.95f && last_seconds < 1.1f);
}

static void test_outro(void)
{
    static const char *const text = "[fight]\n" MUSIC "file=f1\nbpm=120\nbar_beats=2\ntransition=bar\ncondition=combat\noutro=f3\n"
                                    "[calm]\n" MUSIC "file=f2\ncondition=!combat\n[boss]\n" MUSIC "file=f2\npriority=high\n"
                                    "[job]\n" MUSIC "file=f2\ntransition=end\n[menus]\ntype=ui\nloop.round=fight, calm\n";
    music_again(text);
    combat_now = 80.0f;
    frames(30);
    check("the fight music", hears(101, 0.99f) && cl_data_audio_sound_count == 1);
    combat_now = 0.0f;
    frames(20);
    check("the end of the fight waits for the bar", hears(101, 0.99f) && cl_data_audio_sound_count == 1);
    frames(15);
    check("then the riff plays, one time and from its start", hears(103, 0.99f) && cl_data_audio_sound_count == 1 && !last_looping && last_seconds == 0.0f);
    frames(100);
    check("the calm music waits for its end", hears(103, 0.99f) && plays(102) == 0);
    frames(25);
    check("and comes after it", hears(102, 0.99f) && cl_data_audio_sound_count == 1);
    combat_now = 80.0f;
    frames(30);
    combat_now = 0.0f;
    frames(70);
    check("the riff again", hears(103, 0.99f));
    combat_now = 80.0f;
    frames(2);
    check("a fight that comes back waits for the bar of the riff", hears(103, 0.99f) && plays(101) == 0);
    frames(60);
    check("and takes its place", hears(101, 0.99f) && cl_data_audio_sound_count == 1);
    own_status = 3;
    frames(65);
    check("a music that only waits behind another one has no outro", hears(102, 0.99f) && plays(103) == 0 && cl_data_audio_sound_count == 1);
    own_status = 0;
    frames(2);
    sr_data_game.state = 3;
    frames(65);
    check("the end of the state plays the outro too", hears(103, 0.99f) && cl_data_audio_sound_count == 1);
    frames(130);
    check("and then there is silence", cl_data_audio_sound_count == 0);
    /* The file of the riff is 2 seconds long. */
    music_again("[fight]\n" MUSIC "file=f1\ncondition=combat\noutro=riff\n[calm]\n" MUSIC "file=f2\ncondition=!combat\n[riff]\n" MUSIC "file=f3\nfade_out=1s\n"
                "[menus]\ntype=ui\nloop.round=fight, calm\n");
    combat_now = 80.0f;
    frames(30);
    combat_now = 0.0f;
    frames(50);
    check("a riff with a fade plays alone at first", hears(103, 0.99f) && cl_data_audio_sound_count == 1);
    frames(40);
    check("the next music starts with the fade of the riff", plays(102) == 1 && plays(103) == 1 && !hears(103, 0.95f) && hears(103, 0.2f));
    frames(45);
    check("and goes on alone after it", hears(102, 0.99f) && cl_data_audio_sound_count == 1);
    combat_now = 80.0f;
    frames(30);
    combat_now = 0.0f;
    frames(20);
    check("the riff once more", plays(103) == 1);
    files_end();
    frames(10);
    check("with a fixed frame time a riff whose source ended early does not start again", plays(103) == 0);
    frames(130);
    check("and the next music still comes", hears(102, 0.99f) && cl_data_audio_sound_count == 1);
}

static void test_mission_music(void)
{
    music_again("[round]\n" MUSIC "file=f1\n[boss]\n" MUSIC "file=f3\n[job]\n" MUSIC "file=f2\ntransition=end\n[tune]\n" MUSIC "file=f3\n[pop]\ntype=sound\nfile=f3\npositional=false\n"
                "[menus]\ntype=ui\nloop.round=round\n");
    frames(10);
    has_mission = 1;
    frames(2);
    check("a mission has its own music", hears(102, 0.99f) && cl_data_audio_sound_count == 1 && last_seconds < 0.05f);
    frames(60);
    has_mission = 0;
    frames(50);
    check("transition=end goes on to the end of the file", hears(102, 0.99f) && plays(101) == 0);
    frames(15);
    check("and then the music of the round", hears(101, 0.99f) && plays(102) == 0);
    sound_mods_play_ui(sound_mods_find("one", "pop"), 1.0f, 1.0f, 0);
    frames(2);
    check("a sound of the interface plays with the music", hears(101, 0.99f) && hears(103, 0.99f) && sound_mods_has_ui() && !sound_mods_has_tune());
    sound_shares.ui = 0.5f;
    frames(1);
    check("and has its own share", hears(103, 0.49f) && !hears(103, 0.51f));
    sound_shares.ui = 1.0f;
    files_end();
    sound_mods_play_ui(sound_mods_find("one", "tune"), 1.0f, 1.0f, 1);
    frames(2);
    check("the tune of a round takes the place of the music", hears(103, 0.99f) && plays(101) == 0 && sound_mods_has_tune());
    files_end();
    frames(1);
    check("until its end", hears(101, 0.99f));
}

/* Where the sound of "file" is now: a file and a place. */
static float sync_at(int start_tick, int now, int timer, int *file)
{
    /* The clock of the player says nothing. */
    clock_now += 3.7;
    sr_data_game.running = 0;
    frames(1);
    sr_data_game.running = 1;
    sr_data_game.state = start_tick < 0 ? 2 : 1;
    sr_game_ticks = start_tick < 0 ? now : start_tick;
    sr_data_game.timer = timer;
    frames(1);
    sr_data_game.state = 2;
    sr_game_ticks = start_tick < 0 ? now : start_tick;
    frames(1);
    sr_game_ticks = now;
    frames(1);
    *file = last_file;
    return last_seconds;
}

static void test_sync(void)
{
    int one, two, i, same = 1, seen = 0;
    float a, b;

    music_again("[songs]\n" MUSIC "file=f1, f2, f3\ninterval=1s..4s\nsync=true\n[one]\ntype=sound\nfile=f1, f2, f3\nsync=true\npitch=0.8..1.2\n[menus]\ntype=ui\nloop.round=songs\n");
    for (i = 0; i < 40; i++) {
        const int now = 700 + i * 331, timer = 25200 - (now - 700);

        last_file = 0;
        chance = (float)(i % 10) / 10.0f;
        a = sync_at(700, now, timer, &one);
        chance = (float)(i % 7) / 7.0f;
        last_file = 0;
        b = sync_at(-1, now, timer, &two);
        /* In a pause the first one has the song from the start of the round as its last file. */
        if (two != 0)
            same = same && one == two && fabsf(a - b) < 0.1f;
        seen |= 1 << (two != 0 ? two - 100 : 0);
    }
    check("one who joins hears the same song at the same place", same);
    check("all the songs play, and there are pauses", seen == 15);
    sr_data_game.round_number++;
    sr_data_game.state = 0;
    frames(2);
    for (i = 1, seen = 0, same = 1; i < 60; i++) {
        float pitch;

        cl_data_audio_sound_count = 0;
        sound_mods_seed((unsigned)i);
        chance = 0.1f;
        sound_mods_play(sound_mods_find("one", "one"), NULL, 1.0f, 1.0f);
        one = last_file;
        pitch = last_pitch;
        chance = 0.9f;
        sound_mods_play(sound_mods_find("one", "one"), NULL, 1.0f, 1.0f);
        same = same && last_file == one && last_pitch == pitch;
        seen |= 1 << (one - 101);
    }
    sound_mods_seed(0);
    check("a sound with sync has the same file for the same event", same && seen == 7);
    sr_data_game.timer = 0;
    sr_game_ticks = 0;
}

static void test_combat(void)
{
    CombatRecord rules;
    CombatMeter meter = {0};
    const ModBuild *b;
    int i;

    combat_rules_build(&rules, "", 0);
    check("the usual rules", rules.duration == 480 && rules.range == 30.0f && combat_points(&rules, COMBAT_BULLET, 35.0f) == 35.0f && combat_points(&rules, COMBAT_MELEE, 1.0f) == 10.0f);
    check("a near shot counts more than a far one", combat_points(&rules, COMBAT_NEAR_SHOT, 1.0f) > combat_points(&rules, COMBAT_NEAR_SHOT, 20.0f) &&
                                                        combat_points(&rules, COMBAT_NEAR_SHOT, 30.0f) == 0.0f && combat_points(&rules, COMBAT_BLAST, 0.0f) == 0.0f);
    combat_meter_add(&meter, &rules, 60.0f);
    for (i = 0; i < 240; i++)
        combat_meter_tick(&meter);
    check("it falls to the half in the half of the time", near_to(combat_meter_level(&meter, &rules), 30.0f));
    combat_meter_add(&meter, &rules, 90.0f);
    check("and it has a most", combat_meter_level(&meter, &rules) == 100.0f);
    for (i = 0; i < 479; i++)
        combat_meter_tick(&meter);
    check("the fight ends after its time", combat_meter_level(&meter, &rules) > 0.0f);
    combat_meter_tick(&meter);
    combat_meter_tick(&meter);
    check("and not before", combat_meter_level(&meter, &rules) == 0.0f);
    combat_meter_add(&meter, &rules, 6.0f);
    check("one near shot starts no fight", combat_meter_level(&meter, &rules) == 0.0f);
    combat_meter_add(&meter, &rules, 6.0f);
    check("two of them do", near_to(combat_meter_level(&meter, &rules), 12.0f));
    for (i = 0; i < 240; i++)
        combat_meter_tick(&meter);
    check("a fight goes on below the threshold", near_to(combat_meter_level(&meter, &rules), 6.0f));
    for (i = 0; i < 240; i++)
        combat_meter_tick(&meter);
    combat_meter_add(&meter, &rules, 6.0f);
    check("after its end the next one needs the threshold again", combat_meter_level(&meter, &rules) == 0.0f);
    b = build("[a]\ntype=combat\nduration=2s\n[b]\ntype=combat\nsources=bullet, near_death\nrange=50m\n");
    combat_rules_build(&rules, b->client.bytes, b->client.length);
    check("the last record wins as a whole", rules.duration == 480 && rules.range == 50.0f && rules.threshold == 10.0f && rules.sources == ((1u << COMBAT_BULLET) | (1u << COMBAT_NEAR_DEATH)) &&
                                                 combat_points(&rules, COMBAT_BLAST, 50.0f) == 0.0f);
    b = build("[a]\ntype=combat\nsources=bullet, bullet\n[b]\ntype=combat\nsources=fall\n[c]\ntype=combat\nrange=0m\n");
    check("bad rules", b->issues.count == 3);
}

int main(void)
{
    int i;

    for (i = 1; i <= 3; i++)
        file_info[i] = (SoundInfo){.channels = 1, .rate = 22050, .seconds = 2.0f, .loop_end = 2.0f};
    test_records();
    test_distance();
    test_catalog();
    test_ui();
    test_files();
    test_choice();
    test_volume();
    test_engine();
    test_states();
    test_songs();
    test_music();
    test_combat();
    test_layers();
    test_outro();
    test_mission_music();
    test_sync();
    printf("sounds: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
