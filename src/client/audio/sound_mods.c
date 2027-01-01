/* The sounds of the mods.
 *
 * OpenAL has few sources, so two rules say who plays. A sound has a most number of copies, and a new copy takes the place of the quietest one when it
 * is not quieter itself. When every source plays, the sound with the lowest priority stops first, and between two with the same priority the
 * quieter one. A sound that nobody can hear never starts.
 *
 * The game computes the volume for the distance and not OpenAL, because OpenAL knows only one curve. Each frame gives each source its volume again,
 * so a player who runs away hears the curve. A volume above 1 needs a louder copy of the file: OpenAL cuts the volume of a source at 1.
 *
 * A sound that goes on (sound_loops.c) has a source only while it can be heard. It takes the source of another sound only when it is clearly louder,
 * because two that are the same would take it from each other in each frame.
 */
#include "audio/sound_mods.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "asset_registry.h"
#include "assets.h"
#include "audio/sound.h"
#include "audio/sound_create.h"
#include "audio/sound_log.h"
#include "audio/sound_loops.h"
#include "audio/sound_stream.h"
#include "audio/wav.h"
#include "client.h"
#include "effect_mods.h"
#include "mod_files.h"
#include "render/effect_parts.h"
#include "setup/client_condition.h"
#include "setup/registry_reload.h"
#include "sr_runtime.h"
#include "system_libs.h"
#include "vectors.h"

enum { WAITS_MAX = 256, LOUDER_MAX = 512, LIVE_MAX = 256, WAIT_MOST = 60 * 60, OVER_MAX = 64, AL_GAIN = 0x100a, AL_PITCH = 0x1003, AL_POSITION = 0x1004, AL_VELOCITY = 0x1006, AL_SAMPLE_OFFSET = 0x1025 };

/* Below this volume a sound is silent. */
#define SILENT 0.0005f
#define PITCH_MOST 4.0f
#define PITCH_LEAST 0.05f
#define HOLD_MARGIN 0.8f /* a sound that goes on counts as this much of its volume when it wants a source */
#define TICKS_PER_SECOND 60.0f

typedef struct Loaded {
    int files[SOUND_FILES_MAX], count;
    int last; /* the place of the file that played last, or -1 */
    int outro; /* a sound, or -1 */
    unsigned name; /* a number that each player has for the name of the sound */
    Condition condition;
} Loaded;

/* A sound that plays now. AudioSound.mod is its place + 1. */
typedef struct Live {
    SoundHold now;
    int held;            /* 1: a sound that goes on */
    float loud;          /* the volume of the copy of the file that plays */
    float gain;          /* the last volume, with no share (SoundShares) */
    float heard;         /* the last volume of the source, for the log */
    unsigned order;
} Live;

typedef struct Wait {
    int sound, ticks;
    unsigned seed;
    vec3 place;
    float volume, pitch;
} Wait;

/* A copy of a file with louder samples. A file that plays in parts has no copy: its parts get louder when they are read. */
typedef struct Louder {
    int file, stereo;
    float loud;
    unsigned buffer; /* of OpenAL. 0: none yet. The buffers stay for the next reload */
    int ready;
} Louder;

static Loaded loaded[SOUND_CATALOG_MAX];
static Live live[LIVE_MAX];
static Wait waits[WAITS_MAX];
static Louder louder[LOUDER_MAX];
static int wait_count, louder_count;
static unsigned orders;
static unsigned over[OVER_MAX]; /* the numbers of the last sounds that came to their end */
static int over_next;
static unsigned seed_now;
static SoundRecord usual;
static SoundModsStats stats;

static const SoundCatalog *catalog(void)
{
    return &effect_mods_catalog()->sounds;
}

static const SoundRecord *record_of(int sound)
{
    return sound < SOUND_MODS_FILES ? &catalog()->entries[sound].record : &usual;
}

const SoundRecord *sound_mods_record(int sound)
{
    return record_of(sound);
}

/* A step of the hash FNV-1a, for the parts of a number that all the players have. */
static unsigned mix(unsigned hash, unsigned value)
{
    int i;

    for (i = 0; i < 4; i++)
        hash = (hash ^ (value >> (i * 8) & 0xff)) * 16777619u;
    return hash;
}

static unsigned name_number(const char *mod, const char *name)
{
    unsigned hash = 2166136261u;

    for (; *mod != 0; mod++)
        hash = mix(hash, (unsigned char)*mod);
    for (; *name != 0; name++)
        hash = mix(hash, (unsigned char)*name);
    return hash;
}

float sound_mods_shared_chance(int sound, unsigned seed, int turn, int what)
{
    unsigned hash = mix(mix(mix(sound < SOUND_MODS_FILES ? loaded[sound].name : 0, seed), (unsigned)turn), (unsigned)what);

    /* The last steps spread the low bits over the high ones. */
    hash ^= hash >> 15;
    hash *= 0x85ebca6bu;
    hash ^= hash >> 13;
    return (float)(hash >> 8) / 16777216.0f;
}

void sound_mods_seed(unsigned seed)
{
    seed_now = seed;
}

static int file_number(const char *mod, const char *name)
{
    const int number = mod_file_number(ASSET_KIND_SOUND, mod, name);

    return number >= 0 && registry_number_loaded(ASSET_KIND_SOUND, number) ? number : -1;
}

void sound_mods_clear(void)
{
    wait_count = 0;
}

void sound_mods_reload(void)
{
    const SoundCatalog *sounds = catalog();
    char ref[MOD_REF_SIZE];
    int i;

    sound_record_usual(&usual);
    sound_loops_clear();
    for (i = cl_data_audio_sound_count - 1; i >= 0; i--)
        if (cl_data_audio_sounds[i].mod != 0)
            deletesound(i);
    sound_mods_clear();
    for (i = 0; i < louder_count; i++)
        louder[i].ready = 0;
    louder_count = 0;
    for (i = 0; i < sounds->count; i++) {
        const SoundCatalogEntry *entry = sound_catalog_entry(sounds, i);
        const char *at;
        Loaded *l = &loaded[i];

        memset(l, 0, sizeof *l);
        l->last = l->outro = -1;
        if (entry == NULL)
            continue;
        for (at = entry->record.file; l->count < SOUND_FILES_MAX && mod_list_next(&at, ref, sizeof ref);) {
            const int file = file_number(entry->mod, ref);

            if (file >= 0)
                l->files[l->count++] = file;
        }
        condition_read(entry->record.condition, &l->condition, NULL, 0);
        l->name = name_number(entry->mod, entry->record.name);
        l->outro = sound_mods_find(entry->mod, entry->record.outro);
        sound_mods_expect(i, 1.0f);
    }
}

int sound_mods_find(const char *mod, const char *ref)
{
    char other[MOD_NAME_SIZE], name[MOD_NAME_SIZE];
    int found;

    if (ref[0] == 0 || !mod_ref_split(ref, mod, other, name, sizeof other))
        return -1;
    found = sound_catalog_find(catalog(), other, name);
    if (found >= 0)
        return found;
    found = file_number(mod, ref);
    return found >= 0 ? SOUND_MODS_FILES + found : -1;
}

/* ---- the louder copies ---- */

static Louder *louder_of(int file, int stereo)
{
    int i;

    for (i = 0; i < louder_count; i++)
        if (louder[i].file == file && louder[i].stereo == stereo)
            return &louder[i];
    return NULL;
}

static void expect_file(int file, int stereo, float volume)
{
    Louder *l = louder_of(file, stereo);

    if (l == NULL && louder_count < LOUDER_MAX) {
        l = &louder[louder_count++];
        l->file = file;
        l->stereo = stereo;
        l->loud = 1.0f;
    }
    if (l != NULL && volume > l->loud)
        l->loud = fminf(volume, SOUND_VOLUME_MAX);
}

/* The largest volume that a sound has for any inputs. */
static float loudest(const SoundRecord *record)
{
    float all = record->volume;
    int i, k;

    for (k = 0; k < MOD_INPUT_COUNT; k++) {
        const ModPairs *by = &record->volume_by.by[k];
        float most = by->count > 0 ? 0.0f : 1.0f;

        for (i = 0; i < by->count; i++)
            most = fmaxf(most, by->out[i]);
        all *= most;
    }
    return all;
}

void sound_mods_expect(int sound, float volume)
{
    int i;

    if (sound < 0)
        return;
    volume *= loudest(record_of(sound));
    if (volume <= 1.0f)
        return;
    if (sound >= SOUND_MODS_FILES)
        expect_file(sound - SOUND_MODS_FILES, 0, volume);
    else
        for (i = 0; i < loaded[sound].count; i++)
            expect_file(loaded[sound].files[i], !record_of(sound)->positional && wav_info(loaded[sound].files[i])->channels == 2, volume);
}

void sound_mods_load_louder(void)
{
    int i;

    if (cl_data_audio_enabled == 0)
        return;
    for (i = 0; i < louder_count; i++) {
        if (louder[i].buffer == 0)
            alGenBuffers(1, &louder[i].buffer);
        louder[i].ready = wav_info(louder[i].file)->streams || wav_load_louder(louder[i].file, louder[i].loud, louder[i].stereo, louder[i].buffer);
    }
}

/* ---- the start of a sound ---- */

static Live *live_of(int index)
{
    const int mod = cl_data_audio_sounds[index].mod;

    return mod > 0 ? &live[mod - 1] : NULL;
}

/* A place of "live" that no source uses. There are never more sounds than places. */
static int free_live(void)
{
    unsigned char used[LIVE_MAX] = {0};
    int i;

    for (i = 0; i < cl_data_audio_sound_count; i++)
        if (cl_data_audio_sounds[i].mod != 0)
            used[cl_data_audio_sounds[i].mod - 1] = 1;
    for (i = 0; i < LIVE_MAX && used[i]; i++)
        ;
    return i < LIVE_MAX ? i : -1;
}

static float distance_of(const Live *l)
{
    return l->now.in_head ? 0.0f : vectordistance(&l->now.place, &cl_data_audio_camera.pos);
}

/* What the inputs of the thing make of a volume or of a pitch. */
static float by_inputs(const ModInputs *inputs, const SoundHold *now)
{
    float all = 1.0f;
    int k;

    for (k = MOD_INPUT_DISTANCE + 1; k < MOD_INPUT_COUNT; k++)
        if ((now->known & (1u << k)) != 0)
            all *= mod_pairs_at(&inputs->by[k], now->inputs[k], 1.0f);
    return all;
}

static float volume_of(const Live *l)
{
    const SoundRecord *record = record_of(l->now.sound);

    return (l->now.in_head ? record->volume : sound_volume_at(record, distance_of(l))) * l->now.volume * by_inputs(&record->volume_by, &l->now);
}

static float pitch_of(const Live *l)
{
    const ModInputs *inputs = &record_of(l->now.sound)->pitch_by;
    const float by = mod_pairs_at(&inputs->by[MOD_INPUT_DISTANCE], distance_of(l), 1.0f) * by_inputs(inputs, &l->now);

    return fminf(fmaxf(l->now.pitch * by, PITCH_LEAST), PITCH_MOST);
}

/* The sound of a mod that stops first, or -1: the lowest priority, then the lowest volume, then the oldest one. With a "sound" only its copies count. */
static int weakest(int sound)
{
    int i, found = -1;

    for (i = 0; i < cl_data_audio_sound_count; i++) {
        const Live *l = live_of(i), *best = found >= 0 ? live_of(found) : NULL;
        int first;

        if (l == NULL || (sound >= 0 && l->now.sound != sound))
            continue;
        first = best == NULL ? -1 : record_of(l->now.sound)->priority - record_of(best->now.sound)->priority;
        if (first < 0 || (first == 0 && (l->gain < best->gain || (l->gain == best->gain && l->order < best->order))))
            found = i;
    }
    return found;
}

/* The first short sound of the game, or -1. It has the priority normal. */
static int short_sound_of_game(void)
{
    int i;

    for (i = 0; i < cl_data_audio_sound_count; i++)
        if (cl_data_audio_sounds[i].mod == 0 && cl_data_audio_sounds[i].object == -1 && !cl_data_audio_sounds[i].keep_alive)
            return i;
    return -1;
}

/* Make place for a new sound. Return 0 when each sound that plays matters more. */
static int make_room(int priority, float gain)
{
    int out;

    if (cl_data_audio_sound_count < cl_data_audio_source_limit)
        return 1;
    out = weakest(-1);
    if (out >= 0) {
        const int other = record_of(live_of(out)->now.sound)->priority;

        if (other > priority || (other == priority && live_of(out)->gain > gain))
            out = -1;
    }
    if (out < 0 && priority > SOUND_NORMAL)
        out = short_sound_of_game();
    if (out < 0)
        return 0;
    deletesound(out);
    return 1;
}

int sound_mods_make_room(void)
{
    /* The volume 0 keeps each sound with the same priority. */
    return make_room(SOUND_NORMAL, 0.0f);
}

/* Say if one more copy can play. It takes the place of a copy that is not louder. */
static int copies_ok(int sound, int most, float gain)
{
    int i, count = 0, out;

    for (i = 0; i < cl_data_audio_sound_count; i++)
        count += live_of(i) != NULL && live_of(i)->now.sound == sound;
    if (count < most)
        return 1;
    out = weakest(sound);
    if (live_of(out)->gain > gain)
        return 0;
    deletesound(out);
    return 1;
}

int sound_mods_files(int sound)
{
    return sound >= SOUND_MODS_FILES ? 1 : loaded[sound].count;
}

int sound_mods_outro(int sound)
{
    return sound >= SOUND_MODS_FILES ? -1 : loaded[sound].outro;
}

int sound_mods_pick(int sound, int last, float chance)
{
    const int count = sound_mods_files(sound);
    int pick;

    if (count < 2)
        return 0;
    if (!record_of(sound)->shuffle)
        return (last + 1) % count;
    if (last < 0)
        return (int)(chance * (float)count);
    pick = (int)(chance * (float)(count - 1));
    return pick + (pick >= last);
}

int sound_mods_next_file(int sound, int last)
{
    return sound_mods_pick(sound, last, effect_chance());
}

/* The number of a file of a sound, or -1 when it has none. */
static int number_of_file(int sound, int file)
{
    if (sound >= SOUND_MODS_FILES)
        return sound - SOUND_MODS_FILES;
    return file < loaded[sound].count ? loaded[sound].files[file] : -1;
}

float sound_mods_seconds(int sound, int file)
{
    const int number = number_of_file(sound, file);

    return number >= 0 ? wav_info(number)->seconds : 0.0f;
}

void sound_mods_loop(int sound, int file, float *start, float *end)
{
    const int number = number_of_file(sound, file);

    *start = number >= 0 ? wav_info(number)->loop_start : 0.0f;
    *end = number >= 0 ? wav_info(number)->loop_end : 0.0f;
}

/* The next file of a sound that plays one time. */
static int pick_file(int sound)
{
    int file;

    /* The last file of another player can be another one, so it does not count. */
    if (seed_now != 0 && record_of(sound)->sync)
        return number_of_file(sound, (int)(sound_mods_shared_chance(sound, seed_now, 0, 0) * (float)sound_mods_files(sound)));
    file = sound_mods_next_file(sound, sound < SOUND_MODS_FILES ? loaded[sound].last : -1);
    if (sound < SOUND_MODS_FILES)
        loaded[sound].last = file;
    return number_of_file(sound, file);
}

int sound_mods_condition(int sound)
{
    return sound >= SOUND_MODS_FILES || loaded[sound].condition.count == 0 || client_condition_true(&loaded[sound].condition);
}

static int is_music(const Live *l)
{
    return l->now.is_music || record_of(l->now.sound)->category == SOUND_MUSIC;
}

static int is_ui(const Live *l)
{
    return l->now.is_ui || (l->now.in_head && record_of(l->now.sound)->category == SOUND_UI);
}

int sound_mods_has_ui(void)
{
    int i;

    for (i = 0; i < cl_data_audio_sound_count; i++)
        if (live_of(i) != NULL && is_ui(live_of(i)))
            return 1;
    return 0;
}

int sound_mods_has_tune(void)
{
    int i;

    for (i = 0; i < cl_data_audio_sound_count; i++)
        if (live_of(i) != NULL && live_of(i)->now.is_ui && live_of(i)->now.is_music)
            return 1;
    return 0;
}

int sound_mods_has_music(void)
{
    int i;

    for (i = 0; i < cl_data_audio_sound_count; i++)
        if (live_of(i) != NULL && is_music(live_of(i)))
            return 1;
    return 0;
}

/* The volume for OpenAL. */
static float source_gain(const Live *l)
{
    return fminf(l->gain / l->loud, 1.0f) * (!is_music(l) ? (is_ui(l) ? sound_shares.ui : sound_shares.rest) : l->now.in_head ? sound_shares.music : sound_shares.world_music);
}

/* Give a source the volume and the pitch for the place of the player now. */
static void set_source(unsigned source, Live *l)
{
    const float before = l->heard, pitch = pitch_of(l);
    float gain;

    l->gain = volume_of(l);
    gain = source_gain(l);
    alSourcef(source, AL_GAIN, fminf(gain, 1.0f));
    alSourcef(source, AL_PITCH, pitch);
    /* The log has the volume at the ear, and the source has the one for its louder copy. */
    l->heard = gain * l->loud;
    if (l->heard != before)
        sound_log_change(source, l->heard, pitch);
}

/* Start a sound. Return its number (Live.order), or 0. */
static unsigned start(const SoundHold *now, int held)
{
    const int sound = now->sound;
    const SoundRecord *record = record_of(sound);
    const Louder *copy;
    Live next = {0};
    float wanted;
    SoundStart begin = {0};
    int slot, index, file, streams;

    next.now = *now;
    next.now.in_head = now->in_head || !record->positional;
    next.held = held;
    next.loud = 1.0f;
    next.gain = volume_of(&next);
    next.order = ++orders;
    if (!(next.gain > SILENT))
        return 0;
    wanted = held ? next.gain * HOLD_MARGIN : next.gain;
    if (!copies_ok(sound, record->max_instances, wanted) || !make_room(record->priority, wanted)) {
        /* One that goes on asks again in the next frame, so it is not lost. */
        stats.dropped += !held;
        return 0;
    }
    file = held ? number_of_file(sound, now->file) : pick_file(sound);
    slot = free_live();
    if (file < 0 || slot < 0)
        return 0;
    streams = wav_info(file)->streams;
    begin.stereo = next.now.in_head && wav_info(file)->channels == 2;
    copy = louder_of(file, begin.stereo);
    /* A sound for a place can play in the head too, such as the one of a status. Its louder copy has one channel. */
    if (begin.stereo && copy == NULL && louder_of(file, 0) != NULL) {
        begin.stereo = 0;
        copy = louder_of(file, 0);
    }
    if (copy != NULL && copy->ready)
        next.loud = copy->loud;
    begin.buffer = file;
    begin.copy = next.loud > 1.0f ? copy->buffer : begin.stereo ? wav_stereo_buffer(file) : 0;
    begin.loud = next.loud;
    begin.position = next.now.in_head ? NULL : &next.now.place;
    begin.gain = fminf(source_gain(&next), 1.0f);
    begin.pitch = pitch_of(&next);
    begin.looping = held && now->looping;
    begin.seconds = now->seconds;
    /* A stream knows the part of its file that repeats. */
    if (begin.looping && !streams && wav_info(file)->seconds > 0.0f)
        begin.seconds = fmodf(now->seconds, wav_info(file)->seconds);
    index = createsound_mod(&begin);
    if (index < 0)
        return 0;
    next.heard = source_gain(&next) * next.loud;
    live[slot] = next;
    cl_data_audio_sounds[index].mod = slot + 1;
    sound_log_change(cl_data_audio_sounds[index].source, next.heard, begin.pitch);
    stats.started++;
    return next.order;
}

static void start_once(int sound, const vec3 *place, float volume, float pitch, int ui, int music)
{
    SoundHold now = {0};

    now.is_ui = ui;
    now.is_music = music;
    now.sound = sound;
    now.in_head = place == NULL;
    if (place != NULL)
        now.place = *place;
    now.volume = volume;
    now.pitch = pitch;
    start(&now, 0);
}

/* The place in the list of the sounds of one that goes on, or -1. */
static int held_index(unsigned held)
{
    int i;

    for (i = 0; held != 0 && i < cl_data_audio_sound_count; i++)
        if (live_of(i) != NULL && live_of(i)->order == held)
            return i;
    return -1;
}

int sound_mods_is_held(unsigned held)
{
    return held_index(held) >= 0;
}

void sound_mods_over(const AudioSound *sound)
{
    if (sound->mod == 0)
        return;
    over[over_next] = live[sound->mod - 1].order;
    over_next = (over_next + 1) % OVER_MAX;
}

int sound_mods_is_over(unsigned held)
{
    int i;

    for (i = 0; held != 0 && i < OVER_MAX; i++)
        if (over[i] == held)
            return 1;
    return 0;
}

float sound_mods_position(unsigned held)
{
    const int index = held_index(held);
    float seconds;
    int samples = 0;

    if (index < 0)
        return -1.0f;
    seconds = sound_stream_seconds(cl_data_audio_sounds[index].source);
    if (seconds >= 0.0f)
        return seconds;
    alGetSourcei(cl_data_audio_sounds[index].source, AL_SAMPLE_OFFSET, &samples);
    return (float)samples / (float)wav_info(cl_data_audio_sounds[index].buffer)->rate;
}

void sound_mods_drop(unsigned held)
{
    const int index = held_index(held);

    if (index >= 0)
        deletesound(index);
}

unsigned sound_mods_hold(unsigned held, const SoundHold *hold)
{
    const int index = held_index(held);
    Live *l = index >= 0 ? live_of(index) : NULL;
    unsigned source;
    vec3 speed;

    if (l == NULL)
        return start(hold, 1);
    source = cl_data_audio_sounds[index].source;
    l->now = *hold;
    l->now.in_head = hold->in_head || !record_of(hold->sound)->positional;
    if (!(volume_of(l) > SILENT)) {
        deletesound(index);
        return 0;
    }
    if (!l->now.in_head) {
        scalevector(&speed, &hold->vel, TICKS_PER_SECOND);
        alSourcefv(source, AL_POSITION, (float *)&hold->place);
        alSourcefv(source, AL_VELOCITY, &speed.x);
        sound_log_place(source, &hold->place);
    }
    return held;
}

static float pitch_by_chance(int sound)
{
    const SoundRecord *record = record_of(sound);

    return mod_range_at(&record->pitch, seed_now != 0 && record->sync ? sound_mods_shared_chance(sound, seed_now, 0, 1) : effect_chance());
}

void sound_mods_play_ui(int sound, float volume, float pitch, int music)
{
    if (sound >= 0 && cl_data_audio_enabled != 0 && sound_mods_condition(sound))
        start_once(sound, NULL, volume, pitch * pitch_by_chance(sound), 1, music);
}

void sound_mods_play(int sound, const vec3 *place, float volume, float pitch)
{
    const SoundRecord *record;
    Wait *wait;
    float ticks;

    if (sound < 0 || cl_data_audio_enabled == 0 || !sound_mods_condition(sound))
        return;
    record = record_of(sound);
    pitch *= pitch_by_chance(sound);
    ticks = place != NULL && record->speed_of_sound > 0.0f ? vectordistance(place, &cl_data_audio_camera.pos) / record->speed_of_sound : 0.0f;
    if (!(ticks >= 1.0f)) {
        start_once(sound, place, volume, pitch, 0, 0);
        return;
    }
    if (wait_count == WAITS_MAX || ticks > (float)WAIT_MOST) {
        stats.dropped++;
        return;
    }
    wait = &waits[wait_count++];
    wait->sound = sound;
    wait->seed = seed_now;
    wait->ticks = (int)ticks;
    wait->place = *place;
    wait->volume = volume;
    wait->pitch = pitch;
}

void sound_mods_tick(void)
{
    int i = 0;

    while (i < wait_count) {
        const Wait wait = waits[i];

        if (wait.ticks > 1) {
            waits[i++].ticks--;
            continue;
        }
        waits[i] = waits[--wait_count];
        seed_now = wait.seed;
        start_once(wait.sound, &wait.place, wait.volume, wait.pitch, 0, 0);
        seed_now = 0;
    }
}

void sound_mods_update(void)
{
    int i;

    for (i = 0; i < cl_data_audio_sound_count; i++) {
        Live *l = live_of(i);

        if (l != NULL)
            set_source(cl_data_audio_sounds[i].source, l);
    }
}

SoundModsStats sound_mods_stats(void)
{
    stats.waiting = (unsigned)wait_count;
    return stats;
}
