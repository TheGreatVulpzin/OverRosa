/* The client consumes events from a fixed ring.
 * A host applies visual effects but skips replicated state changes.
 * Sounds expire after 100 ticks. State changes have no age limit.
 * Packed event words carry indices, flags and signed values.
 */
#include "setup/events.h"
#include "setup/combat_view.h"
#include "setup/messages.h"
#include "setup/newspaper_line.h"
#include "setup/scene_packets.h"
#include "setup/shot_tracks.h"
#include "audio/sound_create.h"
#include "audio/sound_mods.h"
#include "render/effect_play.h"
#include "render/sprites.h"
#include "render/sprite_pool.h"
#include "render/sprite_models.h"
#include "area.h"
#include "attachments.h"
#include "building_actions.h"
#include "bullets.h"
#include "effect_mods.h"
#include "gun_rules.h"
#include "item_containers.h"
#include "item_mods.h"
#include "logic.h"
#include "packet.h"
#include "random.h"
#include "sr_os.h"
#include "vectors.h"
#include <limits.h>
#include <math.h>
#include <string.h>

enum {
    EVENT_SHOT = 0, EVENT_BULLET_HIT = 1, EVENT_MESSAGE = 2,
    EVENT_OBJECT = 3, EVENT_OBJECT_DAMAGE = 4, EVENT_ITEM = 5,
    EVENT_ITEM_INFO = 6, EVENT_PLAYER = 7, EVENT_BALANCE = 8,
    EVENT_SOUND = 9, EVENT_DOOR = 10, EVENT_SCENARIO = 11,
    EVENT_MISSION = 12, EVENT_STOCKS = 13, EVENT_BLOCK = 15,
    EVENT_BLOCK_DAMAGE = 16, EVENT_HUMAN = 17,
    EVENT_RING_MASK = 0xffff, SOUND_AGE_LIMIT = 100,
    ITEM_INDEX_MASK = (1 << SR_ITEM_KEY_BITS) - 1, ITEM_EVENT_TYPE_SHIFT = SR_ITEM_KEY_BITS + 1, PLAYER_INDEX_MASK = 0xff,
    WORD_MASK = 0xffff, BYTE_MASK = 0xff, NIBBLE_MASK = 15, MUZZLE_TICKS = 4,
    PAINTS = 8, OBJECT_HEALTH = 100, FACE_HEALTH = 100, FACE_REPAIR_HEALTH = 8,
    DAMAGE_WINDOW = 0, DAMAGE_TIRE = 1, DAMAGE_HEALTH = 2,
    DAMAGE_REMOVE = 3, DAMAGE_FACE_REMOVE = 4, DAMAGE_FACE_REPAIR = 5,
    HIT_WALL = 0, HIT_BODY = 1, HIT_METAL = 2, HIT_BLOOD = 3,
    MODEL_CASING = 0, MODEL_DEBRIS = 1,
    MESSAGE_PLAYER = 0, MESSAGE_HUMAN = 1, MESSAGE_ITEM = 2, MESSAGE_NEWS = 3, MESSAGE_EXTRA = 4,
    TICKS_PER_SECOND = 60, NO_TEAM = -1
};

#define DEGREE (3.14159265358979 / 180.0)
#define CASING_SPEED 0.01666666753590107f
#define CASING_AXIS_SPEED 0.02500000037252903f
#define DEBRIS_SPEED 0.05000000074505806f
#define HIT_SPEED 0.03333333507180214f
#define HIT_MIN_SPEED 0.008333333767950535f
#define POPPED_RADIUS 0.25f
#define SHARDS_RANGE 80.0 /* meters */
/* The server gives 1 for a magazine that goes in and 0.875 for one that goes out. */
#define UNLOAD_PITCH 0.95f
/* A piece that goes on or comes off has the same sound, with a pitch past these (item_mounts.c). */
#define ATTACH_PITCH 1.1f
#define DETACH_PITCH 0.8f

/* Compare tick words with unsigned wrap. */
static int sound_is_recent(const Event *event)
{
    return (uint32_t)((uint32_t)sr_game_ticks - (uint32_t)event->tick) < SOUND_AGE_LIMIT;
}

/* Play one sound at the event position. */
static void event_sound(const Event *event, int sound, float pitch)
{
    createsound(sound, &event->pos, NULL, 1.0f, pitch);
}

/* Select glass pitch even when the sound has expired. */
static void glass_sound(const Event *event)
{
    unsigned choice = (unsigned)os_rand();
    if (sound_is_recent(event))
        event_sound(event, sr_data_soundlist.glass_break,
                    (float)((float)(choice & BYTE_MASK) / 512.0 + 0.75));
}

/* Play the effect that the record of a gun, or of a piece on it, names for an event. Return 0 when there is none: the look of the base comes then. */
static int gun_event(const Event *event, int item, const char *name, const char *point)
{
    const int type = sr_items[item].type;
    const ItemRecord *record;
    const char *mod;
    EffectSource source = {0};
    int effect = attachment_effect(item, name), unsafe;

    if (effect == EFFECT_NOT_SET)
        effect = effect_mods_item_event(type, name);
    record = item_mods_record(type, &mod, &unsafe);
    if (effect == EFFECT_NOT_SET || record == NULL)
        return 0;
    source.pos = event->pos;
    memcpy(source.rot, sr_items[item].rot, sizeof source.rot);
    source.entity = WIRE_LOOK_ITEM;
    source.index = item;
    source.look = &record->look;
    source.point = point;
    source.strength = sound_is_recent(event) ? 1.0f : 0.0f;
    effect_play(effect, &source);
    return 1;
}

/* The view of the player that shoots goes up with each shot (gun.view_recoil), and a little to one side. */
static void view_recoil(const Item *gun, float degrees)
{
    Player *player = sr_data_view >= 0 ? &sr_players[sr_data_view] : NULL;
    const float side = (float)(((unsigned)os_rand() & BYTE_MASK) / 255.0 - 0.5);

    if (player == NULL || player->human_id == -1 || player->human_id != gun->parent_human)
        return;
    player->input_pitch = (float)(player->input_pitch - degrees * DEGREE);
    player->yaw = (float)(player->yaw + degrees * DEGREE * side);
}

/* Spawn the bullet and its casing, then mark the muzzle flash. A gun of a mod can have its own effect in place of the last two. */
static void event_shot(const Event *event)
{
    static int last_item = -1, last_tick;
    Item *item;
    vec3 velocity, start = event->pos;
    GunValues gun;
    int first;
    /* The index of the item comes from the server and has more bits than the table needs. */
    if ((unsigned)event->attach_type >= SR_ITEM_CAPACITY)
        return;
    item = &sr_items[event->attach_type];
    /* The type comes from the server. createbullet takes the first type for a number that the tables do not hold. */
    int bullet = event->param;
    if ((unsigned)item->type >= SR_ITEMTYPE_CAPACITY)
        return;
    gun_now(event->attach_type, &gun);
#ifdef SR_OVERROSA_TABLES
    /* The event has 4 bits for the bullet, too few for the bullets of the mods. The item gives the number. A type of the game does
     * so only when a mod changed it, or when a piece on it does. */
    if (item->type >= CONTENT_ITEM_TYPES_BASE || item_mods_entry(item->type) != NULL || gun.bullet_type != sr_itemtypes[item->type].bullet_type)
        bullet = gun.bullet_type;
#endif
    if (gun.rules.bullet_origin == GUN_FROM_MUZZLE)
        item_point(&start, item, &gun.muzzle);
    if (!sr_server)
        createbullet(bullet, &start, &event->vec, 0);
    shot_tracks_add(item->type, bullet, item->parent_human, &start, &event->vec, event->tick);
    /* A shot with many bullets has one event for each of them, and only one sound, one flash and one casing. */
    first = event->attach_type != last_item || event->tick != last_tick;
    last_item = event->attach_type;
    last_tick = event->tick;
    if (!first)
        return;
    if (sound_is_recent(event))
        combat_view_shot(event->attach_type, &start, &event->vec);
    if (gun.rules.view_recoil > 0.0f && sound_is_recent(event))
        view_recoil(item, gun.rules.view_recoil);
    if (gun_event(event, event->attach_type, "fire", "muzzle"))
        return;
    getrandomvector3d((float *)&velocity, CASING_SPEED, 0.0f);
    scaleaddvectors(&velocity, &velocity, &item->rot[0], CASING_AXIS_SPEED);
    scaleaddvectors(&velocity, &velocity, &item->rot[1], CASING_AXIS_SPEED);
    createsprite_model(MODEL_CASING, &event->pos, &velocity, item->rot);
    if (sound_is_recent(event)) {
        const int type = item->type;

        event_sound(event, type == ITEM_9MM ? sr_data_soundlist.shot_magnum :
                           type == ITEM_MP5 ? sr_data_soundlist.shot_smg : sr_data_soundlist.shot_rifle, 1.0f);
    }
    item->countdown = MUZZLE_TICKS;
}

/* Apply damage to an object and emit glass pieces for a window hit. */
static void event_object_damage(const Event *event)
{
    Object *object;
    if ((unsigned)event->param >= SR_OBJECT_CAPACITY)
        return;
    object = &sr_objects[event->param];
    /* The face or the wheel comes from the server too: the field has 10 bits and the arrays are shorter. */
    if ((event->attach_type == DAMAGE_TIRE && (unsigned)event->attach_id >= sizeof object->wheels / sizeof object->wheels[0]) ||
        ((event->attach_type == DAMAGE_WINDOW || event->attach_type == DAMAGE_FACE_REMOVE ||
          event->attach_type == DAMAGE_FACE_REPAIR) &&
         (unsigned)event->attach_id >= sizeof object->faces / sizeof object->faces[0]))
        return;
    switch (event->attach_type) {
    case DAMAGE_FACE_REMOVE:
        if (!sr_server) object->faces[event->attach_id].health = 0;
        break;
    case DAMAGE_FACE_REPAIR:
        if (!sr_server) object->faces[event->attach_id].health = FACE_REPAIR_HEALTH;
        break;
    case DAMAGE_WINDOW:
        if (!sr_server) object->faces[event->attach_id].health = 0;
        createwindowsprites(event->param, event->attach_id, &event->pos, &event->vec);
        glass_sound(event);
        break;
    case DAMAGE_TIRE:
        if (!sr_server) {
            object->wheels[event->attach_id].deflated = 1;
            object->wheels[event->attach_id].radius = POPPED_RADIUS;
        }
        break;
    case DAMAGE_HEALTH:
        if (!sr_server) object->health = event->attach_id;
        break;
    case DAMAGE_REMOVE:
        if (!sr_server) {
            if (object->active)
                scene_entity_changed(WIRE_LOOK_OBJECT, event->param, 0);
            object->active = 0;
        }
        break;
    }
}

/* Set object flags and restore face and wheel state from its type. */
static void event_object(const Event *event)
{
    Object *object;
    const ObjectType *type;
    int index;
    if ((unsigned)event->param >= SR_OBJECT_CAPACITY)
        return;
    object = &sr_objects[event->param];
    /* The type has 8 bits on the wire and the table holds 128: a server must not choose an index outside it. */
    if ((unsigned)event->attach_type >= SR_OBJECTTYPE_CAPACITY)
        return;
    if (!object->active)
        scene_entity_changed(WIRE_LOOK_OBJECT, event->param, 1);
    object->active = 1;
    object->health = OBJECT_HEALTH;
    object->type = event->attach_type;
    /* The color has 4 bits, and it is the index of a paint. An object with no color has -1. */
    object->color = event->attach_id < PAINTS ? event->attach_id : 0;
    type = &sr_data_objecttype[object->type];
    for (index = 0; index < type->num_faces; ++index)
        object->faces[index].health = FACE_HEALTH;
    for (index = 0; index < type->num_wheels; ++index) {
        object->wheels[index].deflated = type->wheels[index].deflated;
        object->wheels[index].radius = type->wheels[index].radius;
    }
}

/* Decode item ownership. A new item starts at the world origin. */
static void event_item(const Event *event)
{
    Item *item;
    int was_active;
    if (((unsigned)event->param & ITEM_INDEX_MASK) >= SR_ITEM_CAPACITY)
        return;
    item = &sr_items[(unsigned)event->param & ITEM_INDEX_MASK];
    was_active = item->active;
    item->active = (event->param >> SR_ITEM_KEY_BITS) & 1;
    if ((item->active != 0) != (was_active != 0))
        scene_entity_changed(WIRE_LOOK_ITEM, (int)((unsigned)event->param & ITEM_INDEX_MASK), item->active);
    if (item->active && !was_active)
        item->pos.x = item->pos.y = item->pos.z = 0.0f;
#ifdef SR_OVERROSA_TABLES
    /* Event 5 carries the type in 9 bits, or in 16 bits between two peers of version 2. The base masks it to
     * 6 bits, which fits its table of 64. The native client reads every bit. A type out of its table becomes
     * type 0, so no read of the item type table leaves the table. */
    {
        int type = (event->param >> ITEM_EVENT_TYPE_SHIFT) &
                   ((1 << (sr_wide_items ? CONTENT_WIRE_WIDE_TYPE_BITS : CONTENT_WIRE_ITEM_TYPE_BITS)) - 1);
        item->type = type < SR_ITEMTYPE_CAPACITY ? type : 0;
    }
#else
    item->type = (event->param >> ITEM_EVENT_TYPE_SHIFT) & 63;
#endif
    /* A second event of a stored item does not change its place in the list. */
    if (event->range_mode >= CONTAINER_SLOT && (!was_active || item->parent_item != event->attach_id || item->parent_slot < CONTAINER_SLOT))
        item_contents_mark((int)((unsigned)event->param & ITEM_INDEX_MASK));
    item->parent_human = event->attach_type;
    item->parent_item = event->attach_id;
    item->parent_slot = event->range_mode;
}

/* Decode a player and copy the team and suit flags to its human. */
static void event_player(const Event *event)
{
    Player *player = &sr_players[(unsigned)event->param & PLAYER_INDEX_MASK];
    player->active = (event->param >> 9) & 1;
    if (!player->active) return;
    player->is_bot = (event->param >> 8) & 1;
    /* The team is the index of a stock and of a color. */
    player->team = (event->param >> 10) - 1;
    if (player->team >= TEAM_RECORDS) player->team = NO_TEAM;
    player->human_id = (unsigned)event->attach_type < SR_HUMAN_CAPACITY ? event->attach_type : -1;
    player->money = event->attach_id;
    player->look_a = (unsigned)event->range_mode & 3;
    player->look_b = (event->range_mode >> 2) & 7;
    player->look_c = (event->range_mode >> 5) & 3;
    player->look_d = (event->range_mode >> 7) & 1;
    player->look_e = (event->range_mode >> 8) & 1;
    player->colors[0] = (vec3){0.046875f, 0.046875f, -0.15000000596046448f};
    player->colors[1] = (vec3){1.0f, 1.0f, 1.0f};
    player->colors[2] = (vec3){-0.046875f, 0.046875f, -0.15000000596046448f};
    player->colors[3] = (vec3){1.0f, 1.0f, 1.0f};
    memcpy(player->name, event->message, sizeof(player->name));
    if (player->human_id != -1) {
        Human *human = &sr_humans[player->human_id];
        human->team = player->team;
        human->look_d = player->look_d;
        human->look_e = player->look_e;
    }
}

/* Link or remove a human. Removal does not clear its player field. */
static void event_human(const Event *event)
{
    Human *human;
    int owner = event->attach_id;
    /* The index has 10 bits, so a server can send one that is out of the table. */
    if ((unsigned)event->param >= SR_HUMAN_CAPACITY)
        return;
    human = &sr_humans[event->param];
    if ((human->active != 0) != (event->attach_type != 0))
        scene_entity_changed(WIRE_LOOK_HUMAN, event->param, event->attach_type != 0);
    human->active = event->attach_type;
    if (!human->active) {
        if (owner != -1) sr_players[owner].human_id = -1;
    } else {
        human->player_id = owner;
        if (owner != -1) {
            Player *player = &sr_players[owner];
            player->human_id = event->param;
            memcpy(human->colors, player->colors, sizeof(human->colors));
            human->team = player->team;
            human->look_b = player->look_b;
            human->look_c = player->look_c;
            human->look_a = player->look_a;
        }
    }
}

/* Decode the scenario state and the selected scenario record. */
static void event_scenario(const Event *event)
{
    unsigned index = (event->param >> 4) & NIBBLE_MASK;
    ScenarioEventData *data = &sr_data_game.scenario_events[index];
    sr_game.round_mode = (unsigned)event->param & NIBBLE_MASK;
    *(int *)TEAM_FIELD(team0_scenario_state, 0) = (event->param >> 8) & 3;
    *(int *)TEAM_FIELD(team0_scenario_state, 1) = (event->param >> 10) & 3;
    *(int *)TEAM_FIELD(team0_scenario_state, 2) = (event->param >> 12) & 3;
    data->first_low = (unsigned)event->attach_type & WORD_MASK;
    data->first_high = (event->attach_type >> 16) & BYTE_MASK;
    data->second_low = (unsigned)event->attach_id & WORD_MASK;
    data->second_high = (event->attach_id >> 16) & WORD_MASK;
    data->third = (unsigned)event->range_mode & WORD_MASK;
    if (sr_game.unused_22fd8 < (int)(index + 1)) sr_game.unused_22fd8 = index + 1;
}

/* Decode the active mission fields. Inactive missions retain their payload. */
static void event_mission(const Event *event)
{
    unsigned slot = (event->param >> 1) & 7;
    unsigned team = (event->param >> 4) & NIBBLE_MASK;
    Mission *mission = &team_missions(team)[slot];
    mission->active = (unsigned)event->param & 1;
    if (!mission->active) return;
    mission->kind = (event->param >> 8) & NIBBLE_MASK;
    mission->item_type = (event->param >> 16) & BYTE_MASK;
    mission->partner = (unsigned)event->attach_type & NIBBLE_MASK;
    mission->partner_detail = (event->attach_type >> 4) & NIBBLE_MASK;
    mission->cash = event->attach_type >> 8;
    mission->expire = ((unsigned)event->attach_id & WORD_MASK) * TICKS_PER_SECOND;
    mission->site = (int)(((unsigned)event->attach_id >> 16) - 1u);
    mission->stake = event->range_mode;
}

/* Emit marks, blood and debris in their random draw order. */
void event_hit_look(int kind, const vec3 *pos, const vec3 *vec, int with_sound)
{
    vec3 velocity, rotation[3];
    unsigned choice;
    int index, count;
    if (kind == HIT_WALL) {
        choice = (unsigned)os_rand();
        createsprite(SPRITE_MARK, pos, vec,
                     (float)((float)(choice & 31) / 1024.0 + 0.03125));
        if (with_sound) {
            choice = (unsigned)os_rand();
            createsound(sr_data_soundlist.ricochet[choice & 7], pos, NULL, 1.0f, 1.0f);
        }
        for (index = 0; index < 3; ++index) {
            getrandomvector3d((float *)&velocity, DEBRIS_SPEED, 0.0f);
            scaleaddvectors(&velocity, &velocity, vec, CASING_SPEED);
            resetorientation(rotation);
            createsprite_model(MODEL_DEBRIS, pos, &velocity, rotation);
        }
        return;
    }
    if (kind != HIT_BODY && kind != HIT_METAL && kind != HIT_BLOOD) return;
    if (kind != HIT_BLOOD && with_sound) {
        choice = (unsigned)os_rand();
        createsound(kind == HIT_BODY ? ((choice & 1) ? sr_data_soundlist.humanhit : sr_data_soundlist.hit_body) :
                    sr_data_soundlist.hit_metal[choice & 1], pos, NULL, 1.0f, 1.0f);
    }
    count = kind == HIT_BODY ? 16 : kind == HIT_METAL ? 8 : 4;
    for (index = 0; index < count; ++index) {
        getrandomvector3d((float *)&velocity, HIT_SPEED, HIT_MIN_SPEED);
        choice = (unsigned)os_rand();
        if (kind == HIT_METAL)
            createsprite(SPRITE_SPARK, pos, &velocity,
                         (float)((float)(choice & 31) / 4096.0 + 0.015625));
        else
            createsprite(SPRITE_STAIN, pos, &velocity,
                         (float)((float)(choice & 63) / 1024.0 + 0.0625));
    }
}

/* The effect of a hit. The more exact name wins, and the key of the gun wins over the one of the bullet (the same order as in actions.c). */
static int hit_effect(int gun, int bullet, int kind)
{
    static const char *const names[][3] = {{"hit_wall", "hit", NULL}, {"hit_body", "hit", NULL}, {"hit_vehicle", "hit_metal", "hit"}};
    int i, effect = EFFECT_NOT_SET;

    for (i = 0; i < 3 && names[kind][i] != NULL && effect == EFFECT_NOT_SET; i++) {
        effect = effect_mods_item_event(gun, names[kind][i]);
        if (effect == EFFECT_NOT_SET)
            effect = effect_mods_bullet_event(bullet, names[kind][i]);
    }
    return effect;
}

/* A hit of a bullet. The gun that fired it, or the bullet, can name an effect for what the bullet hits. */
static void event_hit(const Event *event)
{
    const int kind = event->attach_type;

    if (kind >= HIT_WALL && kind <= HIT_METAL) {
        int bullet, shooter;
        const int type = shot_tracks_find(&event->pos, event->tick, &bullet, &shooter), effect = hit_effect(type, bullet, kind);

        if (kind == HIT_BODY)
            combat_view_hit(shooter, &event->pos);
        if (effect != EFFECT_NOT_SET) {
            EffectSource source = {0};

            /* The up axis leaves the surface. */
            source.pos = event->pos;
            source.rot[1] = event->vec;
            crossproduct(&source.rot[0], &source.rot[1], fabsf(event->vec.y) < 0.7f ? &sr_data_yaxis : &sr_data_xaxis);
            normalizevector(&source.rot[0], &source.rot[0]);
            crossproduct(&source.rot[2], &source.rot[0], &source.rot[1]);
            source.strength = sound_is_recent(event) ? 1.0f : 0.0f;
            effect_play(effect, &source);
            return;
        }
    }
    event_hit_look(kind, &event->pos, &event->vec, sound_is_recent(event));
}

/* Break a special block window and set the face pair bits. */
static void event_block_damage(const Event *event)
{
    unsigned area = (unsigned)event->param & WORD_MASK;
    int x = event->param >> 16;
    unsigned y = (unsigned)event->attach_type & WORD_MASK;
    int z = event->attach_type >> 16;
    uint32_t word = area_interior_getblock(area, x, y, z);
    int face = event->range_mode;
    if (BLOCK_KIND(word) != BLOCK_SPEC) return;
    if (face != -1) {
        /* A large blast breaks the glass of the whole city. Nobody sees or hears the pieces that are far away. */
        if (vectordistance(&event->pos, &cl_data_audio_camera.pos) < SHARDS_RANGE) {
            createwindowsprites_block(area, x, y, z, word, face, &event->pos, (const float *)&event->vec);
            glass_sound(event);
        }
        word |= (3u << (((unsigned)face & ~1u) & 31)) << 16;
    }
    if (!sr_server) area_interior_setblock(area, x, y, z, word);
}

/* The target of a message is the player, the human or the item that speaks, or -1 for none. The field has more numbers
 * than the tables, and the chat and the bubbles use the target as an index for as long as the message shows. */
static int message_target_exists(int kind, int target)
{
    unsigned capacity = kind == MESSAGE_PLAYER ? sizeof sr_players / sizeof sr_players[0] :
                        kind == MESSAGE_HUMAN ? SR_HUMAN_CAPACITY : kind == MESSAGE_ITEM ? SR_ITEM_CAPACITY : UINT_MAX;
    return target == -1 || (unsigned)target < capacity;
}

/* Apply each event before advancing the ring cursor with word wrap. */
void client_eventsimulation(void)
{
    for (; sr_data_blocktemp.last_event != sr_numofevents;
         sr_data_blocktemp.last_event = (sr_data_blocktemp.last_event + 1) & EVENT_RING_MASK) {
        const Event *event = &sr_events[sr_data_blocktemp.last_event];
        sound_mods_seed((unsigned)event->tick);
        switch (event->type) {
        case EVENT_SOUND:
            if (sound_is_recent(event)) {
                /* The server names the magazine sound of the base for every gun, with a lower pitch when the magazine goes out. */
                const int gun = event->param == sr_data_soundlist.magazine && event->sound_b > DETACH_PITCH && event->sound_b < ATTACH_PITCH
                                    ? item_mods_reload_gun(&event->pos)
                                    : -1;

                if (gun < 0 || !gun_event(event, gun, event->sound_b < UNLOAD_PITCH ? "unload" : "load", "magazine"))
                    createsound(event->param, &event->pos, NULL, event->sound_a, event->sound_b);
            }
            break;
        case EVENT_SHOT: event_shot(event); break;
        case EVENT_OBJECT_DAMAGE: event_object_damage(event); break;
        case EVENT_OBJECT: if (!sr_server) event_object(event); break;
        case EVENT_ITEM: if (!sr_server) event_item(event); break;
        case EVENT_ITEM_INFO:
            if (!sr_server && ((unsigned)event->param & ITEM_INDEX_MASK) < SR_ITEM_CAPACITY) {
                Item *item = &sr_items[(unsigned)event->param & ITEM_INDEX_MASK];
                item->call_state = event->attach_type;
                item->info = event->attach_id;
                item->phone_line = event->range_mode;
            }
            break;
        case EVENT_PLAYER: if (!sr_server) event_player(event); break;
        case EVENT_HUMAN: if (!sr_server) event_human(event); break;
        case EVENT_BALANCE:
            if (!sr_server) {
                sr_players[event->param].money = event->attach_type;
                sr_players[event->param].stocks = event->attach_id;
            }
            break;
        case EVENT_SCENARIO: if (!sr_server) event_scenario(event); break;
        case EVENT_MISSION: if (!sr_server) event_mission(event); break;
        case EVENT_STOCKS:
            if (!sr_server) {
                TEAM_STOCK(0)->price_int = (unsigned)event->param & WORD_MASK;
                TEAM_STOCK(1)->price_int = event->param >> 16;
                TEAM_STOCK(2)->price_int = (unsigned)event->attach_type & WORD_MASK;
                TEAM_STOCK(3)->price_int = event->attach_type >> 16;
                TEAM_STOCK(4)->price_int = (unsigned)event->attach_id & WORD_MASK;
            }
            break;
        case EVENT_BULLET_HIT: event_hit(event); break;
        case EVENT_BLOCK:
            if (!sr_server)
                area_interior_setblock((unsigned)event->param & WORD_MASK, event->param >> 16,
                              (unsigned)event->attach_type & WORD_MASK, event->attach_type >> 16,
                              (unsigned)event->attach_id);
            break;
        case EVENT_BLOCK_DAMAGE: event_block_damage(event); break;
        case EVENT_MESSAGE:
            if (sound_is_recent(event) || event->attach_type == MESSAGE_NEWS) {
                if ((event->attach_type < MESSAGE_NEWS || event->attach_type == MESSAGE_EXTRA) &&
                    message_target_exists(event->attach_type, event->attach_id))
                    createmessage(event->attach_type, event->message, event->attach_id, event->range_mode);
                if (event->attach_type == MESSAGE_NEWS)
                    newspaper_addline(event->message, event->attach_id, event->range_mode);
            }
            break;
        case EVENT_DOOR:
            /* The team has 8 bits, and the game holds the doors of fewer teams. */
            if ((unsigned)event->param < TEAM_RECORDS) building_addgaragedoor(event->param, event->attach_type);
            break;
        }
    }
    sound_mods_seed(0);
    combat_view_tick();
}
