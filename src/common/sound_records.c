/* The keys of a sound. See sound_records.h. */
#include "sound_records.h"

#include <stdio.h>
#include <string.h>

#include "mod_parts.h"

#define FIELD(f) offsetof(SoundRecord, f), sizeof(((SoundRecord *)0)->f)
#define PITCH_MIN 0.25
#define PITCH_MAX 4
#define SOUND_FADE_MAX (60 * 60)          /* one minute */
#define SOUND_INTERVAL_MAX (60 * 60 * 60) /* one hour */

static const char *const priority_words[] = {"low", "normal", "high", NULL};
static const char *const transition_words[] = {"now", "beat", "bar", "end", NULL};
static const char *const category_words[] = {"world", "ambient", "ui", "music", "voice", NULL};

static int read_volume_by(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)name;
    return mod_inputs_read(field, part, value, 0, SOUND_VOLUME_MAX, why, why_size);
}

static int read_pitch_by(void *field, const char *name, const char *part, const char *value, char *why, size_t why_size)
{
    (void)name;
    return mod_inputs_read(field, part, value, PITCH_MIN, PITCH_MAX, why, why_size);
}

/* The standard values are the ones of sound_record_usual. */
static const ModKey own[] = {
    {"file", MOD_KEY_FILES, MOD_UNIT_NONE, FIELD(file), .max = SOUND_FILES_MAX, .flags = MOD_KEY_NEEDED, .target = MOD_TARGET_SOUND,
     .help = "The WAV or OGG file, mono or stereo. With more than one, shuffle says which one plays next"},
    {"shuffle", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(shuffle), .standard = "true", .help = "With more than one file: true takes one by chance, and never the same one two times in a row. false plays them in their order"},
    {"volume", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(volume), .min = 0, .max = SOUND_VOLUME_MAX, .standard = "1", .help = "How loud it is. 1 is the file as it is, and above 1 is louder"},
    {"pitch", MOD_KEY_RANGE, MOD_UNIT_NONE, FIELD(pitch), .min = PITCH_MIN, .max = PITCH_MAX, .standard = "1",
     .help = "How high it sounds. A range such as 0.9..1.1 keeps a sound that comes often from being boring"},
    {"min_distance", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(min_distance), .min = 0.01, .max = 1024, .standard = "10m", .help = "Up to here it has its full volume, and then it fades"},
    {"max_distance", MOD_KEY_NUMBER, MOD_UNIT_LENGTH, FIELD(max_distance), .min = 0.1, .max = 8192, .standard = "512m",
     .help = "From here on nobody hears it. With volume_by_distance and no key it is the last distance there"},
    {"max_instances", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(max_instances), .min = 1, .max = 32, .standard = "8", .help = "How many of it play at one time. The quietest one stops for a louder one"},
    {"priority", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(priority), .words = priority_words, .standard = "normal", .help = "Which sound stays when too many play"},
    {"category", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(category), .words = category_words, .standard = "world", .help = "The kind of the sound, for the volume in the options of the player"},
    {"positional", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(positional), .standard = "true", .help = "With false it has no place and no distance, as a sound of a menu"},
    {"speed_of_sound", MOD_KEY_NUMBER, MOD_UNIT_SPEED, FIELD(speed_of_sound), .min = 0, .max = 10000.0 / 60.0, .standard = "0",
     .help = "With 343m/s a far player hears it later. With 0 everyone hears it at once"},
    {"condition", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(condition), .read = condition_read_key, .expected = "a condition such as health<20 or in_vehicle",
     .help = "The sound plays only when this is true for the player who hears it"},
    {"volume_by_<input>", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(volume_by), .read = read_volume_by, .expected = MOD_PAIRS_EXPECTED,
     .help = "The volume for each value of the input, on top of volume. volume_by_distance takes the place of min_distance"},
    {"pitch_by_<input>", MOD_KEY_CUSTOM, MOD_UNIT_NONE, FIELD(pitch_by), .read = read_pitch_by, .expected = MOD_PAIRS_EXPECTED,
     .help = "The pitch for each value of the input, on top of pitch"},
    {"fade_in", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(fade_in), .min = 0, .max = SOUND_FADE_MAX, .standard = "0", .help = "In loop.<state>: how long it takes to its full volume when the state starts"},
    {"fade_out", MOD_KEY_TIME, MOD_UNIT_TIME, FIELD(fade_out), .min = 0, .max = SOUND_FADE_MAX, .standard = "0", .help = "In loop.<state>: how long it takes to silence when the state ends"},
    {"interval", MOD_KEY_RANGE, MOD_UNIT_TIME, FIELD(interval), .min = 0, .max = SOUND_INTERVAL_MAX, .standard = "0",
     .help = "In loop.<state>: the pause between two plays, such as 10s..30s. With 0 the file goes on with no pause"},
    {"sync", MOD_KEY_BOOL, MOD_UNIT_NONE, FIELD(sync), .standard = "false",
     .help = "With true all the players hear the same file, and in loop.<state> they hear the same moment of it. A player who joins later hears it from there"},
    {"bpm", MOD_KEY_NUMBER, MOD_UNIT_NONE, FIELD(bpm), .min = 20, .max = 999, .help = "The beats of the music in one minute. The first beat is at the start of the file. transition=beat and transition=bar need it"},
    {"bar_beats", MOD_KEY_WHOLE, MOD_UNIT_NONE, FIELD(bar_beats), .min = 1, .max = 64, .standard = "4", .help = "How many beats a bar has"},
    {"transition", MOD_KEY_CHOICE, MOD_UNIT_NONE, FIELD(transition), .words = transition_words, .standard = "now",
     .help = "When this music makes place for the next one: at once (now), at its next beat, at its next bar, or at the end of its file (end)"},
    {"outro", MOD_KEY_FILE, MOD_UNIT_NONE, FIELD(outro), .flags = MOD_KEY_RECORD, .target = MOD_TARGET_SOUND,
     .help = "A sound or a file that plays one time when this one ends, because its state or its condition ends. The next music waits for its end. A plain file takes bpm, bar_beats and transition from here"},
};

static const ModKeyGroup groups[] = {{own, MOD_COUNT(own), 0}};

/* A client knows only what its own player knows. */
static int condition_ok(const SoundRecord *s, char *why, size_t why_size)
{
    static const ConditionValue known[] = {CONDITION_ON_FOOT, CONDITION_IN_VEHICLE, CONDITION_DRIVER, CONDITION_BLEEDING, CONDITION_DEAD, CONDITION_FULL_HEALTH, CONDITION_HEALTH, CONDITION_SPEED,
                                           CONDITION_COMBAT, CONDITION_SPECTATOR, CONDITION_ROUND_TIME, CONDITION_HOUR, CONDITION_NIGHT};
    Condition condition;
    int i, k;

    if (!condition_read(s->condition, &condition, why, why_size))
        return 0;
    for (i = 0; i < condition.count; i++) {
        for (k = 0; k < MOD_COUNT(known) && known[k] != condition.terms[i].value; k++)
            ;
        if (k == MOD_COUNT(known) || condition.terms[i].who != CONDITION_USER) {
            message_invalid(why, why_size, "condition", s->condition, "a condition with on_foot, in_vehicle, driver, bleeding, dead, full_health, health, speed, combat, spectator, round_time, hour or night");
            return 0;
        }
    }
    return 1;
}

static int finish(void *data, const ModSeen *seen, char *why, size_t why_size)
{
    static const char *const of_music[] = {"bpm", "bar_beats", "transition", "outro"};
    static const char *const of_place[] = {"min_distance", "max_distance", "speed_of_sound"};
    SoundRecord *s = data;
    const ModPairs *by = &s->volume_by.by[MOD_INPUT_DISTANCE];
    int i;

    if (!condition_ok(s, why, why_size))
        return 0;
    for (i = 0; s->category != SOUND_MUSIC && i < MOD_COUNT(of_music); i++)
        if (mod_seen(seen, of_music[i])) {
            snprintf(why, why_size, "%s: requires category=music", of_music[i]);
            return 0;
        }
    if ((s->transition == SOUND_AT_BEAT || s->transition == SOUND_AT_BAR) && !(s->bpm > 0.0f)) {
        snprintf(why, why_size, "transition=%s: requires bpm", transition_words[s->transition]);
        return 0;
    }
    for (i = 0; !s->positional && i < MOD_COUNT(of_place); i++)
        if (mod_seen(seen, of_place[i])) {
            snprintf(why, why_size, "%s: cannot be used with positional=false", of_place[i]);
            return 0;
        }
    if (!s->positional && (by->count > 0 || s->pitch_by.by[MOD_INPUT_DISTANCE].count > 0)) {
        snprintf(why, why_size, "%s_by_distance: cannot be used with positional=false", by->count > 0 ? "volume" : "pitch");
        return 0;
    }
    if (by->count > 0 && mod_seen(seen, "min_distance")) {
        snprintf(why, why_size, "min_distance: cannot be used with volume_by_distance");
        return 0;
    }
    if (by->count > 0 && !mod_seen(seen, "max_distance") && by->in[by->count - 1] > 0.0f)
        s->max_distance = by->in[by->count - 1];
    if (by->count == 0 && s->max_distance <= s->min_distance) {
        snprintf(why, why_size, "max_distance: must be more than min_distance");
        return 0;
    }
    return 1;
}

const ModType mod_type_sound = {
    .name = "sound", .record_size = sizeof(SoundRecord), .max_sections = 512, .max_records = SOUND_CATALOG_MAX, .first_number = SOUND_WIRE_MODS,
    .groups = groups, .group_count = MOD_COUNT(groups), .finish = finish,
    .help = "How a file sounds: how loud, how far and how often",
};

void sound_record_usual(SoundRecord *sound)
{
    memset(sound, 0, sizeof *sound);
    sound->volume = 1.0f;
    sound->pitch.low = sound->pitch.high = 1.0f;
    sound->min_distance = SOUND_MIN_DISTANCE;
    sound->max_distance = SOUND_MAX_DISTANCE;
    sound->max_instances = SOUND_INSTANCES;
    sound->priority = SOUND_NORMAL;
    sound->positional = 1;
    sound->shuffle = 1;
    sound->bar_beats = 4;
}

/* A sound in the open loses half of its pressure for two times the distance. The window takes the rest to 0 at the last distance with no step that
 * an ear can hear, and it changes almost nothing before the half of that distance. */
float sound_volume_at(const SoundRecord *sound, float distance)
{
    const ModPairs *by = &sound->volume_by.by[MOD_INPUT_DISTANCE];
    float part, window;

    if (!sound->positional)
        return sound->volume;
    if (!(distance < sound->max_distance))
        return 0.0f;
    if (by->count > 0)
        return sound->volume * mod_pairs_at(by, distance, 1.0f);
    if (distance <= sound->min_distance)
        return sound->volume;
    part = (distance - sound->min_distance) / (sound->max_distance - sound->min_distance);
    window = 1.0f - part * part * part * part;
    return sound->volume * sound->min_distance / distance * window * window;
}
