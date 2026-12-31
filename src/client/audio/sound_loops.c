/* The sounds that go on while a thing is in a state: the engine of a car, a radio in a hand, the noise of a bar, the music of a round.
 *
 * Each tick this file looks at the things of the world and makes the list of the sounds that must go on. The list has an order (Loop.key), so the
 * new list and the old one go side by side: a sound in both goes on, a new one starts, and one that is only in the old list fades out. The server
 * sends nothing for this, because a client knows the state of each thing already.
 *
 * A sound in the list does not have a source all the time. sound_mods.c gives it one only while the player can hear it. The list knows which file of
 * the sound plays and how far it is, so a song goes on in silence and comes back at the right place.
 *
 * Only one music plays in the head of the player at a time (find_music). The other ones fade out and wait. A music that must stop goes on to the
 * place of its key "transition", such as the next bar, and the new one waits for it. Between the two the "outro" of the old one can play. The places
 * come from the time in the file (Loop.at), so it follows the real place of the source.
 *
 * A sound with "sync" does not count its own time. All its files and pauses come from the ticks of the server and from numbers that each player can
 * compute (follow_ticks), so all the players hear the same without a packet.
 */
#include "audio/sound_loops.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "audio/sound.h"
#include "audio/sound_mods.h"
#include "audio/ui_sounds.h"
#include "client.h"
#include "item_containers.h"
#include "item_mods.h"
#include "map_places.h"
#include "mission_mods.h"
#include "prop_mods.h"
#include "props.h"
#include "render/effect_parts.h"
#include "render/status_view.h"
#include "sr_runtime.h"
#include "statuses.h"
#include "system_libs.h"
#include "textures/prop_clips.h"
#include "vectors.h"
#include "vehicle_mods.h"

enum { LOOPS_MAX = 4096, HANDS = 2, NO_KEY = -1 };

/* The slip of the tires where the game starts its own sound. */
#define SLIP_LEAST 0.125f
#define TICKS_PER_SECOND 60.0f
#define FRESH_SECONDS 1.0f /* a server sends the things around the player in the first second */
#define FRAME_MOST 1.0f     /* a longer frame counts as this many seconds */
#define HALF_PI 1.5707963f
#define SECONDS_PER_TICK 0.016 /* of the game */
#define SYNC_SLIP 0.5f      /* a sound with sync that is this many seconds wrong starts again at the right place */
#define SMALL_SLIP 0.2f     /* a smaller difference to the source goes away with time, because OpenAL tells its place in steps */
#define SLIP_PART 0.1f
#define ROUND_MINUTE 3600   /* ticks */
#define PACKET_TICKS 120
#define PHASE_LOBBY 1
#define PHASE_ROUND 2
#define LATE_SECONDS 0.03f /* a music that begins later than this skips its first part. Before it, the start of the file matters more */
#define GAMETYPE_WORLD 4

typedef struct StateSounds {
    int count; /* NO_KEY: the record has no such key */
    int sounds[LOOK_LOOP_SOUNDS];
} StateSounds;

/* The sounds of one type of thing. */
typedef struct TypeSounds {
    StateSounds states[ENTITY_STATE_COUNT];
} TypeSounds;

/* The places of the locations with a sound. */
typedef struct SoundPlace {
    int location, type;
    MapPlace place;
} SoundPlace;

/* In the order of the scan. */
typedef enum LoopKind { LOOP_OBJECT, LOOP_ITEM, LOOP_STATUS, LOOP_MISSION, LOOP_PLACE, LOOP_LOCATION, LOOP_UI } LoopKind;

typedef struct Loop {
    unsigned key; /* the kind, the number of the thing, the state and the place in its list. The list is in this order */
    int sound;
    int type;       /* of the thing. A new thing can get the number of an old one */
    int is_on;      /* 1: the thing is in the state */
    float level;    /* 0 to 1, of the fade */
    int is_music;   /* 1: one of the music in the head of the player */
    int file;       /* which file of the sound */
    float at;       /* the seconds into that file */
    float pause;    /* the ticks to the next play, for a sound with an interval */
    float pitch;    /* by chance, for as long as it goes on */
    unsigned held;  /* of sound_mods_hold, or 0 */
    /* For a music. */
    int plays;      /* 1: it is the music now, also while it waits for the end of its bar */
    int began;      /* 1: the player heard it, or another one of its key. Before that its time stands still */
    int passed;     /* 1: it came to the place of its transition in this frame */
    float past;     /* the seconds after that place */
    /* For a sound with sync. */
    int turn;       /* how many files came before this one */
    double turn_at; /* the seconds from the start of the first one to the start of this one */
    int epoch;      /* the tick of that start */
    SoundHold hold;
} Loop;

/* The beat of a music, and when it can stop. */
typedef struct Rhythm {
    float bpm;
    int bar_beats, transition;
} Rhythm;

static TypeSounds *types; /* the first one is not used, so 0 means none */
static int type_count, type_room;
static short item_types[SR_ITEMTYPE_CAPACITY], object_types[SR_OBJECTTYPE_CAPACITY], status_types[STATUS_MAX + 1];
static short *location_types; /* one for each location */
static int location_count;
static int ui_types[ENTITY_STATE_COUNT];
static short mission_types[MISSION_MAX + MISSIONS_OF_GAME + 1];
static SoundPlace *places;
static int place_count, place_room;
static unsigned places_version;

static Loop lists[2][LOOPS_MAX];
static Loop *loops = lists[0], *next_loops = lists[1];
static int loop_count, next_count, old_place;
static int ticks_done, was_running = -1;
static float fresh; /* seconds. The things that come in this time were there before the player */
static double clock_before;
static Loop outro;           /* it plays when outro.sound is not 0 and outro.level is above 0 */
static int outro_on;
static float outro_past;     /* the seconds after its end, in the frame when it ends */
static int outro_is_over;    /* 1: its source came to the end of the file, so it does not start again */
static Loop outro_of;        /* the music that it ends */
static int phase_now = -1, phase_tick; /* the part of the round, and the tick when it began */

/* ---- the records ---- */

/* The number of the sounds of a record, or 0 when it has none. */
static short add_type(const char *mod, const LookLoops *look)
{
    TypeSounds *t;
    int s;

    if (look->count == 0)
        return 0;
    if (type_count + 1 >= type_room) {
        TypeSounds *more = realloc(types, (size_t)(type_room + 64) * sizeof *more);

        if (more == NULL)
            return 0;
        types = more;
        type_room += 64;
    }
    t = &types[++type_count];
    for (s = 0; s < ENTITY_STATE_COUNT; s++) {
        StateSounds *state = &t->states[s];
        const char *names = entity_look_loop(look, (EntityState)s);
        char ref[MOD_REF_SIZE];

        state->count = names != NULL ? 0 : NO_KEY;
        while (names != NULL && state->count < LOOK_LOOP_SOUNDS && mod_list_next(&names, ref, sizeof ref)) {
            const int sound = sound_mods_find(mod, ref);

            if (sound >= 0)
                state->sounds[state->count++] = sound;
        }
    }
    return (short)type_count;
}

/* Stop everything. The records stay. */
static void stop(void)
{
    int i;

    for (i = 0; i < loop_count; i++)
        sound_mods_drop(loops[i].held);
    loop_count = 0;
    sound_mods_drop(outro.held);
    memset(&outro, 0, sizeof outro);
    outro_on = 0;
    phase_now = -1;
    fresh = FRESH_SECONDS;
}

void sound_loops_clear(void)
{
    stop();
    type_count = place_count = location_count = 0;
    memset(item_types, 0, sizeof item_types);
    memset(object_types, 0, sizeof object_types);
    memset(status_types, 0, sizeof status_types);
    memset(ui_types, 0, sizeof ui_types);
    memset(mission_types, 0, sizeof mission_types);
}

/* Find the places of the locations again, on a new map. */
static void read_places(void)
{
    int n, i;

    place_count = 0;
    places_version = map_places_version();
    for (n = 0; n < location_count; n++) {
        MapPlaceList list = {0};

        if (location_types[n] == 0)
            continue;
        map_places_of_location(&list, n);
        for (i = 0; i < list.count; i++) {
            if (place_count == place_room) {
                SoundPlace *more = realloc(places, (size_t)(place_room + 64) * sizeof *more);

                if (more == NULL)
                    break;
                places = more;
                place_room += 64;
            }
            places[place_count].location = n;
            places[place_count].type = location_types[n];
            places[place_count++].place = list.items[i];
        }
        map_places_free(&list);
    }
}

void sound_loops_reload(void)
{
    int i;

    sound_loops_clear();
    for (i = 0; i < SR_ITEMTYPE_CAPACITY; i++)
        if (item_mods_entry(i) != NULL)
            item_types[i] = add_type(item_mods_entry(i)->mod, &item_mods_entry(i)->record.loops);
    for (i = 0; i < CONTENT_PROP_TYPES_BASE; i++)
        if (vehicle_mods_entry(i) != NULL)
            object_types[i] = add_type(vehicle_mods_entry(i)->mod, &vehicle_mods_entry(i)->record.loops);
    for (i = 0; i < CONTENT_NEW_PROP_TYPES; i++)
        if (prop_mods_catalog()->entries[i].mod[0] != 0)
            object_types[CONTENT_PROP_TYPES_BASE + i] = add_type(prop_mods_catalog()->entries[i].mod, &prop_mods_catalog()->entries[i].record.loops);
    for (i = 0; i <= STATUS_MAX; i++)
        if (status_entry(i) != NULL)
            status_types[i] = add_type(status_entry(i)->mod, &status_entry(i)->record.loops);
    for (i = 0; i < (int)(sizeof mission_types / sizeof mission_types[0]); i++) {
        const char *mod = "";
        const MissionRecord *r = mission_mods_record(i, &mod);

        if (r != NULL)
            mission_types[i] = add_type(mod, &r->loops);
    }
    free(location_types);
    location_types = calloc((size_t)map_location_end() + 1, sizeof *location_types);
    location_count = location_types != NULL ? map_location_end() : 0;
    for (i = 0; i < location_count; i++) {
        const char *mod = "";
        const LocationRecord *r = map_location(i, &mod);

        if (r != NULL)
            location_types[i] = add_type(mod, &r->loops);
    }
    for (i = ENTITY_MAIN_MENU; i <= ENTITY_ROUND_END; i++) {
        const char *mod = "";
        const LookLoops *look = ui_catalog_loops(ui_sounds_catalog(), (EntityState)i, &mod);

        if (look != NULL)
            ui_types[i] = add_type(mod, look);
    }
    read_places();
}

int sound_loops_replace(int object_type, EntityState state)
{
    const int type = (unsigned)object_type < SR_OBJECTTYPE_CAPACITY ? object_types[object_type] : 0;

    return type != 0 && types[type].states[state].count != NO_KEY;
}

int sound_loops_count(int *playing)
{
    int i;

    *playing = 0;
    for (i = 0; i < loop_count; i++)
        *playing += loops[i].held != 0;
    return loop_count;
}

/* ---- the list ---- */

static unsigned key_of(LoopKind kind, int index, int state, int place)
{
    return (unsigned)kind << 28 | (unsigned)index << 12 | (unsigned)state << 8 | (unsigned)place;
}

/* A sound of the old list that the world does not ask for any more. It stays until its fade ends. */
static void keep_old(Loop *old)
{
    old->is_on = 0;
    if (next_count < LOOPS_MAX && old->level > 0.0f && (sound_mods_record(old->sound)->fade_out > 0 || old->plays))
        next_loops[next_count++] = *old;
    else
        sound_mods_drop(old->held);
}

/* In ticks. */
static float pause_of(const SoundRecord *record)
{
    return mod_range_at(&record->interval, effect_chance());
}

/* The world asks for a sound. The calls come in the order of the keys. */
static void want(unsigned key, int type, int sound, const SoundHold *hold)
{
    const SoundRecord *record = sound_mods_record(sound);
    Loop *out;

    for (; old_place < loop_count && loops[old_place].key < key; old_place++)
        keep_old(&loops[old_place]);
    if (next_count == LOOPS_MAX)
        return;
    out = &next_loops[next_count++];
    if (old_place < loop_count && loops[old_place].key == key && loops[old_place].sound == sound && loops[old_place].type == type) {
        *out = loops[old_place++];
    } else {
        if (old_place < loop_count && loops[old_place].key == key)
            sound_mods_drop(loops[old_place++].held);
        memset(out, 0, sizeof *out);
        out->key = key;
        out->sound = sound;
        out->type = type;
        out->pitch = mod_range_at(&record->pitch, effect_chance());
        out->file = sound_mods_next_file(sound, -1);
        /* A plain file in the record of the interface is a music too. */
        out->is_music = (hold->in_head || !record->positional) && (record->category == SOUND_MUSIC || (key >> 28 == LOOP_UI && sound >= SOUND_MODS_FILES));
        /* A thing that was there before the player heard it is somewhere in its file, so two of the same kind do not sound as one. */
        if (fresh > 0.0f && record->shuffle && key >> 28 != LOOP_UI) {
            if (record->interval.high > 0.0f)
                out->pause = pause_of(record) * effect_chance();
            else
                out->at = effect_chance() * sound_mods_seconds(sound, out->file);
        }
    }
    out->is_on = 1;
    out->hold = *hold;
    out->hold.sound = sound;
}

static void want_state(LoopKind kind, int index, int type, EntityState state, const SoundHold *hold)
{
    const StateSounds *s = &types[type].states[state];
    int i;

    for (i = 0; i < s->count; i++)
        want(key_of(kind, index, state, i), type, s->sounds[i], hold);
}

/* ---- the world ---- */

static void set_input(SoundHold *hold, ModInput input, float value)
{
    hold->inputs[input] = value;
    hold->known |= 1u << input;
}

static void scan_objects(void)
{
    int i;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        const Object *o = &sr_objects[i];
        const int type = o->active && (unsigned)o->type < SR_OBJECTTYPE_CAPACITY ? object_types[o->type] : 0;
        SoundHold hold = {0}, part;

        if (type == 0)
            continue;
        hold.place = o->pos;
        hold.vel = o->vel;
        set_input(&hold, MOD_INPUT_SPEED, vectorlength(&o->vel));
        if (prop_is(o->type)) {
            want_state(LOOP_OBJECT, i, type, ENTITY_ALWAYS, &hold);
            if (prop_is_open(i))
                want_state(LOOP_OBJECT, i, type, ENTITY_OPEN, &hold);
            if (prop_is_locked(i))
                want_state(LOOP_OBJECT, i, type, ENTITY_LOCKED, &hold);
            continue;
        }
        set_input(&hold, MOD_INPUT_RPM, (float)o->rpm_net);
        set_input(&hold, MOD_INPUT_SLIP, fminf(fmaxf(vehicle_slip(o), 0.0f), 1.0f));
        want_state(LOOP_OBJECT, i, type, ENTITY_ALWAYS, &hold);
        part = hold;
        if (o->rpm_net > 0) {
            vehicle_sound_place(o, 1, &part.place);
            want_state(LOOP_OBJECT, i, type, ENTITY_ENGINE, &part);
        }
        if (hold.inputs[MOD_INPUT_SLIP] > SLIP_LEAST) {
            vehicle_sound_place(o, 0, &part.place);
            want_state(LOOP_OBJECT, i, type, ENTITY_SKID, &part);
        }
    }
}

static void scan_items(void)
{
    int i;

    for (i = 0; i < SR_ITEM_CAPACITY; i++) {
        const Item *it = &sr_items[i];
        const int type = it->active && (unsigned)it->type < SR_ITEMTYPE_CAPACITY ? item_types[it->type] : 0;
        SoundHold hold = {0};

        if (type == 0)
            continue;
        hold.place = it->pos;
        hold.vel = it->vel;
        set_input(&hold, MOD_INPUT_SPEED, vectorlength(&it->vel));
        want_state(LOOP_ITEM, i, type, ENTITY_ALWAYS, &hold);
        if (it->parent_human != -1 && it->parent_slot < HANDS)
            want_state(LOOP_ITEM, i, type, ENTITY_HELD, &hold);
        if (item_container_is_open(it))
            want_state(LOOP_ITEM, i, type, ENTITY_OPEN, &hold);
        if (item_container_is_locked(i))
            want_state(LOOP_ITEM, i, type, ENTITY_LOCKED, &hold);
    }
}

/* What sounds in the head of the player: the own statuses, the missions of the team, and the location where the player is. */
static void scan_player(void)
{
    const int player = cl_data_audio_camera.player, human = player != -1 ? sr_players[player].human_id : -1;
    SoundHold hold = {0}, at = {0};
    int i, before = -1;

    if (player == -1)
        return;
    hold.in_head = 1;
    if (human != -1)
        set_input(&hold, MOD_INPUT_SPEED, vectorlength(&sr_humans[human].vel));
    for (i = 0; i < WIRE_STATUS_SLOTS; i++) {
        const int number = status_view_slot(i), type = (unsigned)number <= STATUS_MAX ? status_types[number] : 0;

        if (type != 0)
            want_state(LOOP_STATUS, i, type, ENTITY_ALWAYS, &hold);
    }
    for (i = 0; i < WIRE_MISSION_SLOTS; i++) {
        const WireMission *mission = mission_told(i);
        const int type = mission != NULL && mission->mission < sizeof mission_types / sizeof mission_types[0] ? mission_types[mission->mission] : 0;

        if (type != 0)
            want_state(LOOP_MISSION, i, type, ENTITY_ACTIVE, &hold);
    }
    for (i = 0; i < place_count; i++) {
        /* A prop that is a place has its own keys. */
        if (places[i].place.kind == MAP_PLACE_PROP)
            continue;
        at.place = places[i].place.pos;
        want_state(LOOP_PLACE, i, places[i].type, ENTITY_ALWAYS, &at);
    }
    /* The places of a location stand side by side in the list. */
    for (i = 0; i < place_count; i++)
        if (places[i].location != before && types[places[i].type].states[ENTITY_INSIDE].count > 0 && map_place_has(&places[i].place, &cl_data_audio_camera.pos)) {
            before = places[i].location;
            want_state(LOOP_LOCATION, before, places[i].type, ENTITY_INSIDE, &hold);
        }
}

/* What the game itself is doing now. */
static void scan_game(void)
{
    static const EntityState phases[] = {ENTITY_STATE_COUNT, ENTITY_LOBBY, ENTITY_ROUND, ENTITY_ROUND_END}; /* in the order of the numbers of the game */
    const unsigned phase = (unsigned)sr_data_game.state;
    const EntityState state = sr_data_game.running == 0 ? ENTITY_MAIN_MENU : phase < sizeof phases / sizeof phases[0] ? phases[phase] : ENTITY_STATE_COUNT;
    SoundHold hold = {0};

    hold.in_head = 1;
    if (state != ENTITY_STATE_COUNT && ui_types[state] != 0)
        want_state(LOOP_UI, 0, ui_types[state], state, &hold);
}

static void scan(void)
{
    Loop *swap = loops;

    if (places_version != map_places_version()) {
        read_places();
        fresh = FRESH_SECONDS;
    }
    next_count = old_place = 0;
    if (sr_data_game.running != 0) {
        scan_objects();
        scan_items();
        scan_player();
    }
    scan_game();
    for (; old_place < loop_count; old_place++)
        keep_old(&loops[old_place]);
    loops = next_loops;
    next_loops = swap;
    loop_count = next_count;
}

/* ---- one music at a time ---- */

/* The size of the smallest place of a location where the player is. */
static float size_here(int location)
{
    float least = INFINITY;
    int i;

    for (i = 0; i < place_count; i++)
        if (places[i].location == location && map_place_has(&places[i].place, &cl_data_audio_camera.pos)) {
            const MapPlace *p = &places[i].place;

            least = fminf(least, p->kind == MAP_PLACE_BOX ? p->width * p->depth : p->radius * p->radius * 2.0f * HALF_PI);
        }
    return least;
}

/* A status is nearer to the player than a mission, a mission than a place, and a small place is nearer than a large one. The round is everywhere. */
static int is_nearer(unsigned a, unsigned b)
{
    static const int ranks[] = {[LOOP_LOCATION] = 2, [LOOP_MISSION] = 3, [LOOP_STATUS] = 4, [LOOP_UI] = 1};
    const int difference = ranks[a >> 28] - ranks[b >> 28];

    if (difference != 0 || a >> 28 != LOOP_LOCATION)
        return difference > 0;
    return size_here((int)(a >> 12 & 0xffff)) < size_here((int)(b >> 12 & 0xffff));
}

/* Which of two sounds of music plays: the one with the higher priority, and between two with the same one the nearer. */
static int is_first(const Loop *a, const Loop *b)
{
    const int more = sound_mods_record(a->sound)->priority - sound_mods_record(b->sound)->priority;

    return more > 0 || (more == 0 && is_nearer(a->key, b->key));
}

/* The music that the world asks for now, or NULL. All the sounds of one key play together. */
static const Loop *find_music(void)
{
    const Loop *best = NULL;
    int i;

    for (i = 0; i < loop_count; i++) {
        const Loop *l = &loops[i];

        if (l->is_on && l->is_music && sound_mods_condition(l->sound) && (best == NULL || is_first(l, best)))
            best = l;
    }
    return best;
}

static unsigned group_of(const Loop *l)
{
    return l->key | 0xffu;
}

/* ---- the fades and the sources ---- */

/* Seconds since the last frame. */
static float frame_seconds(void)
{
    /* The clock of the draw stands still in the main menu when a test runs with a fixed frame time. */
    const double now = sr_data_game.running != 0 ? prop_clips_clock() : SDL_GetTicks() / 1000.0;
    const double passed = now - clock_before;

    clock_before = now;
    return passed > 0.0 ? fminf((float)passed, FRAME_MOST) : 0.0f;
}

/* One that repeats its only file with no pause. The file repeats inside the source. */
static int repeats(const Loop *l)
{
    return !(sound_mods_record(l->sound)->interval.high > 0.0f) && sound_mods_files(l->sound) == 1;
}

/* ---- a sound with sync ---- */

/* The tick when the time of a sound with sync begins. The music of a part of the round begins with the part, and all the others with the first tick of
 * the game, so they go on like a radio. */
static int epoch_of(const Loop *l)
{
    return l->key >> 28 == LOOP_UI ? phase_tick : 0;
}

/* A new part of the round. One who joins in the middle of a round does not see its first tick. The time of a round is in whole minutes, and the
 * lobby before it takes at most one minute, so the clock of the round tells the tick. It is wrong only after a lobby that waited for players. */
static void look_at_phase(void)
{
    const int phase = sr_data_game.state, now = sr_game_ticks, joined = phase_now == -1, clock = sr_game.timer + now;
    int by_clock = clock > 0 ? clock - (clock - 1) / ROUND_MINUTE * ROUND_MINUTE : now;

    if (phase == phase_now && now >= phase_tick)
        return;
    /* The part did not begin after now. */
    if (by_clock > now)
        by_clock -= ROUND_MINUTE;
    phase_now = phase;
    if (phase == PHASE_LOBBY || sr_game.gametype == GAMETYPE_WORLD || (joined && phase != PHASE_ROUND))
        phase_tick = 0;
    /* The first packet of the part comes some ticks late, and not for all players at the same tick. */
    else if (phase == PHASE_ROUND && (joined || now - by_clock < PACKET_TICKS))
        phase_tick = by_clock;
    else
        phase_tick = now;
}

/* What a sound with sync does in a turn: a file, its pitch, and the pause after it in seconds. */
typedef struct Turn {
    int file;
    float pitch, length, pause;
} Turn;

static Turn turn_of(const Loop *l, int turn, int last)
{
    const SoundRecord *record = sound_mods_record(l->sound);
    const unsigned seed = (unsigned)sr_game.round_number;
    Turn t;

    t.file = sound_mods_pick(l->sound, last, sound_mods_shared_chance(l->sound, seed, turn, 0));
    t.pitch = mod_range_at(&record->pitch, sound_mods_shared_chance(l->sound, seed, turn, 1));
    t.length = sound_mods_seconds(l->sound, t.file) / fmaxf(t.pitch, 0.01f);
    t.pause = mod_range_at(&record->interval, sound_mods_shared_chance(l->sound, seed, turn, 2)) / TICKS_PER_SECOND;
    return t;
}

static int follows_ticks(const Loop *l)
{
    return sr_data_game.running != 0 && sound_mods_record(l->sound)->sync && sound_mods_seconds(l->sound, 0) > 0.0f;
}

/* Put a sound with sync where all the players have it. */
static void follow_ticks(Loop *l)
{
    const int epoch = epoch_of(l), now = sr_game_ticks, turn = l->turn;
    const double seconds = (now - epoch) * SECONDS_PER_TICK;
    Turn t;
    float at;

    if (l->turn == 0 || l->epoch != epoch || seconds < l->turn_at) {
        l->turn = 1;
        l->turn_at = 0.0;
        l->file = turn_of(l, 1, -1).file;
        l->epoch = epoch;
    }
    /* The number of the turn starts at 1. The file of the turn is known, so the one before it does not matter. */
    t = turn_of(l, l->turn, -1);
    t.file = l->file;
    t.length = sound_mods_seconds(l->sound, t.file) / fmaxf(t.pitch, 0.01f);
    while (!repeats(l) && seconds - l->turn_at >= (double)t.length + t.pause && t.length + t.pause > 0.001f) {
        l->turn_at += (double)t.length + t.pause;
        l->turn++;
        t = turn_of(l, l->turn, t.file);
    }
    at = (float)(seconds - l->turn_at) * t.pitch;
    if (at < 0.0f)
        at = 0.0f;
    if (l->turn != turn || fabsf(l->at - at) > SYNC_SLIP) {
        sound_mods_drop(l->held);
        l->held = 0;
        l->file = t.file;
        l->at = at;
    }
    l->pitch = t.pitch;
    l->pause = !repeats(l) && at >= sound_mods_seconds(l->sound, l->file) ? 1.0f : 0.0f;
}

/* ---- the rhythm ---- */

static Rhythm rhythm_of(const Loop *l)
{
    const SoundRecord *record = sound_mods_record(l->sound);
    const Rhythm own = {record->bpm, record->bar_beats, record->transition};

    /* An outro with no rhythm of its own has the one of its music. */
    if (l == &outro && !(own.bpm > 0.0f) && own.transition == SOUND_NOW) {
        const SoundRecord *before = sound_mods_record(outro_of.sound);
        const Rhythm its = {before->bpm, before->bar_beats, before->transition};

        return its;
    }
    return own;
}

/* Where a time is in the file, and how many times the file started again before it. */
static float place_in_file(const Loop *l, float at, int *pass)
{
    float start, end;

    sound_mods_loop(l->sound, l->file, &start, &end);
    *pass = 0;
    if (l == &outro || !repeats(l) || at < end || !(end - start > 0.001f))
        return at;
    *pass = 1 + (int)((at - end) / (end - start));
    return start + fmodf(at - end, end - start);
}

/* Say in l->passed if a music came to a place where it can stop, since the time "before". */
static void find_passed(Loop *l, float before)
{
    const Rhythm r = rhythm_of(l);
    float at, from, length;
    int pass, pass_before;

    l->passed = 1;
    l->past = 0.0f;
    /* What makes no sound can stop at each moment. */
    if (r.transition == SOUND_NOW || l->pause > 0.0f || l->held == 0)
        return;
    at = place_in_file(l, l->at, &pass);
    from = place_in_file(l, before, &pass_before);
    if (pass > pass_before) {
        float start, end;

        sound_mods_loop(l->sound, l->file, &start, &end);
        l->past = at - start;
        return;
    }
    if ((l->at >= sound_mods_seconds(l->sound, l->file) || sound_mods_is_over(l->held)) && !repeats(l)) {
        l->past = fmaxf(l->at - sound_mods_seconds(l->sound, l->file), 0.0f);
        return;
    }
    l->passed = 0;
    if (r.transition == SOUND_AT_END || !(r.bpm > 0.0f))
        return;
    length = 60.0f / r.bpm * (r.transition == SOUND_AT_BAR ? (float)r.bar_beats : 1.0f);
    if (floorf(at / length) > floorf(from / length)) {
        l->passed = 1;
        l->past = at - floorf(at / length) * length;
    }
}

/* ---- the change of the music ---- */

/* Say if the music that the world asks for may take the place of the outro: the one that ended came back, or the new one matters more. */
static int beats_outro(const Loop *wanted)
{
    int i;

    if (group_of(wanted) != group_of(&outro_of))
        return is_first(wanted, &outro_of);
    for (i = 0; i < loop_count; i++)
        if (loops[i].key == outro_of.key && loops[i].is_on && sound_mods_condition(loops[i].sound))
            return 1;
    return 0;
}

static float start_of(float past)
{
    return past > LATE_SECONDS ? past : 0.0f;
}

static void start_outro(const Loop *ended)
{
    const int sound = sound_mods_outro(ended->sound);

    if (sound < 0)
        return;
    sound_mods_drop(outro.held);
    memset(&outro, 0, sizeof outro);
    outro_of = *ended;
    outro.sound = sound;
    outro.is_music = outro.is_on = outro.hold.in_head = 1;
    outro.hold.sound = sound;
    outro.level = sound_mods_record(sound)->fade_in > 0 ? 0.001f : 1.0f;
    outro.file = follows_ticks(ended) ? sound_mods_pick(sound, -1, sound_mods_shared_chance(sound, (unsigned)sr_game.round_number, ended->turn, 3)) : sound_mods_next_file(sound, -1);
    outro.pitch = mod_range_at(&sound_mods_record(sound)->pitch, effect_chance());
    outro.at = start_of(ended->past);
    outro_past = 0.0f;
    outro_is_over = 0;
    outro_on = 1;
}

/* Say which music plays from now on. A music that must stop goes on to the place of its transition, and the new one waits for it. */
static void change_music(void)
{
    const int has_tune = sound_mods_has_tune();
    const Loop *wanted = has_tune ? NULL : find_music();
    const unsigned group = wanted != NULL ? group_of(wanted) : 0;
    float past = outro_past;
    int i, k, is_busy = 0;

    for (i = 0; i < loop_count; i++) {
        Loop *l = &loops[i];
        const int has_reason = l->is_music && l->plays && l->is_on && sound_mods_condition(l->sound);

        if (!l->is_music || !l->plays || (has_reason && group_of(l) == group))
            continue;
        if (!l->passed && !has_tune) {
            is_busy = 1;
            continue;
        }
        l->plays = 0;
        past = l->past;
        /* The outro belongs to a music that ends, and not to one that waits behind another one. */
        if (!has_reason && !has_tune && l->level > 0.0f)
            start_outro(l);
    }
    if (outro_on && (has_tune || (wanted != NULL && beats_outro(wanted) && outro.passed && outro.held != 0))) {
        outro_on = 0;
        past = outro.past;
    }
    if (is_busy || outro_on || wanted == NULL)
        return;
    for (i = 0; i < loop_count; i++) {
        Loop *l = &loops[i];

        if (group_of(l) != group || l->plays || !l->is_music || !l->is_on || !sound_mods_condition(l->sound))
            continue;
        l->plays = 1;
        if (l->began)
            continue;
        /* All the sounds of the key count from this moment, so they stay in rhythm. */
        for (k = 0; k < loop_count; k++)
            if (group_of(&loops[k]) == group && !loops[k].began) {
                loops[k].began = 1;
                loops[k].at += start_of(past);
            }
    }
}

/* ---- the time of a sound ---- */

/* Follow the real place of the source. The silent sounds of the same key get the same difference, so they stay in rhythm with it. */
static void follow_source(Loop *l)
{
    float start, end, place, slip;
    int i;

    if (l->held == 0 || prop_clips_is_fixed() || l->at < 0.0f)
        return;
    place = sound_mods_position(l->held);
    if (place < 0.0f)
        return;
    slip = place - l->at;
    /* The place starts again with the file, and the time here does not. */
    sound_mods_loop(l->sound, l->file, &start, &end);
    if (l != &outro && repeats(l) && end - start > 0.001f)
        slip -= roundf(slip / (end - start)) * (end - start);
    if (fabsf(slip) < SMALL_SLIP)
        slip *= SLIP_PART;
    l->at += slip;
    for (i = 0; l->is_music && l->plays && i < loop_count; i++)
        if (&loops[i] != l && group_of(&loops[i]) == group_of(l) && loops[i].held == 0 && loops[i].pause <= 0.0f)
            loops[i].at += slip;
}

static void count_time(Loop *l, float seconds)
{
    const float ticks = seconds * TICKS_PER_SECOND, before = l->at;

    l->passed = 0;
    if (l != &outro && l->is_music && !l->began && !follows_ticks(l))
        return;
    if (l->pause > 0.0f)
        l->pause -= ticks;
    else
        l->at += seconds * l->pitch;
    follow_source(l);
    if (l != &outro && follows_ticks(l))
        follow_ticks(l);
    if (l->is_music)
        find_passed(l, before);
}

static void step(Loop *l, float seconds)
{
    const SoundRecord *record = sound_mods_record(l->sound);
    const int up = l == &outro ? outro_on : l->is_music ? l->plays : l->is_on && sound_mods_condition(l->sound), length = up ? record->fade_in : record->fade_out;
    const float part = length > 0 ? seconds * TICKS_PER_SECOND / (float)length : 1.0f;

    l->level = fminf(fmaxf(l->level + (up ? part : -part), 0.0f), 1.0f);
}

/* The file is at its end: take the next one. */
static void next_file(Loop *l)
{
    const SoundRecord *record = sound_mods_record(l->sound);

    l->file = sound_mods_next_file(l->sound, l->file);
    l->at = 0.0f;
    l->pause = pause_of(record);
    l->pitch = mod_range_at(&record->pitch, effect_chance());
}

static void play(Loop *l)
{
    const int again = l != &outro && repeats(l);
    int ended = 0;

    if (sound_mods_files(l->sound) == 0)
        return;
    if (l->held != 0 && !sound_mods_is_held(l->held)) {
        ended = sound_mods_is_over(l->held);
        l->held = 0;
        if (l == &outro && ended)
            outro_is_over = 1;
        /* What only fades out does not start again. */
        if (!l->is_on)
            l->level = 0.0f;
    }
    if (l->is_on && l != &outro && !follows_ticks(l) && !again && l->pause <= 0.0f && l->held == 0 && (ended || l->at >= sound_mods_seconds(l->sound, l->file)))
        next_file(l);
    if (l->level <= 0.0f || l->pause > 0.0f || (l == &outro && outro_is_over)) {
        sound_mods_drop(l->held);
        l->held = 0;
        return;
    }
    /* Two songs that change over keep the same loudness when their squares add up to 1. */
    l->hold.volume = l->is_music ? sinf(l->level * HALF_PI) : l->level;
    l->hold.pitch = l->pitch;
    l->hold.seconds = l->at;
    l->hold.file = l->file;
    l->hold.looping = again;
    l->hold.is_music = l->is_music;
    l->held = sound_mods_hold(l->held, &l->hold);
}

/* The outro plays one time. Its fade_out is the last part of its file, and the next music starts with that part. With a fixed frame time the
 * source can end before the time of the game does, and then the rest of the time is silent. */
static void play_outro(float seconds)
{
    const SoundRecord *record;
    float fade_at;

    outro_past = 0.0f;
    if (outro.level <= 0.0f)
        return;
    count_time(&outro, seconds);
    record = sound_mods_record(outro.sound);
    fade_at = fmaxf(sound_mods_seconds(outro.sound, outro.file) - (float)record->fade_out / TICKS_PER_SECOND * outro.pitch, 0.0f);
    if (outro_on && record->fade_out > 0 && outro.at >= fade_at) {
        outro_past = (outro.at - fade_at) / fmaxf(outro.pitch, 0.01f);
        outro_on = 0;
    }
    step(&outro, seconds);
    if (outro.at >= sound_mods_seconds(outro.sound, outro.file) || (outro.held != 0 && !prop_clips_is_fixed() && sound_mods_is_over(outro.held))) {
        if (outro_on)
            outro_past = fmaxf(outro.at - sound_mods_seconds(outro.sound, outro.file), 0.0f);
        outro.level = 0.0f;
    }
    play(&outro);
    if (outro.level <= 0.0f)
        outro_on = 0;
}

void sound_loops_frame(void)
{
    const int now = (int)sr_data_area_sector.sim_ticks, running = sr_data_game.running != 0;
    float seconds;
    int i;

    if (cl_data_audio_enabled == 0 || type_count == 0)
        return;
    /* The things of the last game are still in the lists in the main menu. */
    if (running != was_running)
        stop();
    seconds = frame_seconds();
    if (running != was_running)
        seconds = 0.0f; /* the clock is another one */
    was_running = running;
    if (running)
        look_at_phase();
    if (now != ticks_done || !running)
        scan();
    ticks_done = now;
    for (i = 0; i < loop_count; i++)
        count_time(&loops[i], seconds);
    play_outro(seconds);
    change_music();
    if (outro_on && outro.held == 0)
        play(&outro);
    for (i = 0; i < loop_count; i++) {
        step(&loops[i], seconds);
        play(&loops[i]);
    }
    fresh -= seconds;
}
