/* The modregistry scenario (slices S1 and S2): a real game server with three mods. The first mod brings a new sound,
 * the second a new picture, and the third a new sound and a new picture. The host.ini of the server has a welcome: the sound of the
 * third mod, a message and the picture as an icon. The client joins, the new files get the numbers of the registry,
 * and the server plays the sound and shows the widgets by game packets. When the player leaves, the numbers become
 * empty and the widgets go. Included after client_smoke_assets.inc (it uses asset_core_registry). */
#include "../common/wire.h"
#include "setup/game_packets.h"
#include "setup/scene_packets.h"
#include "render/frame_list.h"
#include "textures/vehicle_models.h"
#include "setup/scene_text.h"
/* The width of the item type in the packets (net/packet.h). */
extern int sr_wide_items;
#include "setup/registry_reload.h"
#include "../common/content_limits.h"
/* The item types of the mods (src/game/item_mods.h). */
int item_mods_find(const char *mod, const char *name);
/* The vehicle types of the mods (src/game/vehicle_mods.h). */
int vehicle_mods_find(const char *mod, const char *name);
int vehicle_mods_texture(int type);
int vehicle_mods_model(int type);
int item_mods_texture(int type);
int effect_mods_item_event(int type, const char *event);

/* The welcome is one sound and two widgets: a message and an icon. */
enum { REGISTRY_WELCOME_WIDGETS = 2 };

static int registry_welcomed(const SmokeFrame *v)
{
    const GamePacketStats *stats = game_packets_stats();

    (void)v;
    return stats->sounds >= 1 && stats->widgets >= REGISTRY_WELCOME_WIDGETS && scene_stats()->markers >= 2 && scene_stats()->looks >= 1 && scene_stats()->tags >= 1;
}

static int modregistry(void)
{
    const char *target = getenv("SR_SMOKE_JOIN"), *name = getenv("SR_SMOKE_SERVER_NAME");
    const GamePacketStats *stats = game_packets_stats();
    int first_sound, sound, first_picture, picture, gun, magazine;

    if (!target || !name) return fail("modregistry needs SR_SMOKE_JOIN and SR_SMOKE_SERVER_NAME");
    if (!shot("main-before") || !consent_open_host(target, name) ||
        !wait_screen(consent_screen, 3, 0, 60000, "consent screen of the game server") || !shot("consent")) return 0;
    if (!consent_assert("registry-no-session-before", !asset_core_session_active()) || !click("Join")) return 0;
    if (!wait_screen(game_screen, 10, 0, START_MS, "joined game with new sounds and pictures") || !shot("joined")) return 0;

    first_sound = asset_registry_find_key(asset_core_registry(ASSET_KIND_SOUND), "smoke.look:shot");
    sound = asset_registry_find_key(asset_core_registry(ASSET_KIND_SOUND), "smoke.reg:smoke_bell");
    first_picture = asset_registry_find_key(asset_core_registry(ASSET_KIND_TEXTURE), "smoke.must:smoke_extra");
    picture = asset_registry_find_key(asset_core_registry(ASSET_KIND_TEXTURE), "smoke.reg:smoke_flag");
    if (!consent_assert("registry-mods-in-use", asset_core_session_active() && asset_core_session_mod_count() == 3) ||
        !consent_assert("registry-sound-numbers", first_sound == ASSET_SOUND_FIRST && sound == ASSET_SOUND_FIRST + 1) ||
        !consent_assert("registry-picture-numbers", first_picture == ASSET_TEXTURE_FIRST && picture == ASSET_TEXTURE_FIRST + 1) ||
        !consent_assert("registry-sound-loaded", registry_number_loaded(ASSET_KIND_SOUND, sound) &&
                                                     cl_data_sound_buffers[sound].loaded != 0) ||
        !consent_assert("registry-picture-loaded", registry_number_loaded(ASSET_KIND_TEXTURE, picture)) ||
        !consent_assert("registry-wide-items", sr_wide_items == 1)) return 0;

    /* Slice S3: the mod has two item records. The client got the shared fields only. */
    gun = item_mods_find("smoke.reg", "smoke_gun");
    magazine = item_mods_find("smoke.reg", "smoke_gun_mag");
    if (!consent_assert("items-numbers", gun == CONTENT_ITEM_TYPES_BASE && magazine == CONTENT_ITEM_TYPES_BASE + 1) ||
        !consent_assert("items-fields", strcmp(sr_data_itemtype[gun].name, "Smoke Gun") == 0 && sr_data_itemtype[gun].is_gun == 1 &&
                                            sr_data_itemtype[gun].fire_delay == 9 && sr_data_itemtype[gun].ammo == 25 &&
                                            sr_data_itemtype[gun].mass > 2.49f && sr_data_itemtype[gun].mass < 2.51f) ||
        !consent_assert("items-no-price-on-client", sr_data_itemtype[gun].price == 0) ||
        !consent_assert("items-files", effect_mods_item_event(gun, "fire") == 0 && effect_mods_item_event(gun, "load") == -2 &&
                                           item_mods_texture(gun) == picture) ||
        !consent_assert("items-fits-in", sr_data_itemtype[magazine].fits_in[gun] == 1 && sr_data_itemtype[magazine].fits_in[0] == 1)) return 0;

    /* Slice S4: a file of content/ has a car and an item. The client got the shared fields only, and the model of the car is made. */
    {
        const int car = vehicle_mods_find("smoke.reg", "smoke_car");
        const int knife = item_mods_find("smoke.reg", "smoke_knife");
        const int wedge = vehicle_mods_find("smoke.reg", "smoke_wedge");

        if (!consent_assert("content-numbers", car == CONTENT_OBJECT_TYPES_BASE && knife == CONTENT_ITEM_TYPES_BASE + 2) ||
            !consent_assert("content-car-fields", strcmp(sr_data_objecttype[car].name, "Smoke Car") == 0 && sr_data_objecttype[car].state == 1 &&
                                                      sr_data_objecttype[car].mass > 649.0f && sr_data_objecttype[car].mass < 651.0f &&
                                                      sr_data_objecttype[car].num_wheels == 4) ||
            !consent_assert("content-car-no-price-on-client", sr_data_objecttype[car].price == sr_data_objecttype[2].price) ||
            !consent_assert("content-car-texture", vehicle_mods_texture(car) == picture && vehicle_mods_model(car) == -1) ||
            !consent_assert("content-car-wheels", sr_data_objecttype[car].wheels[0].radius > 0.449f &&
                                                      sr_data_objecttype[car].wheels[0].radius < 0.451f) ||
            !consent_assert("content-car-model", vehicle_model_of(car) == CONTENT_MODEL_VEHICLE_FIRST &&
                                                     cl_data_model[vehicle_model_of(car)].num_windows > 0) ||
            !consent_assert("content-custom", wedge == CONTENT_OBJECT_TYPES_BASE + 1 && sr_data_objecttype[wedge].num_particles == 4 &&
                                                  sr_data_objecttype[wedge].num_bonds == 6 && sr_data_objecttype[wedge].num_faces == 4 &&
                                                  sr_data_objecttype[wedge].state == 0 &&
                                                  vehicle_model_of(wedge) == CONTENT_MODEL_VEHICLE_FIRST + 1) ||
            !consent_assert("content-item", strcmp(sr_data_itemtype[knife].name, "smoke_knife") == 0 && sr_data_itemtype[knife].price == 0)) return 0;
    }

    /* A patch of a gun and of a car of the game, and a gun that starts from one of the game. */
    {
        const int gold = item_mods_find("smoke.reg", "smoke_gold");

        if (!consent_assert("game-item-changed", sr_data_itemtype[0].fire_delay == 6 && strcmp(sr_data_itemtype[0].name, "AK-47") == 0 &&
                                                     sr_data_itemtype[0].client_param == 90) ||
            !consent_assert("game-car-changed", sr_data_objecttype[0].mass == 2000.0f && cl_data_model[vehicle_model_of(0)].num_windows > 0) ||
            !consent_assert("game-item-child", gold == CONTENT_ITEM_TYPES_BASE + 3 && sr_data_itemtype[gold].is_gun == 1 &&
                                                   sr_data_itemtype[gold].bullet_type == 2 && strcmp(sr_data_itemtype[gold].name, "Smoke Gold") == 0) ||
            !consent_assert("owner-option", sr_data_itemtype[gold].fire_delay == 21) ||
            !consent_assert("game-item-look", frame_item_model(gold) == sr_data_modellist.item[10] && frame_item_model(0) == sr_data_modellist.item[0]))
            return 0;
    }

    /* The server sends the welcome a short time after the first game packet of the client. */
    if (!wait_screen(registry_welcomed, 1, 0, 30000, "welcome packets of the server") || !shot("welcome")) return 0;
    if (!consent_assert("registry-packet-sound", stats->last_sound == sound) ||
        !consent_assert("registry-packet-icon", stats->last_widget_kind == WIRE_WIDGET_ICON && stats->last_widget_value == picture) ||
        !consent_assert("registry-widgets-shown", game_packets_widget_count() == REGISTRY_WELCOME_WIDGETS) ||
        !consent_assert("registry-no-packet-ignored", stats->ignored == 0 &&
                            stats->received == stats->sounds + stats->widgets + stats->repeated + scene_stats()->effects + scene_stats()->looks +
                                                   scene_stats()->cameras + scene_stats()->tints + scene_stats()->skies +
                                                   scene_stats()->markers + scene_stats()->tags + scene_stats()->tag_shows +
                                                   scene_text_stats()->messages)) return 0;
    /* Slice S2b: the welcome shows the scene packets: sparks, a tint, an hour, a shake, two markers and a look. */
    {
        const SceneStats *scene = scene_stats();

        if (!consent_assert("scene-effect", scene->effects == 2 && scene->effect_sprites >= 1 && scene->textured_particles >= 1) ||
            !consent_assert("scene-tint", scene->tints == 1 && scene->tint_active == 1) ||
            !consent_assert("scene-sky", scene->skies == 1 && scene->hour_active == 1 && scene->fog_active == 0) ||
            !consent_assert("scene-camera", scene->cameras == 1) ||
            !consent_assert("scene-markers", scene->markers == 2 && scene->markers_active == 2) ||
            !consent_assert("scene-tag", scene->tags == 1 && scene->tags_active == 1) ||
            !consent_assert("scene-tag-show", scene->tag_shows == 1) ||
            !consent_assert("scene-text", scene_text_stats()->messages == 2 && scene_text_stats()->title_active == 1 &&
                                              scene_text_stats()->toasts_active == 1) ||
            !consent_assert("scene-look", scene->looks == 1 && scene->looks_active == 1) ||
            /* The tint, the hour, the marker, the look and the tag are states: the client confirms each one (the ack of a state). */
            !consent_assert("scene-states-acked", stats->acks_sent >= 1 && stats->states_acked >= 5)) return 0;
    }

    if (!leave_game(main_screen)) return 0;
    return consent_assert("registry-session-off-after-leave", !asset_core_session_active()) &&
           consent_assert("items-gone", item_mods_find("smoke.reg", "smoke_gun") == -1 && sr_data_itemtype[gun].name[0] == 0) &&
           consent_assert("content-gone", vehicle_mods_find("smoke.reg", "smoke_car") == -1 &&
                                              sr_data_objecttype[CONTENT_OBJECT_TYPES_BASE].name[0] == 0) &&
           consent_assert("game-back", sr_data_itemtype[0].fire_delay == 8 && sr_data_objecttype[0].mass == 1000.0f) &&
           consent_assert("registry-widgets-gone", game_packets_widget_count() == 0) &&
           consent_assert("scene-gone", scene_stats()->looks_active == 0 && scene_stats()->markers_active == 0 && scene_stats()->tags_active == 0 && scene_text_stats()->title_active == 0 &&
                                            scene_text_stats()->toasts_active == 0 &&
                                            scene_stats()->tint_active == 0 && scene_stats()->hour_active == 0) &&
           consent_assert("registry-sound-empty", !registry_number_loaded(ASSET_KIND_SOUND, sound) &&
                                                      cl_data_sound_buffers[sound].loaded == 0) &&
           consent_assert("registry-picture-empty", !registry_number_loaded(ASSET_KIND_TEXTURE, picture)) &&
           shot("main-after");
}
