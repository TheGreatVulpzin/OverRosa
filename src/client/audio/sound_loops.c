/* The sounds that go on while a thing is in a state: the engine of a car, a radio in a hand, the noise of a bar.
 *
 * Each tick this file looks at the things of the world and makes the list of the sounds that must go on. The list has an order (Loop.key), so the
 * new list and the old one go side by side: a sound in both goes on, a new one starts, and one that is only in the old list fades out. The server
 * sends nothing for this, because a client knows the state of each thing already.
 *
 * A sound in the list does not have a source all the time. sound_mods.c gives it one only while the player can hear it.
 */
#include "audio/sound_loops.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "audio/sound.h"
#include "audio/sound_mods.h"
#include "client.h"
#include "item_containers.h"
#include "item_mods.h"
#include "map_places.h"
#include "prop_mods.h"
#include "props.h"
#include "render/effect_parts.h"
#include "render/status_view.h"
#include "sr_runtime.h"
#include "statuses.h"
#include "vectors.h"
#include "vehicle_mods.h"

enum { LOOPS_MAX = 4096, HANDS = 2, NO_KEY = -1 };

/* The slip of the tires where the game starts its own sound. */
#define SLIP_LEAST 0.125f
#define TICKS_PER_SECOND 60.0f
/* A thing that was there before the player heard it starts somewhere in this part of its file, so two of the same kind do not sound as one. */
#define START_SPREAD 3600.0f
#define FRESH_TICKS 60 /* a server sends the things around the player in the first second */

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

typedef enum LoopKind { LOOP_OBJECT, LOOP_ITEM, LOOP_STATUS, LOOP_PLACE, LOOP_LOCATION } LoopKind;

typedef struct Loop {
    unsigned key; /* the kind, the number of the thing, the state and the place in its list. The list is in this order */
    int sound;
    int type;       /* of the thing. A new thing can get the number of an old one */
    int is_on;      /* 1: the thing is in the state */
    float level;    /* 0 to 1, of the fade */
    int pause;      /* the ticks to the next play, for a sound with an interval */
    float age;      /* the ticks since the start */
    float pitch;    /* by chance, for as long as it goes on */
    unsigned held;  /* of sound_mods_hold, or 0 */
    SoundHold hold;
} Loop;

static TypeSounds *types; /* the first one is not used, so 0 means none */
static int type_count, type_room;
static short item_types[SR_ITEMTYPE_CAPACITY], object_types[SR_OBJECTTYPE_CAPACITY], status_types[STATUS_MAX + 1];
static short *location_types; /* one for each location */
static int location_count;
static SoundPlace *places;
static int place_count, place_room;
static unsigned places_version;

static Loop lists[2][LOOPS_MAX];
static Loop *loops = lists[0], *next_loops = lists[1];
static int loop_count, next_count, old_place;
static int ticks_done, fresh_ticks; /* the things that come in this time were there before the player */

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
    fresh_ticks = FRESH_TICKS;
}

void sound_loops_clear(void)
{
    stop();
    type_count = place_count = location_count = 0;
    memset(item_types, 0, sizeof item_types);
    memset(object_types, 0, sizeof object_types);
    memset(status_types, 0, sizeof status_types);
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
    free(location_types);
    location_types = calloc((size_t)map_location_end() + 1, sizeof *location_types);
    location_count = location_types != NULL ? map_location_end() : 0;
    for (i = 0; i < location_count; i++) {
        const char *mod = "";
        const LocationRecord *r = map_location(i, &mod);

        if (r != NULL)
            location_types[i] = add_type(mod, &r->loops);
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
    if (next_count < LOOPS_MAX && old->level > 0.0f && sound_mods_record(old->sound)->fade_out > 0)
        next_loops[next_count++] = *old;
    else
        sound_mods_drop(old->held);
}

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
        if (fresh_ticks > 0) {
            out->age = effect_chance() * START_SPREAD;
            out->pause = (int)(pause_of(record) * effect_chance());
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

/* What sounds in the head of the player: the own statuses, and the location where the player is. */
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

/* ---- the fades and the sources ---- */

static void step(Loop *l, int ticks)
{
    const SoundRecord *record = sound_mods_record(l->sound);
    const int up = l->is_on && sound_mods_condition(l->sound), length = up ? record->fade_in : record->fade_out;
    const float part = length > 0 ? (float)ticks / (float)length : 1.0f;

    l->level = fminf(fmaxf(l->level + (up ? part : -part), 0.0f), 1.0f);
    l->age += (float)ticks;
    l->pause = l->pause > ticks ? l->pause - ticks : 0;
}

static void scan(int ticks)
{
    Loop *swap = loops;
    int i;

    if (places_version != map_places_version()) {
        read_places();
        fresh_ticks = FRESH_TICKS;
    }
    next_count = old_place = 0;
    scan_objects();
    scan_items();
    scan_player();
    for (; old_place < loop_count; old_place++)
        keep_old(&loops[old_place]);
    loops = next_loops;
    next_loops = swap;
    loop_count = next_count;
    for (i = 0; i < loop_count; i++)
        step(&loops[i], ticks);
    fresh_ticks -= fresh_ticks > ticks ? ticks : fresh_ticks;
}

static void play(Loop *l)
{
    const SoundRecord *record = sound_mods_record(l->sound);
    const int has_pause = record->interval.high > 0.0f;
    const unsigned before = l->held;

    if (l->level <= 0.0f || (has_pause && l->held == 0 && (l->pause > 0 || !l->is_on))) {
        sound_mods_drop(l->held);
        l->held = 0;
        return;
    }
    l->hold.volume = l->level;
    l->hold.pitch = l->pitch;
    l->hold.seconds = l->age / TICKS_PER_SECOND;
    if (has_pause && before != 0 && !sound_mods_is_held(before))
        l->held = 0;
    else
        l->held = sound_mods_hold(before, &l->hold);
    /* The next play comes after a pause, also when nobody was near enough to hear this one. */
    if (has_pause && l->held == 0) {
        l->pause = (int)pause_of(record) + 1;
        l->pitch = mod_range_at(&record->pitch, effect_chance());
    }
}

void sound_loops_frame(void)
{
    const int now = (int)sr_data_area_sector.sim_ticks;
    int i;

    if (cl_data_audio_enabled == 0 || type_count == 0)
        return;
    /* The main menu has sound too, and the things of the last game are still in the lists. */
    if (sr_data_game.running == 0) {
        stop();
        return;
    }
    if (now != ticks_done)
        scan(now > ticks_done && now - ticks_done < 60 ? now - ticks_done : 1);
    ticks_done = now;
    for (i = 0; i < loop_count; i++)
        play(&loops[i]);
}
