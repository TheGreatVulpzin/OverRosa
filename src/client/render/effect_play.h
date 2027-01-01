/* The effects of the mods and of the game: the pictures, the pieces that fly, the sounds and the shake of the camera. See effect_play.c. */
#ifndef CL_RENDER_EFFECT_PLAY_H
#define CL_RENDER_EFFECT_PLAY_H

#include "entity_look.h"
#include "sr_types.h"
#include "wire.h"

/* What plays an effect. */
typedef struct EffectSource {
    vec3 pos;
    vec3 rot[3];            /* the axes: right, up, back */
    int entity;             /* what the pictures follow (WireLookEntity), or 0 for a place alone */
    int index;              /* its number */
    const EntityLook *look; /* the points of the thing, or NULL */
    const char *point;      /* the point of an effect that has no key "at", or NULL for the center */
    float strength;         /* goes on the volume of each sound. 0 plays no sound */
    int depth;              /* how many effects came before this one in a chain. A caller gives 0 */
    vec3 dir;               /* pushes the particles of the game. 0 pushes nowhere */
    int count;              /* how many particles, pictures or pieces, or 0 for the number of the effect */
    float scale;            /* the size of the whole effect, or 0 for the size of the record */
    float time_scale;       /* how fast the whole effect runs, or 0 for the speed of the record */
    unsigned loop;          /* the number of an effect that goes on (effect_loop_start), or 0 */
    float size_by, alpha_by; /* what the keys size_by_<input> and alpha_by_<input> give for a new part, or 0 for 1 */
    int trail;              /* 1: one step of the trail of a part. An effect with a rate then gives one part and does not run on */
} EffectSource;

/* What a piece of the draw list of a frame shows. */
typedef enum EffectPieceUse { EFFECT_PIECE, EFFECT_PIECE_AND_SHADOW, EFFECT_SHADOW } EffectPieceUse;

/* Read the effects of the active mods again and take every picture and piece away. Call it after the registries and the item types, on the
 * main thread, when no tick runs. */
void effects_reload(void);

/* Take every picture and piece away. */
void effects_clear(void);

/* Play an effect by its number (effect_mods.h). A number that names no effect does nothing. */
void effect_play(int effect, const EffectSource *source);

/* Start an effect that goes on until effect_loop_stop: its rate has no end. Return its number, or 0 when there is no room now. The caller has
 * WORLD_LOCK_FX. */
unsigned effect_loop_start(int effect, const EffectSource *source);
/* End it. The parts in the air stay for their time. With a source the effect of the key stop_effect plays there. */
void effect_loop_stop(unsigned loop, int effect, const EffectSource *source);

/* Play only the sounds of an effect, in the head of the player and with no delay. A menu has no world for the rest. With
 * "is_music" they take the place of the music for their time. */
void effect_play_sounds(int effect, int is_music);

/* The place and the axes of a thing of the world now. Return 0 when it is gone. A human has the axes of its body. */
int effect_entity_axes(int entity, int index, vec3 *pos, vec3 rot[3]);

/* How many particles of the game the effects made since the start, for the smoke tests. */
unsigned effects_particles(void);

/* Move the pictures and the pieces for one tick. */
void effects_tick(void);

/* Give the draw list of a frame each piece that has the light of the world and hides what is behind it, and the shadows of the others. The axes hold the
 * scale. */
void effects_add_pieces(void (*add)(int model, int texture, EffectPieceUse use, const vec3 *pos, const vec3 rot[3], const vec3 *color));

/* Draw the pictures and the other pieces, after the world. The depth test is on, and the caller has no program. */
void effects_draw(void);

/* Compile the program of the effects (effect_draw.c). Call it with the other programs. */
void effects_setup_program(void);

/* The number of pictures and pieces now, for the smoke tests. */
int effects_part_count(void);

#endif /* CL_RENDER_EFFECT_PLAY_H */
