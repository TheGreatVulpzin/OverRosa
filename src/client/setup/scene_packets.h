/* The scene packets of OverRosa slice S2b on the client: an effect, the look of an entity, a camera effect, a tint of
 * the screen, the sky and a marker. The reader of game_packets.c checks each packet with wire.c and calls these
 * functions. Everything here is only for the draw: the simulation never reads it. See docs/protocol.md. */
#ifndef CL_SETUP_SCENE_PACKETS_H
#define CL_SETUP_SCENE_PACKETS_H

#include <stdint.h>

#include "../../common/wire.h"

void scene_effect(const WireEffect *effect);
void scene_look(const WireLook *look);
void scene_appearance(const WireAppearance *appearance);
void scene_camera(const WireCamera *camera);
void scene_tint(const WireTint *tint);
void scene_sky(const WireSky *sky);
void scene_marker(const WireMarker *marker);
void scene_tag(const WireTag *tag);
void scene_tag_show(const WireTagShow *show);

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

/* The camera of the frame: shake and hold change the audio camera before the frame, and the end puts it back, so
 * the game never sees the change. Call begin and end around the draw of one frame. */
void scene_camera_begin(void);
void scene_camera_end(void);

/* The values of the sky for the frame. "tilt" is the angle of the sun from straight up (0 at noon). The functions return
 * 1 when a packet changes the value. */
int scene_sky_tilt(float *tilt);
int scene_sky_ambient(float color[3]);
int scene_sky_far(float *distance);

/* Draw the tint, the fade and the markers on the 2D layer. */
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
    uint32_t tags;
    uint32_t tag_shows;
    uint32_t appearances;
    uint32_t textured_particles;
    int looks_active;
    int appearances_active;
    int markers_active;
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
