/* The sounds of the mods.
 *
 * OpenAL has few sources, so two rules say who plays. A sound has a most number of copies, and a new copy takes the place of the quietest one when it
 * is not quieter itself. When every source plays, the sound with the lowest priority stops first, and between two with the same priority the
 * quieter one. A sound that nobody can hear never starts.
 *
 * The game computes the volume for the distance and not OpenAL, because OpenAL knows only one curve. Each frame gives each source its volume again,
 * so a player who runs away hears the curve. A volume above 1 needs a louder copy of the file: OpenAL cuts the volume of a source at 1.
 */
#include "audio/sound_mods.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "actions.h"
#include "asset_registry.h"
#include "assets.h"
#include "audio/sound.h"
#include "audio/sound_create.h"
#include "audio/sound_log.h"
#include "audio/wav.h"
#include "client.h"
#include "effect_mods.h"
#include "mod_files.h"
#include "render/effect_parts.h"
#include "setup/registry_reload.h"
#include "sr_runtime.h"
#include "system_libs.h"
#include "vectors.h"

enum { WAITS_MAX = 256, LOUDER_MAX = 512, LIVE_MAX = 256, WAIT_MOST = 60 * 60, AL_GAIN = 0x100a, AL_PITCH = 0x1003 };

/* Below this volume a sound is silent. */
#define SILENT 0.0005f
#define PITCH_MOST 4.0f
#define PITCH_LEAST 0.05f

typedef struct Loaded {
    int files[SOUND_FILES_MAX], count;
    int last; /* the place of the file that played last, or -1 */
    Condition condition;
} Loaded;

/* A sound that plays now. AudioSound.mod is its place + 1. */
typedef struct Live {
    int sound;
    int in_head;
    vec3 place;
    float volume, pitch; /* on top of the ones of the record */
    float loud;          /* the volume of the copy of the file that plays */
    float gain;          /* the last volume of the source */
    unsigned order;
} Live;

typedef struct Wait {
    int sound, ticks;
    vec3 place;
    float volume, pitch;
} Wait;

/* A copy of a file with louder samples. */
typedef struct Louder {
    int file;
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
        l->last = -1;
        if (entry == NULL)
            continue;
        for (at = entry->record.file; l->count < SOUND_FILES_MAX && mod_list_next(&at, ref, sizeof ref);) {
            const int file = file_number(entry->mod, ref);

            if (file >= 0)
                l->files[l->count++] = file;
        }
        condition_read(entry->record.condition, &l->condition, NULL, 0);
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

static Louder *louder_of(int file)
{
    int i;

    for (i = 0; i < louder_count; i++)
        if (louder[i].file == file)
            return &louder[i];
    return NULL;
}

static void expect_file(int file, float volume)
{
    Louder *l = louder_of(file);

    if (l == NULL && louder_count < LOUDER_MAX) {
        l = &louder[louder_count++];
        l->file = file;
        l->loud = 1.0f;
    }
    if (l != NULL && volume > l->loud)
        l->loud = fminf(volume, SOUND_VOLUME_MAX);
}

/* The largest volume that a sound has at any distance. */
static float loudest(const SoundRecord *record)
{
    const ModPairs *by = &record->volume_by.by[MOD_INPUT_DISTANCE];
    float most = by->count > 0 ? 0.0f : 1.0f;
    int i;

    for (i = 0; i < by->count; i++)
        most = fmaxf(most, by->out[i]);
    return record->volume * most;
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
        expect_file(sound - SOUND_MODS_FILES, volume);
    else
        for (i = 0; i < loaded[sound].count; i++)
            expect_file(loaded[sound].files[i], volume);
}

void sound_mods_load_louder(void)
{
    int i;

    if (cl_data_audio_enabled == 0)
        return;
    for (i = 0; i < louder_count; i++) {
        if (louder[i].buffer == 0)
            alGenBuffers(1, &louder[i].buffer);
        louder[i].ready = wav_load_louder(louder[i].file, louder[i].loud, louder[i].buffer);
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
    return l->in_head ? 0.0f : vectordistance(&l->place, &cl_data_audio_camera.pos);
}

static float volume_of(const Live *l)
{
    const SoundRecord *record = record_of(l->sound);

    return (l->in_head ? record->volume : sound_volume_at(record, distance_of(l))) * l->volume;
}

static float pitch_of(const Live *l)
{
    const float by = mod_pairs_at(&record_of(l->sound)->pitch_by.by[MOD_INPUT_DISTANCE], distance_of(l), 1.0f);

    return fminf(fmaxf(l->pitch * by, PITCH_LEAST), PITCH_MOST);
}

/* The sound of a mod that stops first, or -1: the lowest priority, then the lowest volume, then the oldest one. With a "sound" only its copies count. */
static int weakest(int sound)
{
    int i, found = -1;

    for (i = 0; i < cl_data_audio_sound_count; i++) {
        const Live *l = live_of(i), *best = found >= 0 ? live_of(found) : NULL;
        int first;

        if (l == NULL || (sound >= 0 && l->sound != sound))
            continue;
        first = best == NULL ? -1 : record_of(l->sound)->priority - record_of(best->sound)->priority;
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
        const int other = record_of(live_of(out)->sound)->priority;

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
        count += live_of(i) != NULL && live_of(i)->sound == sound;
    if (count < most)
        return 1;
    out = weakest(sound);
    if (live_of(out)->gain > gain)
        return 0;
    deletesound(out);
    return 1;
}

/* Take one of the files by chance, and not the one of the last time. */
static int pick_file(int sound)
{
    Loaded *l;
    int pick;

    if (sound >= SOUND_MODS_FILES)
        return sound - SOUND_MODS_FILES;
    l = &loaded[sound];
    if (l->count == 0)
        return -1;
    if (l->count == 1 || l->last < 0) {
        pick = (int)(effect_chance() * (float)l->count);
    } else {
        pick = (int)(effect_chance() * (float)(l->count - 1));
        pick += pick >= l->last;
    }
    l->last = pick;
    return l->files[pick];
}

static int condition_ok(int sound)
{
    const int player = cl_data_audio_camera.player;

    if (sound >= SOUND_MODS_FILES || loaded[sound].condition.count == 0)
        return 1;
    return player != -1 && sr_players[player].human_id != -1 && actions_condition_true(&loaded[sound].condition, sr_players[player].human_id, -1, -1);
}

/* Give a source the volume and the pitch for the place of the player now. */
static void set_source(unsigned source, Live *l)
{
    const float before = l->gain, pitch = pitch_of(l);

    l->gain = volume_of(l);
    alSourcef(source, AL_GAIN, fminf(l->gain / l->loud, 1.0f));
    alSourcef(source, AL_PITCH, pitch);
    if (l->gain != before)
        sound_log_change(source, l->gain, pitch);
}

static void start(int sound, const vec3 *place, float volume, float pitch)
{
    const SoundRecord *record = record_of(sound);
    const Louder *copy;
    Live next = {0};
    int slot, index, file;

    next.sound = sound;
    next.in_head = place == NULL || !record->positional;
    if (place != NULL)
        next.place = *place;
    next.volume = volume;
    next.pitch = pitch;
    next.loud = 1.0f;
    next.gain = volume_of(&next);
    next.order = ++orders;
    if (!(next.gain > SILENT))
        return;
    if (!copies_ok(sound, record->max_instances, next.gain) || !make_room(record->priority, next.gain)) {
        stats.dropped++;
        return;
    }
    file = pick_file(sound);
    slot = free_live();
    if (file < 0 || slot < 0)
        return;
    copy = louder_of(file);
    if (copy != NULL && copy->ready)
        next.loud = copy->loud;
    index = createsound_mod(file, next.loud > 1.0f ? copy->buffer : 0, next.in_head ? NULL : &next.place, fminf(next.gain / next.loud, 1.0f), pitch_of(&next));
    if (index < 0)
        return;
    live[slot] = next;
    cl_data_audio_sounds[index].mod = slot + 1;
    /* The log has the volume at the ear, and the source has the one for its louder copy. */
    sound_log_change(cl_data_audio_sounds[index].source, next.gain, pitch_of(&next));
    stats.started++;
}

void sound_mods_play(int sound, const vec3 *place, float volume, float pitch)
{
    const SoundRecord *record;
    Wait *wait;
    float ticks;

    if (sound < 0 || cl_data_audio_enabled == 0 || !condition_ok(sound))
        return;
    record = record_of(sound);
    pitch *= mod_range_at(&record->pitch, effect_chance());
    ticks = place != NULL && record->speed_of_sound > 0.0f ? vectordistance(place, &cl_data_audio_camera.pos) / record->speed_of_sound : 0.0f;
    if (!(ticks >= 1.0f)) {
        start(sound, place, volume, pitch);
        return;
    }
    if (wait_count == WAITS_MAX || ticks > (float)WAIT_MOST) {
        stats.dropped++;
        return;
    }
    wait = &waits[wait_count++];
    wait->sound = sound;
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
        start(wait.sound, &wait.place, wait.volume, wait.pitch);
    }
}

void sound_mods_update(void)
{
    int i;

    for (i = 0; i < cl_data_audio_sound_count; i++) {
        Live *l = live_of(i);

        if (l != NULL && !l->in_head)
            set_source(cl_data_audio_sounds[i].source, l);
    }
}

SoundModsStats sound_mods_stats(void)
{
    stats.waiting = (unsigned)wait_count;
    return stats;
}
