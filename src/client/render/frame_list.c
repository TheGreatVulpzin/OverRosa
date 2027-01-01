/* The frame list: each model that the frame draws, with its place, rotation and textures.
 * buildframelist fills it from the humans, vehicles, items, bullets, street objects and the
 * objects in the interiors of the visible sectors, then sorts it by the first texture. It also
 * fills the list of vehicle windows. */
#include "render/frame_list.h"

#include <stdlib.h>

#include "asset_core.h"
#include "asset_ids.h"
#include "body_mods.h"
#include "client.h"
#include "debug/debug.h"
#include "item_containers.h"
#include "item_mods.h"
#include "items.h"
#include "math/rotate.h"
#include "math/small_vectors.h"
#include "render/lists.h"
#include "render/scope.h"
#include "render/thing_looks.h"
#include "render/effect_play.h"
#include "setup/scene_packets.h"
#include "setup/timers.h"
#include "setup/world_lock.h"
#include "textures/prop_clips.h"
#include "textures/skin_body.h"
#include "textures/item_models.h"
#include "textures/vehicle_models.h"
#include "sr_runtime.h"
#include "util.h"
#include "prop_mods.h"
#include "props.h"
#include "vehicle_mods.h"
#include "vectors.h"
#include "render/world_view.h"

#define g_modellist sr_data_modellist
#define g_textures sr_data_texturelist
#define g_interiors ((const InteriorMesh *)&sr_data_interior)
#define g_client_game (*(const ClientGameView *)&sr_data_game)

enum {
    HUMANS = SR_HUMAN_DRAWN, OBJECTS = SR_OBJECT_CAPACITY, ITEMS = SR_ITEM_CAPACITY, CITY_OBJECTS = 1024,
    FLAG_SHADOW = 1, FLAG_HIDDEN = 2,
    OBJECT_BROKEN = 3, OBJECT_HELICOPTER = 11,
    CITY_ELEVATOR = 2, FIXTURE_LAMP = 4, FIXTURE_LIGHT = 5,
    HEAD_BONE = 2, LEFT_FOOT_BONE = 11, RIGHT_FOOT_BONE = 14,
    KEY_FREE_VIEW = 27
};

/* The radius of the wheel model of the game (client_setup.c). */
#define WHEEL_MODEL_RADIUS 0.375f

/* The value of pi that the game rounds to a float. */
static const double PI_FLOAT = 3.1415927410125732;

/* Add a model with two texture numbers. The last two texture words are 0. */
static void add_model(int model, int texture, int second, uint32_t flags, const vec3 *pos, const vec3 rot[3])
{
    int textures[4];

    textures[0] = texture;
    textures[1] = second;
    textures[2] = 0;
    textures[3] = 0;
    frame_addmodel(model, textures, flags, pos, rot);
}

/* The head gets flag 3 (hidden, with shadow) when the local player looks out of the eyes of the
 * human: the player has this human, and it lives or the death view still holds. The free view
 * key of the debug mode shows the head. */
static uint32_t head_flags(int human)
{
    int view = sr_data_view;

    if (sr_data_debugit != 0 && cl_data_audio_input_blocked == 0 && cl_data_keyboard[KEY_FREE_VIEW] != 0)
        return FLAG_SHADOW;
    if (view == -1 || sr_data_player[view].human_id == -1 || sr_data_player[view].human_id != human)
        return FLAG_SHADOW;
    if (sr_data_human[human].health > 0 || g_client_game.death_view_timer > 0)
        return FLAG_SHADOW | FLAG_HIDDEN;
    return FLAG_SHADOW;
}

int frame_first_person(int human)
{
    return (head_flags(human) & FLAG_HIDDEN) != 0;
}

/* The body, head, hair, sunglasses and the two feet of each human. */
static void add_humans(void)
{
    static const vec3 origin = {0.0f, 0.0f, 0.0f};
    static int body_tried;
    static unsigned body_mods;
    int i;

    /* The body comes from the record type=body of a mod. The environment of a test is the way when no mod has a record. */
    if (body_tried && body_mods != asset_core_generation()) {
        /* A session started or ended, or the player changed the mods: the bodies come from other files now. */
        skin_body_unload();
        body_tried = 0;
    }
    body_mods = asset_core_generation();
    if (!body_tried) {
        float hits[15];

        body_tried = 1;
        if (body_catalog_count(body_mods_catalog(), BODY_FOR_HUMAN) > 0) {
            if (skin_body_load_catalog(body_mods_catalog()) > 0 && skin_body_model_hits(hits))
                body_mods_set_model_hits(hits);
        } else {
            skin_body_load(getenv("SR_SKIN_BODY"));
        }
    }
    prop_clips_new_frame();
    prop_clips_update(prop_clips_clock());
    for (i = 0; i < HUMANS; ++i)
        if (sr_data_human[i].active != 0)
            buildhumanmodel(i, human_model_id(i));
    for (i = 0; i < HUMANS; ++i) {
        const Human *human = &sr_data_human[i];
        const Bone *head = &human->bones[HEAD_BONE];
        int skin = human_texture_id(i);
        vec3 rot[3], pos;
        uint32_t flags;
        int look_model, look_texture;

        if (human->active == 0)
            continue;
        /* A look of the server (slice S2b) gives the human a skin. */
        if (scene_look_find(WIRE_LOOK_HUMAN, i, &look_model, &look_texture) && look_texture != 0)
            skin = look_texture;
        resetorientation(rot);
        /* A human with a skinned body draws its parts in place of the body, the head, the hair and the feet of the game. */
        {
            /* The player looks out of its own eyes when the head of the game is hidden. */
            const int first_person = (head_flags(i) & FLAG_HIDDEN) != 0;

            WireAppearance appearance;

            /* The appearance of the server chooses the body. With none, a human wears the default body of the catalog. */
            skin_body_set(i, scene_appearance_find(WIRE_LOOK_HUMAN, i, &appearance) ? &appearance : NULL);
            skin_body_distance(i, vectordistance(&cl_data_audio_camera.pos, &human->bones[0].pos));
            if (skin_body_pose(i, human, first_person)) {
                int part;

                for (part = 0; part < skin_body_parts(i); part++) {
                    const int picture = skin_body_texture(i, part);

                    if (!skin_body_part_shows(i, part))
                        continue;
                    if (first_person || skin_body_separate_shadow(i)) {
                        /* What the camera sees casts no shadow. The shadow comes from a whole body that is hidden. */
                        if (!first_person || skin_body_first_person_shows(i))
                            add_model(skin_body_model(i, part), picture, picture, 0, &origin, rot);
                        add_model(skin_body_shadow_model(i, part), picture, picture, FLAG_SHADOW | FLAG_HIDDEN, &origin, rot);
                    } else {
                        add_model(skin_body_model(i, part), picture, picture, FLAG_SHADOW, &origin, rot);
                    }
                }
                continue;
            }
        }
        add_model(human_model_id(i), skin, skin, FLAG_SHADOW, &origin, rot);
        flags = head_flags(i);
        scaleaddvectors(&pos, &head->pos, &head->rot[1], 0.0625f);
        add_model(g_modellist.head, skin, skin, flags, &pos, head->rot);
        add_model(g_modellist.hair, skin, skin, flags, &pos, head->rot);
        if (human->look_e != 0) {
            scaleaddvectors(&pos, &pos, &head->rot[1], -0.046875f);
            add_model(g_modellist.sunglasses, g_textures.panel[0], g_textures.panel[0], flags, &pos, head->rot);
        }
        add_model(g_modellist.foot, g_textures.half_brown, g_textures.half_brown, FLAG_SHADOW,
                  &human->bones[LEFT_FOOT_BONE].pos, human->bones[LEFT_FOOT_BONE].rot);
        add_model(g_modellist.foot, g_textures.half_brown, g_textures.half_brown, FLAG_SHADOW,
                  &human->bones[RIGHT_FOOT_BONE].pos, human->bones[RIGHT_FOOT_BONE].rot);
    }
}

/* The wheels of a vehicle. A wheel far from the camera (128 units or more) casts no shadow. */
static void add_wheels(const Object *object, float distance)
{
    const ObjectType *type = &sr_data_objecttype[object->type];
    int w;

    for (w = 0; w < type->num_wheels; ++w) {
        const Wheel *wheel = &object->wheels[w];
        const vec3 *offset = &type->wheels[w].pos;
        vec3 rot[3], pos;

        copyvector((unsigned int *)&rot[0], (const unsigned int *)&object->rot[0]);
        copyvector((unsigned int *)&rot[1], (const unsigned int *)&object->rot[1]);
        copyvector((unsigned int *)&rot[2], (const unsigned int *)&object->rot[2]);
        scaleaddvectors(&pos, &object->pos, &rot[0], offset->x);
        scaleaddvectors(&pos, &pos, &rot[1], offset->y);
        scaleaddvectors(&pos, &pos, &rot[2], offset->z);
        scaleaddvectors(&pos, &pos, &rot[1], wheel->travel);
        /* The axis is a row of the matrix that turns. */
        rotateorientationfast(rot, &rot[1], wheel->steer);
        rotateorientationfast(rot, &rot[0], wheel->angle);
        int model = g_modellist.wheel[wheel->deflated], skin = g_textures.grey_disc;

        /* A wheel model and a wheel texture that the record of the car names (slice S4). A flat tire keeps the game model. */
        if (wheel->deflated == 0 && vehicle_mods_wheel_model(object->type) >= 0) {
            model = vehicle_mods_wheel_model(object->type);
        } else if (type->wheels[w].radius != WHEEL_MODEL_RADIUS && type->wheels[w].radius > 0.0f) {
            /* The model of the game gets the size of the wheel. The model of a mod has the size that its author gave it. */
            const float size = type->wheels[w].radius / WHEEL_MODEL_RADIUS;
            int k;

            for (k = 0; k < 3; ++k)
                scalevector(&rot[k], &rot[k], size);
        }
        if (vehicle_mods_wheel_texture(object->type) >= 0)
            skin = vehicle_mods_wheel_texture(object->type);
        add_model(model, skin, skin, 128.0f <= distance ? 0 : FLAG_SHADOW, &pos, rot);
    }
}

/* The two blades of a helicopter rotor, half a turn apart. */
static void add_rotor(const Object *object)
{
    vec3 rot[3], pos;

    copyvector((unsigned int *)&rot[0], (const unsigned int *)&object->rot[0]);
    copyvector((unsigned int *)&rot[1], (const unsigned int *)&object->rot[1]);
    copyvector((unsigned int *)&rot[2], (const unsigned int *)&object->rot[2]);
    scaleaddvectors(&pos, &object->pos, &rot[1], 1.5f);
    rotateorientationfast(rot, &rot[1], object->wheels[0].angle);
    add_model(g_modellist.rotor, g_textures.grey_disc, g_textures.grey_disc, FLAG_SHADOW, &pos, rot);
    rotateorientationfast(rot, &rot[1], (float)PI_FLOAT);
    add_model(g_modellist.rotor, g_textures.grey_disc, g_textures.grey_disc, FLAG_SHADOW, &pos, rot);
}

/* Each window of a vehicle that is not broken goes into the window list: its corners in the
 * world, the distance of its middle to the camera, its normal, and 1 when the camera is on the
 * side of the normal. The list holds SR_WINDOW_QUADS windows: a window that does not fit is not drawn. */
static void add_windows(const Object *object)
{
    const Model *model = &cl_data_model[vehicle_model_of(object->type)];
    int w, c;

    for (w = 0; w < model->num_windows; ++w) {
        WindowQuad *quad;
        vec3 middle, corner, to_camera;

        if (cl_data_window_quad_count >= SR_WINDOW_QUADS)
            return;
        if (object->faces[model->windows[w].face].health <= 0)
            continue;
        quad = &cl_data_window_quads[cl_data_window_quad_count];
        zerovector((unsigned int *)&middle);
        for (c = 0; c < 4; ++c) {
            projectvector(&corner, &model->windows[w].corners[c], object->rot);
            addvectors(&corner, &corner, &object->pos);
            copyvector((unsigned int *)&quad->corners[c], (const unsigned int *)&corner);
            addvectors(&middle, &middle, &corner);
        }
        scalevector(&middle, &middle, 0.25f);
        quad->distance = vectordistance(&middle, &cl_data_audio_camera.pos);
        generatetrinormal(&quad->normal, &quad->corners[0], &quad->corners[1], &quad->corners[2]);
        subtractvectors(&to_camera, &cl_data_audio_camera.pos, &quad->corners[0]);
        /* A NaN gives 1. */
        quad->facing = dotproduct(&to_camera, &quad->normal) < 0.0f ? 0 : 1;
        ++cl_data_window_quad_count;
    }
}

/* The paint of a vehicle, or the texture of a mod. */
static int object_texture(int index)
{
    const Object *object = &sr_data_object[index];
    int paint = g_textures.paint[object->color < 0 ? 0 : object->color], look_model, look_texture;

    /* A texture that the record of the car names (slice S4). */
    if (vehicle_mods_texture(object->type) >= 0)
        paint = vehicle_mods_texture(object->type);
    if (prop_mods_texture(object->type) >= 0)
        paint = prop_mods_texture(object->type);
    /* A look of the server (slice S2b). */
    if (scene_look_find(WIRE_LOOK_OBJECT, index, &look_model, &look_texture) && look_texture != 0)
        paint = look_texture;
    return paint;
}

/* The last model of the list gets the color of a thing with no health. The list can be full. */
static void darken_last(void)
{
    FrameEntry *last = &cl_data_frame_models[cl_data_frame_model_count - 1];

    last->color.x = 0.125f;
    last->color.y = 0.125f;
    last->color.z = 0.125f;
}

/* Each vehicle that is not a wreck: the body in its paint, a dark body when its health is gone,
 * the wheels, the rotor of a helicopter and the windows. */
static void add_objects(void)
{
    int i;

    for (i = 0; i < OBJECTS; ++i) {
        const Object *object = &sr_data_object[i];
        float distance;

        if (object->active == 0 || object->state == OBJECT_BROKEN)
            continue;
        distance = vectordistance(&cl_data_audio_camera.pos, &object->pos);
        int look_model, look_texture;
        int body = vehicle_model_of(object->type);

        /* A model that the record of the car names (slice S4). */
        if (vehicle_mods_model(object->type) >= 0)
            body = vehicle_mods_model(object->type);
        if (prop_mods_model(object->type) >= 0)
            body = prop_mods_model(object->type);
        if (prop_mods_open_model(object->type) >= 0 && prop_is_open(i))
            body = prop_mods_open_model(object->type);

        /* A look of the server (slice S2b): a model from the registry. */
        if (scene_look_find(WIRE_LOOK_OBJECT, i, &look_model, &look_texture) && look_model != 0)
            body = look_model;
        add_model(body, object_texture(i), g_textures.paint[0], FLAG_SHADOW, &object->pos, object->rot);
        if (object->health < 1)
            darken_last();
        add_wheels(object, distance);
        if (object->type == OBJECT_HELICOPTER)
            add_rotor(object);
        add_windows(object);
    }
}

/* The bullets in flight, with no shadow. */
static void add_bullets(void)
{
    int i;

    for (i = 0; i < sr_data_numofbullets; ++i) {
        const Bullet *bullet = &sr_data_bullet[i];
        /* The models are made for the 4 base types. A bullet of a mod uses the model of the first type. */
        int model_type = (unsigned)bullet->type < 4u ? bullet->type : 0;

        add_model(g_modellist.bullet[model_type], g_textures.plain_orange, g_textures.plain_orange, 0,
                  &bullet->pos, &bullet->side);
    }
}

/* A piece of an effect. */
static void add_piece(int model, int texture, EffectPieceUse use, const vec3 *pos, const vec3 rot[3], const vec3 *color)
{
    const int count = cl_data_frame_model_count;

    add_model(model, texture, texture, use == EFFECT_PIECE ? 0 : use == EFFECT_SHADOW ? FLAG_SHADOW | FLAG_HIDDEN : FLAG_SHADOW, pos, rot);
    if (cl_data_frame_model_count > count)
        cl_data_frame_models[count].color = *color;
}

/* The item that holds all the others: a magazine or a piece gives its gun. */
static const Item *item_root(const Item *item)
{
    int depth;

    for (depth = 0; depth < 4 && item->parent_item >= 0 && item->parent_item < ITEMS; depth++)
        item = &sr_data_item[item->parent_item];
    return item;
}

/* A thing in a container of a mod does not show, and nothing on that thing does. */
static int in_container(const Item *item)
{
    int depth;

    for (depth = 0; depth < 2 * CONTAINER_LEVELS && item->parent_item >= 0 && item->parent_item < ITEMS; depth++) {
        if (item_is_stored(item))
            return 1;
        item = &sr_data_item[item->parent_item];
    }
    return 0;
}

/* An item shows when it lies free, or when it sits in a hand or in a hand slot of a parent item
 * (slot 0 to 2). */
static int item_shows(const Item *item, int scoped)
{
    const Item *parent;

    if (item->active == 0 || item->type == CONTENT_ITEM_TYPE_STORAGE)
        return 0;
    if (scoped != -1 && item_root(item)->parent_human == scoped && item_root(item)->parent_slot == 0)
        return 0;
    if (in_container(item))
        return 0;
    if (item->parent_item != -1) {
        parent = &sr_data_item[item->parent_item];
        if (parent->parent_human != -1 && parent->parent_slot >= 3)
            return 0;
    }
    return item->parent_human == -1 || item->parent_slot < 3;
}

int frame_item_shows(int index)
{
    return item_shows(&sr_data_item[index], -1);
}

/* The item of the game that gives a type its look, or -1: the type itself, or the item of the key model=overrosa:<name>. */
static int look_of_type(int type)
{
    const ItemCatalogEntry *entry = item_mods_entry(type);

    return entry != NULL ? game_model_item(entry->record.model) : type < NUM_ITEM_TYPES ? type : -1;
}

/* A type with no model shows the briefcase, so the item is not invisible. */
int frame_item_model(int type)
{
    const ItemCatalogEntry *entry = item_mods_entry(type);
    int model = entry != NULL ? item_mods_model(type) : g_modellist.item[type < NUM_ITEM_TYPES ? type : ITEM_BRIEFCASE];

    if (model < 0)
        model = game_model(entry->record.model);
    return model >= 0 ? model : g_modellist.item[ITEM_BRIEFCASE];
}

/* An open container of a mod can have a model of its own. */
static int model_now(const Item *item)
{
    int model = -1;

    if (item_container_is_open(item)) {
        model = item_mods_open_model(item->type);
        if (model < 0)
            model = game_model(item_mods_entry(item->type)->record.container.open_model);
    }
    return model >= 0 ? model : frame_item_model(item->type);
}

/* A stack of bills: one thin model for each bill, from the top down, in the color of its value.
 * In a hand the stack fans out, and the last bill turns more. */
static void add_bills(const Item *item)
{
    vec3 rot[3], pos;
    float turn;
    int b;

    copyvector((unsigned int *)&pos, (const unsigned int *)&item->pos);
    copyvector((unsigned int *)&rot[0], (const unsigned int *)&item->rot[0]);
    copyvector((unsigned int *)&rot[1], (const unsigned int *)&item->rot[1]);
    copyvector((unsigned int *)&rot[2], (const unsigned int *)&item->rot[2]);
    scaleaddvectors(&pos, &pos, &rot[1], (float)((float)item->last_bill * 0.015625 * 0.5));
    for (b = 0; b <= item->last_bill; ++b) {
        int value = (int)(item->bills_mask >> ((b * 3) & 0x1f) & 7);
        int cash = g_textures.cash[value];

        add_model(frame_item_model(item->type), cash, cash, FLAG_SHADOW, &pos, rot);
        scaleaddvectors(&pos, &pos, &rot[1], -0.015625f);
        if (item->parent_human == -1)
            continue;
        if (item->parent_slot == 0)
            turn = -0.03125f;
        else if (item->parent_slot == 1)
            turn = 0.03125f;
        else
            turn = 0.0f;
        /* The axis is a row of the matrix that turns. */
        rotateorientation(rot, &rot[1], (float)(turn * PI_FLOAT * 0.5));
        if (b == item->num_bills - 1) {
            rotateorientation(rot, &rot[1], (float)(turn * PI_FLOAT * 0.5));
            scaleaddvectors(&pos, &pos, &rot[0], turn);
        }
    }
}

/* The texture of an item type. */
static int item_texture(const Item *item)
{
    const int own = item_mods_texture(item->type), type = look_of_type(item->type);
    int texture = type == ITEM_45_BULLETS ? g_textures.plain_orange : g_textures.half_brown;

    if (own >= 0)
        return own;

    if (type == ITEM_CASH)
        texture = g_textures.cash[1];
    /* The six disks use the six texture numbers from the first panel texture. */
    if (type >= ITEM_BLACK_DISK && type <= ITEM_RED_DISK)
        texture = g_textures.panel[0] + type - ITEM_BLACK_DISK;
    if (type == ITEM_BANDAGE)
        texture = g_textures.material[0];
    if (type == ITEM_CELL_PHONE)
        texture = (item->phone_line & 1) != 0 ? g_textures.panel[0] : g_textures.half_grey;
    if (type == ITEM_KEY)
        texture = g_textures.panel[0];
    if (type == ITEM_NEWSPAPER)
        texture = g_textures.newspaper;
    return texture;
}

/* The place to draw an item. An item that a human holds in a hand (slot 0 or 1, or a child of such an item, as a magazine in a gun) is moved to
 * the hand of the skinned body of that human when the settings of the body ask for it (skin_body_grip). */
static const vec3 *item_place(const Item *item, vec3 *shifted)
{
    const Item *root = item_root(item);
    vec3 shift;

    if (root->parent_human < 0 || root->parent_human >= SR_HUMAN_DRAWN || root->parent_slot > 1)
        return &item->pos;
    /* The player that looks out of its own eyes sees the item where the game holds it, and the arms of the body go to that place. */
    if ((head_flags(root->parent_human) & FLAG_HIDDEN) != 0 || !skin_body_grip(root->parent_human, &root->pos, &shift))
        return &item->pos;
    shifted->x = item->pos.x + shift.x;
    shifted->y = item->pos.y + shift.y;
    shifted->z = item->pos.z + shift.z;
    return shifted;
}

static void add_items(void)
{
    /* A player that looks through a sight does not see its own gun. */
    const int scoped = scope_texture(sr_data_view) != -1 ? sr_data_player[sr_data_view].human_id : -1;
    vec3 shifted;
    int i;

    for (i = 0; i < ITEMS; ++i) {
        const Item *item = &sr_data_item[i];
        int texture;

        if (!item_shows(item, scoped))
            continue;
        if (item->type == ITEM_CASH_2) {
            add_bills(item);
            continue;
        }
        int look_model, look_texture, model = model_now(item);

        texture = item_texture(item);
        if (scene_look_find(WIRE_LOOK_ITEM, i, &look_model, &look_texture)) {
            if (look_model != 0)
                model = look_model;
            if (look_texture != 0)
                texture = look_texture;
        }
        add_model(model, texture, texture, FLAG_SHADOW, item_place(item, &shifted), item->rot);
    }
}

/* The parts that the items, the vehicles and the props have in their states now (part.<name>). */
static void add_parts(void)
{
    const int scoped = scope_texture(sr_data_view) != -1 ? sr_data_player[sr_data_view].human_id : -1;
    const double now = prop_clips_clock();
    int i, look_model, look_texture;

    world_lock_enter(WORLD_LOCK_FX);
    for (i = 0; i < thing_part_count; i++) {
        const ThingPart *part = &thing_parts[i];
        const int is_item = part->entity == WIRE_LOOK_ITEM, count = cl_data_frame_model_count;
        const Item *item = is_item ? &sr_data_item[part->index] : NULL;
        const Object *object = is_item ? NULL : &sr_data_object[part->index];
        const vec3 *place;
        vec3 shifted, pos, rot[3];
        int texture = part->texture;

        if (is_item ? !item_shows(item, scoped) : object->active == 0 || object->state == OBJECT_BROKEN)
            continue;
        place = is_item ? item_place(item, &shifted) : &object->pos;
        if (texture < 0) {
            texture = is_item ? item_texture(item) : object_texture(part->index);
            if (is_item && scene_look_find(WIRE_LOOK_ITEM, part->index, &look_model, &look_texture) && look_texture != 0)
                texture = look_texture;
        }
        thing_part_place(part, now, place, is_item ? item->rot : object->rot, &pos, rot);
        add_model(part->model, texture, is_item ? texture : g_textures.paint[0], FLAG_SHADOW, &pos, rot);
        if (!is_item && object->health < 1 && cl_data_frame_model_count > count)
            darken_last();
    }
    world_lock_leave(WORLD_LOCK_FX);
}

/* The street objects. An elevator also gets its four door parts, at the width of the door. */
static void add_city_objects(void)
{
    int i;

    for (i = 0; i < CITY_OBJECTS; ++i) {
        const CityObjectRec *city = &sr_data_cityobject[i];
        int door = g_modellist.city_object[3];
        int panel = g_textures.panel[0];
        float width;
        vec3 pos;

        if (city->active == 0)
            continue;
        add_model(g_modellist.city_object[city->type], panel, panel, FLAG_SHADOW, &city->pos, city->rot);
        if (city->type != CITY_ELEVATOR)
            continue;
        width = city->net_scalar;
        scaleaddvectors(&pos, &city->pos, &city->rot[2], -1.75f);
        scaleaddvectors(&pos, &pos, &city->rot[0], (float)(width + 0.5));
        add_model(door, panel, panel, FLAG_SHADOW, &pos, city->rot);
        scaleaddvectors(&pos, &city->pos, &city->rot[2], -1.625f);
        scaleaddvectors(&pos, &pos, &city->rot[0], (float)(width * 0.5 + 1.25));
        add_model(door, panel, panel, FLAG_SHADOW, &pos, city->rot);
        scaleaddvectors(&pos, &city->pos, &city->rot[2], -1.75f);
        scaleaddvectors(&pos, &pos, &city->rot[0], (float)-(width + 0.5));
        add_model(door, panel, panel, FLAG_SHADOW, &pos, city->rot);
        scaleaddvectors(&pos, &city->pos, &city->rot[2], -1.625f);
        scaleaddvectors(&pos, &pos, &city->rot[0], (float)-(width * 0.5 + 1.25));
        add_model(door, panel, panel, FLAG_SHADOW, &pos, city->rot);
    }
}

/* The lamps and traffic lights in the interiors of the visible sectors. A traffic light shows
 * red or green by the state of its side of the intersection. */
static void add_fixtures(void)
{
    int s, slot, f;

    for (s = 0; s < cl_data_sector_count; ++s)
        for (slot = 0; slot < 4; ++slot) {
            int m = sr_data_area_sector.records[cl_data_sector_list[s]].interior_models[slot];
            const InteriorMesh *mesh;

            if (m < 0)
                continue;
            mesh = &g_interiors[m];
            for (f = 0; f < mesh->num_fixtures; ++f) {
                const InteriorFixture *fixture = &mesh->fixtures[f];
                int texture = g_textures.panel[0];

                if (fixture->type == FIXTURE_LAMP)
                    texture = g_textures.street[4];
                if (fixture->type == FIXTURE_LIGHT) {
                    int red = sr_data_city.intersections[fixture->intersection].red[fixture->side];
                    texture = g_textures.street[5];
                    if (red == 1)
                        texture = g_textures.street[6];
                    if (red == 0)
                        texture = g_textures.street[7];
                }
                add_model(g_modellist.city_object[fixture->type], texture, texture, FLAG_SHADOW,
                          &fixture->pos, fixture->rot);
            }
        }
}

/* Fill the frame list and the window list for the frame, then sort the frame list by the first
 * texture of each model, so the draw changes the texture less often. */
void __cdecl buildframelist(void)
{
    int i;

    starttimer(sr_data_timerlist.buildframelist);
    cl_data_frame_model_count = 0;
    cl_data_window_quad_count = 0;
    add_humans();
    add_objects();
    add_bullets();
    add_items();
    add_parts();
    add_city_objects();
    add_fixtures();
    /* The effects come last: they take the room of the list that is left. */
    effects_add_pieces(add_piece);
    for (i = 0; i < cl_data_frame_model_count; ++i)
        sr_data_radix.keys[i] = (uint32_t)cl_data_frame_models[i].textures[0];
    sr_data_radix.count = cl_data_frame_model_count;
    csradixsort();
    for (i = 0; i < cl_data_frame_model_count; ++i)
        cl_data_frame_model_order[i] = sr_data_radix.order[i];
    debug_addataint("numofmodels", cl_data_frame_model_count);
    stoptimer(sr_data_timerlist.buildframelist);
}
