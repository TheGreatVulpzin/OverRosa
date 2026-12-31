/* The scene packets of OverRosa slice S2b on the client: an effect, the look of an entity, a camera effect, a tint of
 * the screen, the sky and a marker. The reader of game_packets.c checks each packet with wire.c and calls these
 * functions. Everything here is only for the draw: the simulation never reads it. See docs/protocol.md. */
#ifndef CL_SETUP_SCENE_PACKETS_H
#define CL_SETUP_SCENE_PACKETS_H

#include <stdint.h>

#include "../../common/wire.h"

/* What the packet of a state says about itself: its sequence in the session (32 bits, a later packet has a larger one), and the point of the game
 * when the server made it. */
typedef struct SceneStamp {
    uint32_t sequence;
    int has_point;
    WireGamePoint point;
} SceneStamp;

void scene_effect(const WireEffect *effect, const SceneStamp *stamp);
void scene_appearance(const WireAppearance *appearance, const SceneStamp *stamp);
void scene_camera(const WireCamera *camera);
void scene_world(const WireWorld *world);
void scene_marker(const WireMarker *marker);
/* A status of the player. The record of the status says what the player sees. */
void scene_status(const WireStatus *status);
/* What changed in a shop. The menu of the shop shows it. */
void scene_shop(const WireShop *shop);
void scene_team(const WireTeam *team);
void scene_mission(const WireMission *mission);
/* The states of an item or an object that the client cannot see. entity_states.c asks for them. */
void scene_entity_state(const WireEntityState *state, const SceneStamp *stamp);
void scene_tag(const WireTag *tag, const SceneStamp *stamp);
/* A show changes only the slots that have no newer show, so a late packet changes nothing. A tag that is older than the show keeps the show. */
void scene_tag_show(const WireTagShow *show, const SceneStamp *stamp);

/* The event of the game that the client reads now made an entity (active 1) or removed it (0). "entity" is a WireLookEntity. A state that the
 * server sent before this event is for the entity that had the index before, so it goes away. */
void scene_entity_changed(int entity, int index, int active);

/* A round started: the game set its number and starts its events at 0. The state of the entities of the round before goes away. */
void scene_round_started(void);

/* Take every scene state away. */
void scene_clear_all(void);

/* The model and the texture that a look gives to an entity (WireLookEntity) now. Each is 0 when the base file stays.
 * A number is returned only when its file is loaded. Return 1 when the entity has a look. */
int scene_look_find(int entity, int index, int *model, int *texture);

/* The appearance that the server set for an entity (WireLookEntity): the body, the skin, the parts and the scale. Return 1 and fill
 * "out" when the entity has one. */
int scene_appearance_find(int entity, int index, WireAppearance *out);

/* For the smoke client only: set an appearance with no session of mods. It is never cleared, and it wins over a packet. */
void scene_appearance_force(const WireAppearance *appearance);

/* Shake the camera, for an effect that is near. See camera_shake.h. The caller has the lock WORLD_LOCK_FX. */
void scene_shake(float strength, double seconds, float frequency);

/* The camera of the frame: shake and hold change the audio camera before the frame, and the end puts it back, so
 * the game never sees the change. Call begin and end around the draw of one frame. */
void scene_camera_begin(void);
void scene_camera_end(void);

/* The values of the sky for the frame. "tilt" is the angle of the sun from straight up (0 at noon). The functions return
 * 1 when a packet changes the value. */
int scene_sky_tilt(float *tilt);
int scene_sky_ambient(float color[3]);
int scene_sky_far(float *distance);

/* Draw the tint, the fade, the markers and the statuses on the 2D layer. */
void scene_draw(void);

/* Draw the tags and the textured particles in the world. Call it in the color pass, after the name tags of the game, with
 * the depth test on and the depth write off. */
void scene_draw_world(void);

/* What a smoke test can ask. */
typedef struct SceneStats {
    uint32_t effects;
    uint32_t effect_sprites;
    uint32_t looks;
    uint32_t cameras;
    uint32_t tints;
    uint32_t skies;
    uint32_t markers;
    uint32_t statuses;
    uint32_t shops;
    uint32_t teams;
    uint32_t missions;
    uint32_t entity_states;
    uint32_t tags;
    uint32_t tag_shows;
    uint32_t appearances;
    uint32_t textured_particles;
    int looks_active;
    int appearances_active;
    int markers_active;
    int statuses_active;
    int tags_active;
    int hold_active;
    int shake_active;
    int fade_active;
    int tint_active;
    int fog_active;
    int hour_active;
    int sky_color_active;
} SceneStats;

const SceneStats *scene_stats(void);

#endif /* CL_SETUP_SCENE_PACKETS_H */
