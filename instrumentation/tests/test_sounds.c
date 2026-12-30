/* Test of the sound records, of the values that follow another value, of the records of the interface, and of the rules that say which sound plays
 * (sound_mods.c). It needs no game file, no window and no OpenAL: the sources here are only numbers. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "actions.h"
#include "audio/sound.h"
#include "audio/sound_create.h"
#include "audio/sound_log.h"
#include "audio/sound_mods.h"
#include "audio/wav.h"
#include "client.h"
#include "effect_mods.h"
#include "mod_files.h"
#include "records_help.h"
#include "render/effect_parts.h"
#include "setup/registry_reload.h"
#include "sr_runtime.h"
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
static float last_gain, last_pitch;

const EffectCatalog *effect_mods_catalog(void) { return &effects; }
float effect_chance(void) { return chance; }
int registry_number_loaded(int kind, int number) { return kind >= 0 && number >= 100; }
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

int createsound_mod(int buffer, unsigned copy, const vec3 *position, float gain, float pitch)
{
    AudioSound *sound = &cl_data_audio_sounds[cl_data_audio_sound_count];

    memset(sound, 0, sizeof *sound);
    sound->buffer = last_file = buffer;
    sound->object = -1;
    last_copy = copy;
    last_gain = gain;
    last_pitch = pitch;
    (void)position;
    return cl_data_audio_sound_count++;
}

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
        F "condition=target.health<3\n", F "map.volume=distance\n",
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

int main(void)
{
    test_records();
    test_distance();
    test_catalog();
    test_ui();
    test_files();
    test_choice();
    test_volume();
    printf("sounds: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
